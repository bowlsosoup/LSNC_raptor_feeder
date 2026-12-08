//------------------------------------transmitter------------------------------------
#include <EEPROM.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <time.h>
#include "arduino_secrets.h"   // NETWORK_SSID, NETWORK_PASSWORD, CALENDAR_URL

// Buttons and LEDs are numbered 1-4, the same numbers used in the calendar event descriptions
#define TRANSMITTER_RST_PIN D2   // press: wipe pairings + tell receivers to re-pair
#define LORA_RST_PIN D5
#define btn_1 D6
#define btn_2 D7
#define btn_3 D8
#define btn_4 D9

#define led_1 A3
#define led_2 A2
#define led_3 A1
#define led_4 A0

#define LORA_RX_PIN D3   // to LoRa TXD
#define LORA_TX_PIN D4   // to LoRa RXD

// 0 = buttons wired to 3.3V (esp32 nano digital pins not tolerant with 5v) with external pull-downs (pressed = HIGH)
// 1 = buttons wired to GND (internal pull-ups, pressed = LOW)
#define BTN_ACTIVE_LOW 0

#define MAX_SET_SIZE 7
struct IntSet {
  int values[MAX_SET_SIZE];
  int size = 0;

  bool contains(int value) {
    for (int i = 0; i < size; i++) {
      if (values[i] == value) return true;
    }
    return false;
  }

  void insert(int value) {
    if (size < MAX_SET_SIZE && !contains(value)) {
      values[size++] = value;
    }
  }

  void remove(int value) {
    for (int i = 0; i < size; i++) {
      if (values[i] == value) {
        values[i] = values[--size];
        return;
      }
    }
  }

  int pop() {
    if (size == 0) return -1;
    return values[--size];
  }
};

IntSet unassigned_lora_addrs;
IntSet unassigned_buttons;
HardwareSerial &LoRa = Serial1;

const uint16_t TRANS_ADDR   = 1;
const uint16_t TEMP_ADDR    = 9;    // temporary address unassigned receivers sit on
const uint8_t  MAX_NODES    = 4;    // buttons 1..MAX_NODES
const uint16_t ACK_TIMEOUT  = 3000;
const uint16_t SEND_LOCKOUT = 750;  // min ms between presses sent per button
const uint16_t LED_ON_MS    = 1000;
const uint32_t HB_TIMEOUT   = 35000;  // mark receiver offline after 3 missed heartbeats

// Calendar feeding schedule
const uint32_t CAL_POLL_MS     = 60000;   // how often to fetch the calendar
const uint32_t CAL_MIN_WINDOW  = 120;     // s: treat very short events as at least this long
const char*    NTP_SERVER      = "pool.ntp.org";
const char*    TZ_INFO         = "EST5EDT,M3.2.0,M11.1.0";  // US Eastern, switches DST automatically

// Pin tables: index 0 holds button/LED 1. Use btnPin()/ledPin() with a button number 1-4
const uint8_t BTN_PINS[MAX_NODES] = {btn_1, btn_2, btn_3, btn_4};
const uint8_t LED_PINS[MAX_NODES] = {led_1, led_2, led_3, led_4};

bool validButton(int b) { return b >= 1 && b <= MAX_NODES; }
uint8_t btnPin(uint8_t b) { return BTN_PINS[b - 1]; }
uint8_t ledPin(uint8_t b) { return LED_PINS[b - 1]; }

//------------------------------------data types------------------------------------
struct MacroData {
  uint8_t button;      // 1-4, 0 = not assigned
  uint16_t id;
  uint16_t lora_addr;

  MacroData(uint8_t _button = 0, uint16_t _id = 0, uint16_t addr = 9)
    : button(_button), id(_id), lora_addr(addr) {}
};

// One line of the EEPROM cache
struct MemoryData : public MacroData {
  uint8_t valid;   // 1 = line in use
  uint32_t lru;    // age: 0 = most recently used, bigger = older

  MemoryData(uint8_t _button = 0, uint16_t _id = 0, uint16_t addr = 9)
    : MacroData(_button, _id, addr), valid(0), lru(0) {}

  bool isValid() const { return valid == 1 && validButton(button); }
};

struct ReceiverData : public MacroData {
  bool wasDown;
  uint32_t lastSend;
  uint32_t ledOffAt;
  uint32_t lastSeen;   // millis() of the last message heard from this receiver
  bool online;

  ReceiverData(uint8_t _button = 0, uint16_t _id = 0, uint16_t addr = 9)
    : MacroData(_button, _id, addr), wasDown(false), lastSend(0), ledOffAt(0),
      lastSeen(0), online(false) {}
};

struct FeedReq {
  uint32_t start;   // event start (epoch seconds): with button, identifies one feeding
  uint8_t button;   // 1-4, same number as in the calendar description
};

uint8_t nodesDone = 0;
ReceiverData receivers[MAX_NODES];

// index in receivers[] of an id that is already set up this session, else -1
int findActive(uint16_t id) {
  for (uint8_t i = 0; i < nodesDone; i++) {
    if (receivers[i].id == id) return i;
  }
  return -1;
}

//------------------------------------EEPROM cache------------------------------------
#define MEM_LINES 4
// Marker byte. Changed from 0xA5 when buttons became 1-based, so a table saved
// with the old 0-3 numbering is cleared once and receivers re-pair automatically
#define EEPROM_MAGIC 0xA6
const int EEPROM_MAGIC_ADDR = MEM_LINES * sizeof(MemoryData);  // byte right after the table
const int EEPROM_SIZE = EEPROM_MAGIC_ADDR + 1;                 // ESP32: bytes to reserve in flash

// ESP32: "EEPROM" is a RAM copy of a flash area. Commit changes to avoid losing on reboot
void memCommit() {
  if (!EEPROM.commit()) Serial.println("[warn] EEPROM commit failed");
}

MemoryData memRead(int line) {
  MemoryData d;
  EEPROM.get(line * (int)sizeof(MemoryData), d);
  return d;
}

void memWrite(int line, const MemoryData &d) {
  EEPROM.put(line * (int)sizeof(MemoryData), d);
}

// Format the table the first time this sketch runs on a chip (or always, if force = true)
void memInit(bool force = false) {
  if (force || EEPROM.read(EEPROM_MAGIC_ADDR) != EEPROM_MAGIC) {
    Serial.println(force ? "Clearing mapping table (reset button)"
                         : "EEPROM not formatted, clearing mapping table");
    for (int i = 0; i < MEM_LINES; i++) {
      memWrite(i, MemoryData());
    }
    // write marker byte at end of EEPROM cache
    EEPROM.write(EEPROM_MAGIC_ADDR, EEPROM_MAGIC);
    memCommit();
  }
}

// Checks for a valid line holding this id, else -1
int memFind(uint16_t id) {
  for (int i = 0; i < MEM_LINES; i++) {
    MemoryData d = memRead(i);
    if (d.isValid() && d.id == id) return i;
  }
  return -1;
}

// Find first free line, else -1
int memFreeLine() {
  for (int i = 0; i < MEM_LINES; i++) {
    if (!memRead(i).isValid()) return i;
  }
  return -1;
}

// Find line of LRU data
int memLRULine() {
  int best = -1;
  uint32_t bestAge = 0;
  for (int i = 0; i < MEM_LINES; i++) {
    MemoryData d = memRead(i);
    if (!d.isValid() || findActive(d.id) >= 0) continue;
    if (best < 0 || d.lru >= bestAge) { best = i; bestAge = d.lru; }
  }
  return best;
}

// Mark a line as most-recently-used. Called on every add AND every hit
void memTouch(int line) {
  for (int i = 0; i < MEM_LINES; i++) {
    MemoryData d = memRead(i);
    if (!d.isValid()) continue;
    if (i == line) d.lru = 0;
    else if (d.lru < 0xFFFF) d.lru++;
    memWrite(i, d);
  }
  memCommit();
}

// Store a new mapping, evicting the LRU line if needed. Returns stored data (button may change on eviction)
// valid == 0 on failure.
MemoryData memAdd(MemoryData nd) {
  int line = memFreeLine();
  if (line < 0) {
    line = memLRULine();
    if (line < 0) return MemoryData();
    MemoryData ev = memRead(line);
    nd.button = ev.button;
    unassigned_lora_addrs.insert(ev.lora_addr);
    Serial.println("Evicted id " + String(ev.id) + " from line " + String(line));
  }
  nd.valid = 1;
  nd.lru = 0;
  memWrite(line, nd);
  memTouch(line);
  return nd;
}

void memPrint() {
  Serial.println("---");
  for (int i = 0; i < MEM_LINES; i++) {
    MemoryData d = memRead(i);
    Serial.println("line " + String(i) + (d.isValid() ? "" : " (empty)") +
                   ": id = " + String(d.id) + " button = " + String(d.button) +
                   " lora addr = " + String(d.lora_addr) + " age = " + String(d.lru));
  }
  Serial.println("---");
}

// On startup initialize free lora addrs and buttons, reserve those already in memory
void InitSets() {
  memInit();
  unassigned_lora_addrs.size = 0;   // start from empty so this can also run after a reset
  unassigned_buttons.size = 0;
  for (int i = 2; i < 9; i++) {
    unassigned_lora_addrs.insert(i);
  }
  // inserted high to low so pop() hands out button 1 first
  for (int b = MAX_NODES; b >= 1; b--) {
    unassigned_buttons.insert(b);
  }

  for (int i = 0; i < MEM_LINES; i++) {
    MemoryData d = memRead(i);
    if (d.isValid()) {
      unassigned_lora_addrs.remove(d.lora_addr);
      unassigned_buttons.remove(d.button);
    }
  }
  memPrint();
}

//------------------------------------LoRa serial------------------------------------
// Receive buffer shared by loop() and waitOK() to avoid data getting cut in half
String rxBuf;
bool readLine(String &out) {
  while (LoRa.available()) {
    char c = LoRa.read();
    if (c != '\n') { rxBuf += c; continue; }
    out = rxBuf;
    rxBuf = "";
    out.trim();
    if (out.length()) return true;
  }
  return false;
}

// Small queue for +RCV lines that arrive while waiting for +OK
#define HELD_MAX 3
String held[HELD_MAX];
uint8_t heldCount = 0;

// module answers every command w/ +OK / +ERR
bool waitOK(uint16_t timeout = 1000) {
  String line;
  unsigned long t = millis();
  while (millis() - t < timeout) {
    if (!readLine(line)) continue;
    Serial.println("[module] " + line);
    if (line.startsWith("+RCV=")) {
      if (heldCount < HELD_MAX) held[heldCount++] = line;
      else Serial.println("[warn] held queue full, dropped: " + line);
      continue;
    }
    if (line.startsWith("+OK")) return true;
    if (line.startsWith("+ERR")) return false;
  }
  return false;
}

// log to monitor if LoRa command was accepted
bool listen(const String &cmd) {
  LoRa.print(cmd + "\r\n");
  bool ok = waitOK();
  Serial.println(cmd + (ok ? "  -> OK" : "  -> FAILED / NO REPLY"));
  return ok;
}

bool sendTo(uint16_t addr, const String &msg) {
  return listen("AT+SEND=" + String(addr) + "," + String(msg.length()) + "," + msg);
}

//------------------------------------pairing------------------------------------
uint16_t pendingId = 0;
uint16_t pendingAddr = 0;
bool pendingAddrIsNew = false;
unsigned long pendingTimer = 0;

void blinkLed(uint8_t pin) {
  for (int i = 0; i < 3; i++) {
    digitalWrite(pin, HIGH);
    delay(100);
    digitalWrite(pin, LOW);
    delay(100);
  }
}

// Any message from a paired receiver proves it is alive
void markSeen(uint8_t s) {
  ReceiverData &r = receivers[s];
  if (!r.online) {
    Serial.println("[TX] Receiver " + String(r.id) + " back online");
    digitalWrite(ledPin(r.button), LOW);   // stop the offline blink
    r.ledOffAt = 0;
  }
  r.online = true;
  r.lastSeen = millis();
}

void handleMessage(uint16_t from, const String &data) {
  // heartbeat: HB:<id>
  if (data.startsWith("HB:")) {
    uint16_t hbId = data.substring(3).toInt();
    int slot = findActive(hbId);
    if (slot >= 0 && receivers[slot].lora_addr == from) {
      markSeen(slot);
      return;
    }

    // Not paired this session but in EEPROM at same address, add it to active receivers list
    int line = (slot < 0) ? memFind(hbId) : -1;
    if (line >= 0 && memRead(line).lora_addr == from && nodesDone < MAX_NODES && pendingId != hbId) {
      MemoryData d = memRead(line);
      receivers[nodesDone] = ReceiverData(d.button, d.id, d.lora_addr);
      receivers[nodesDone].online = true;
      receivers[nodesDone].lastSeen = millis();
      nodesDone++;
      memTouch(line);
      Serial.println("[TX] Re-adopted receiver " + String(hbId) + " at address " + String(from) +
                     ", button " + String(d.button));
      return;
    }

    // Unknown receiver (e.g. table was wiped and it missed the RESET): make it re-pair
    Serial.println("[TX] Heartbeat from unknown receiver " + String(hbId) + ", sending RESET");
    sendTo(from, "RESET");
    return;
  }

  // receiver acknowledged button press
  if (data.startsWith("T:")) {
    uint16_t recId = data.substring(2).toInt();
    for (uint8_t i = 0; i < nodesDone; i++) {
      if (receivers[i].id == recId) {
        markSeen(i);
        digitalWrite(ledPin(receivers[i].button), HIGH);
        receivers[i].ledOffAt = millis() + LED_ON_MS;   // switched off in loop()
      }
    }
    return;
  }

  if (data.startsWith("SETUP:")) {  // SETUP:<id>
    if (pendingId != 0) return;     // one handshake at a time
    uint16_t targetId = data.substring(6).toInt();
    if (targetId == 0) return;

    int slot = findActive(targetId);
    if (slot < 0 && nodesDone >= MAX_NODES) return;

    int nextAddr;
    int line = memFind(targetId);
    if (slot >= 0) {
      nextAddr = receivers[slot].lora_addr;
      pendingAddrIsNew = false;
    } else if (line >= 0) {          // found in EEPROM => reuse old lora addr
      nextAddr = memRead(line).lora_addr;
      pendingAddrIsNew = false;
    } else {                         // unknown => take a free lora addr
      nextAddr = unassigned_lora_addrs.pop();
      if (nextAddr < 0) {
        Serial.println("[TX] No free LoRa address");
        return;
      }
      pendingAddrIsNew = true;
    }

    pendingId = targetId;
    pendingAddr = nextAddr;
    Serial.println("[TX] Received SETUP from " + String(targetId));
    sendTo(TEMP_ADDR, "SETADDR:" + String(targetId) + ":" + String(nextAddr));
    pendingTimer = millis();   // start the clock after the blocking send

  } else if (pendingId != 0 && data.startsWith("ACK:") && (uint16_t)data.substring(4).toInt() == pendingAddr) {
    int slot = findActive(pendingId);
    int line = memFind(pendingId);
    MacroData info;

    if (line >= 0) {   // known id: reuse its button, mark as recently used
      Serial.println("Found id " + String(pendingId) + " in EEPROM");
      info = memRead(line);
      memTouch(line);
    } else {           // new id: store it (evicting if the table is full)
      int button = 1;
      // Take a free button when a free line exists, else memAdd reuses the evicted one
      if (memFreeLine() >= 0) {
        button = unassigned_buttons.pop();
        if (!validButton(button)) button = 1;
      }
      MemoryData stored = memAdd(MemoryData(button, pendingId, pendingAddr));
      if (!stored.isValid()) {
        Serial.println("[TX] Could not store id " + String(pendingId));
        if (pendingAddrIsNew) unassigned_lora_addrs.insert(pendingAddr);
        pendingId = 0;
        return;
      }
      info = stored;
    }

    uint8_t s = (slot >= 0) ? slot : nodesDone;
    receivers[s] = ReceiverData(info.button, pendingId, pendingAddr);
    receivers[s].online = true;
    receivers[s].lastSeen = millis();
    if (slot < 0) nodesDone++;

    blinkLed(ledPin(receivers[s].button));
    Serial.println("Receiver " + String(pendingId) + " confirmed at address " +
                   String(receivers[s].lora_addr) + ", button " + String(receivers[s].button));
    memPrint();
    pendingId = 0;   // handshake finished
    if (nodesDone == MAX_NODES) {
      Serial.println("All " + String(MAX_NODES) + " receivers set up");
    }
  }
}

// Tell all possible receivers to re-pair
void resetAll() {
  Serial.println("[TX] Transmitter reset: notifying receivers");

  // collect every address a receiver could be listening on: active ones + ones saved in EEPROM
  IntSet addrs;
  for (uint8_t i = 0; i < nodesDone; i++) addrs.insert(receivers[i].lora_addr);
  for (int i = 0; i < MEM_LINES; i++) {
    MemoryData d = memRead(i);
    if (d.isValid()) addrs.insert(d.lora_addr);
  }
  for (int i = 0; i < addrs.size; i++) sendTo(addrs.values[i], "RESET");

  // a receiver in the middle of pairing sits on the temporary address
  if (pendingId != 0) sendTo(TEMP_ADDR, "RESET");

  // forget everything on this side
  memInit(true);
  for (uint8_t b = 1; b <= MAX_NODES; b++) digitalWrite(ledPin(b), LOW);
  for (uint8_t i = 0; i < MAX_NODES; i++) receivers[i] = ReceiverData();
  nodesDone = 0;
  pendingId = 0;
  heldCount = 0;      // drop queued messages from receivers that no longer exist
  InitSets();         // rebuild the free address and button pools
  Serial.println("[TX] Reset done, waiting for receivers to re-pair");
}

//------------------------------------calendar schedule------------------------------------
QueueHandle_t feedQueue;

#define FIRED_MAX 16
FeedReq fired[FIRED_MAX];
uint8_t firedCount = 0, firedNext = 0;

// Feedings already sent ensure one event triggers only once
bool alreadyFired(const FeedReq &r) {
  for (uint8_t i = 0; i < firedCount; i++) {
    if (fired[i].start == r.start && fired[i].button == r.button) return true;
  }
  return false;
}

// Record feeding event in ring buffer
void recordFired(const FeedReq &r) {
  fired[firedNext] = r;
  firedNext = (firedNext + 1) % FIRED_MAX;
  if (firedCount < FIRED_MAX) firedCount++;
}

// Find receiver on a given button (1-4), else -1
int findByButton(uint8_t button) {
  for (uint8_t i = 0; i < nodesDone; i++) {
    if (receivers[i].button == button) return i;
  }
  return -1;
}

// Send the feeding, unless it was already sent
void handleFeed(const FeedReq &r) {
  if (alreadyFired(r)) return;
  int s = findByButton(r.button);
  if (s < 0) {
    Serial.println("[CAL] Feeding for button " + String(r.button) + " but no receiver paired there, retrying next poll");
    return;
  }
  if (!receivers[s].online) {
    Serial.println("[CAL] Feeding for button " + String(r.button) + " but receiver " + String(receivers[s].id) + " is offline, retrying next poll");
    return;
  }
  Serial.println("[CAL] Scheduled feeding on button " + String(r.button) + ", receiver " + String(receivers[s].id));
  if (sendTo(receivers[s].lora_addr, "T")) recordFired(r);   // if the module refused, retry next poll
}

// GET the script output (Google answers with a redirect)
bool fetchCalendar(String &body) {
  WiFiClientSecure client;
  client.setInsecure();                  // no certificate check
  HTTPClient http;
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  http.setTimeout(15000);
  if (!http.begin(client, CALENDAR_URL)) {
    Serial.println("[CAL] http.begin failed");
    return false;
  }
  int code = http.GET();
  bool ok = (code == HTTP_CODE_OK);
  if (ok) body = http.getString();
  else Serial.println("[CAL] GET failed: " + String(code) + " " + http.errorToString(code));
  http.end();
  return ok;
}

// Queue every button of every event happening right now
void queueCurrentFeedings(const String &body, uint32_t now) {
  int pos = 0;
  while (pos < (int)body.length()) {
    int nl = body.indexOf('\n', pos);
    if (nl < 0) nl = body.length();
    String ln = body.substring(pos, nl);
    pos = nl + 1;
    ln.trim();
    if (!ln.length()) continue;
    if (ln.startsWith("ERROR")) { Serial.println("[CAL] Script: " + ln); continue; }

    int s1 = ln.indexOf(';');
    int s2 = ln.indexOf(';', s1 + 1);
    if (s1 < 0 || s2 < 0) continue;
    uint32_t start = strtoul(ln.substring(0, s1).c_str(), nullptr, 10);
    uint32_t end   = strtoul(ln.substring(s1 + 1, s2).c_str(), nullptr, 10);
    if (end < start + CAL_MIN_WINDOW) end = start + CAL_MIN_WINDOW;  // don't miss short events between polls
    if (now < start || now >= end) continue;                           // not happening now

    // "1,3" -> buttons 1 and 3, used as-is (calendar and transmitter both count from 1)
    String buttons = ln.substring(s2 + 1);
    for (unsigned i = 0; i < buttons.length(); i++) {
      int b = buttons[i] - '0';
      if (!validButton(b)) continue;
      FeedReq r = { start, (uint8_t)b };
      xQueueSend(feedQueue, &r, 0);   // queue full: dropped, comes back on the next poll
    }
  }
}

// Connect to wifi and timezone, try queueing events if calendar fetched successfully
void calendarTask(void *) {
  bool ntpStarted = false;
  for (;;) {
    if (WiFi.status() != WL_CONNECTED) {
      Serial.println("[CAL] WiFi not connected, retrying");
      WiFi.reconnect();
      vTaskDelay(pdMS_TO_TICKS(10000));
      continue;
    }
    if (!ntpStarted) {
      configTzTime(TZ_INFO, NTP_SERVER);   // keeps itself synced from now on
      ntpStarted = true;
      Serial.println("[CAL] WiFi connected, IP " + WiFi.localIP().toString());
    }
    time_t now = time(nullptr);
    if (now < 1700000000) {                // clock not set yet (still 1970)
      Serial.println("[CAL] Waiting for NTP time");
      vTaskDelay(pdMS_TO_TICKS(2000));
      continue;
    }

    String body;
    if (fetchCalendar(body)) {
      queueCurrentFeedings(body, (uint32_t)now);
    }
    vTaskDelay(pdMS_TO_TICKS(CAL_POLL_MS));
  }
}

void processLine(const String &line) {
  if (!line.startsWith("+RCV=")) return;   // +RCV=<addr>,<len>,<data>,<rssi>,<snr>
  Serial.println("[rx] " + line);
  int c1 = line.indexOf(',');
  int c2 = line.indexOf(',', c1 + 1);
  if (c1 < 0 || c2 < 0) return;
  uint16_t from = line.substring(5, c1).toInt();
  int len = line.substring(c1 + 1, c2).toInt();
  handleMessage(from, line.substring(c2 + 1, c2 + 1 + len));
}

void setup() {
  Serial.begin(115200);
  delay(1500);
  LoRa.begin(9600, SERIAL_8N1, LORA_RX_PIN, LORA_TX_PIN);  // check AT+IPR=9600 thru monitor sends +IPR=9600 back

  // ESP32: must reserve the EEPROM area before any EEPROM.get/put
  if (!EEPROM.begin(EEPROM_SIZE)) Serial.println("[err] EEPROM.begin failed");

  pinMode(LORA_RST_PIN, OUTPUT);
  digitalWrite(LORA_RST_PIN, HIGH);   // keep module out of reset
#if BTN_ACTIVE_LOW
  pinMode(TRANSMITTER_RST_PIN, INPUT_PULLUP);
#else
  pinMode(TRANSMITTER_RST_PIN, INPUT);   // same wiring as the other buttons (3.3V + pull-down)
#endif
  for (uint8_t b = 1; b <= MAX_NODES; b++) {
    pinMode(ledPin(b), OUTPUT);
    digitalWrite(ledPin(b), LOW);
#if BTN_ACTIVE_LOW
    pinMode(btnPin(b), INPUT_PULLUP);
#else
    pinMode(btnPin(b), INPUT);
#endif
  }

  delay(500);
  while (LoRa.available()) LoRa.read();
  if (!listen("AT")) Serial.println("No reply from module: check baud rate (AT+IPR), TX/RX wiring, 3.3V power");
  listen("AT+BAND=915000000");
  listen("AT+NETWORKID=6");
  listen("AT+PARAMETER=9,7,1,12");
  listen("AT+CRFOP=22");
  listen("AT+ADDRESS=" + String(TRANS_ADDR));
  InitSets();

  // WiFi + calendar: don't wait for WiFi here, so pairing and buttons work even without it
  feedQueue = xQueueCreate(8, sizeof(FeedReq));
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(NETWORK_SSID, NETWORK_PASSWORD);
  xTaskCreatePinnedToCore(calendarTask, "calendar", 12288, nullptr, 1, nullptr, 0);  // core 0, loop() is on core 1

  Serial.println("Transmitter ready");
}

void loop() {
  // per-receiver status: heartbeat timeout, offline blink, acknowledge LED off
  uint32_t nowMs = millis();
  for (uint8_t i = 0; i < nodesDone; i++) {
    ReceiverData &r = receivers[i];
    uint8_t led = ledPin(r.button);

    if (r.online && nowMs - r.lastSeen > HB_TIMEOUT) {
      r.online = false;
      r.ledOffAt = 0;
      Serial.println("[TX] Receiver " + String(r.id) + " on button " + String(r.button) +
                     " OFFLINE (no heartbeat for " + String(HB_TIMEOUT / 1000) + " s)");
    }
    if (!r.online) {
      digitalWrite(led, (nowMs / 500) % 2 ? HIGH : LOW);   // slow blink = offline
      continue;
    }
    if (r.ledOffAt && (long)(nowMs - r.ledOffAt) >= 0) {
      digitalWrite(led, LOW);
      r.ledOffAt = 0;
    }
  }

  // handle messages that arrived during a blocking send (oldest first)
  while (heldCount) {
    String h = held[0];
    for (uint8_t i = 1; i < heldCount; i++) held[i - 1] = held[i];
    heldCount--;
    processLine(h);
  }

  // handle messages received
  String line;
  while (readLine(line)) processLine(line);

  // scheduled feedings found by the calendar task
  FeedReq req;
  while (xQueueReceive(feedQueue, &req, 0) == pdTRUE) handleFeed(req);

  // setup message dropped: no ACK in time
  if (pendingId != 0 && (millis() - pendingTimer > ACK_TIMEOUT)) {
    Serial.println("[TX] No ACK for id: " + String(pendingId) + ", sending RESET");
    sendTo(TEMP_ADDR, "RESET");
    // give back an address that was taken from the pool for this attempt
    if (pendingAddrIsNew) unassigned_lora_addrs.insert(pendingAddr);
    pendingId = 0;
  }

  // transmitter reset button: act once per press, after it has been stable for RST_DEBOUNCE ms
  {
    const uint16_t RST_DEBOUNCE = 50;
    static bool lastRaw = false, handled = false;
    static uint32_t changedAt = 0;
#if BTN_ACTIVE_LOW
    bool raw = !digitalRead(TRANSMITTER_RST_PIN);
#else
    bool raw = digitalRead(TRANSMITTER_RST_PIN);
#endif
    if (raw != lastRaw) { lastRaw = raw; changedAt = millis(); }
    if (!raw) handled = false;
    else if (!handled && millis() - changedAt >= RST_DEBOUNCE) {
      handled = true;
      resetAll();
      return;
    }
  }

  // buttons: send one "T" per press (edge detect + lockout)
  for (uint8_t i = 0; i < nodesDone; i++) {
    uint8_t b = receivers[i].button;
#if BTN_ACTIVE_LOW
    bool down = !digitalRead(btnPin(b));
#else
    bool down = digitalRead(btnPin(b));
#endif
    uint32_t now = millis();
    if (down && !receivers[i].wasDown && now - receivers[i].lastSend >= SEND_LOCKOUT) {
      receivers[i].lastSend = now;
      Serial.println("[TX] Button " + String(b) + " -> receiver at address " + String(receivers[i].lora_addr));
      sendTo(receivers[i].lora_addr, "T");
    }
    receivers[i].wasDown = down;
  }
}
