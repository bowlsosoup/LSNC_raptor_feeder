//------------------------------------transmitter------------------------------------
#include <EEPROM.h>

#define RECEIVERS_RST_PIN D2
#define LORA_RST_PIN D5
#define btn_0 D6
#define btn_1 D7
#define btn_2 D8
#define btn_3 D9

#define led_0 A3
#define led_1 A2
#define led_2 A1
#define led_3 A0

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
IntSet unassigned_macro_idx;
HardwareSerial &LoRa = Serial1;

const uint16_t TRANS_ADDR   = 1;
const uint16_t TEMP_ADDR    = 9;    // temporary address unassigned receivers sit on
const uint8_t  MAX_NODES    = 4;
const uint16_t ACK_TIMEOUT  = 3000;
const uint16_t SEND_LOCKOUT = 750;  // min ms between presses sent per button
const uint16_t LED_ON_MS    = 1000;

const uint8_t BTN_PINS[MAX_NODES] = {btn_0, btn_1, btn_2, btn_3};
const uint8_t LED_PINS[MAX_NODES] = {led_0, led_1, led_2, led_3};

//------------------------------------data types------------------------------------
struct MacroData {
  uint8_t macro_idx;
  uint16_t id;
  uint16_t lora_addr;

  MacroData(uint8_t _macro_idx = 0, uint16_t _id = 0, uint16_t addr = 9)
    : macro_idx(_macro_idx), id(_id), lora_addr(addr) {}
};

// One line of the EEPROM cache
struct MemoryData : public MacroData {
  uint8_t valid;   // 1 = line in use
  uint32_t lru;    // age: 0 = most recently used, bigger = older

  MemoryData(uint8_t _macro_idx = 0, uint16_t _id = 0, uint16_t addr = 9)
    : MacroData(_macro_idx, _id, addr), valid(0), lru(0) {}

  bool isValid() const { return valid == 1; }
};

struct ReceiverData : public MacroData {
  bool wasDown;
  uint32_t lastSend;
  uint32_t ledOffAt;

  ReceiverData(uint8_t _macro_idx = 0, uint16_t _id = 0, uint16_t addr = 9)
    : MacroData(_macro_idx, _id, addr), wasDown(false), lastSend(0), ledOffAt(0) {}
};

uint8_t nodesDone = 0;  // receivers that have confirmed their address this session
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
#define EEPROM_MAGIC 0xA5  // arbitrary value set as a marker byte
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

// Format the table the first time this sketch runs on a chip
void memInit() {
  if (EEPROM.read(EEPROM_MAGIC_ADDR) != EEPROM_MAGIC) {
    Serial.println("EEPROM not formatted, clearing mapping table");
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

// Store a new mapping, evicting the LRU line if needed. Returns stored data (macro_idx may change on eviction)
// valid == 0 on failure.
MemoryData memAdd(MemoryData nd) {
  int line = memFreeLine();
  if (line < 0) {
    line = memLRULine();
    if (line < 0) return MemoryData();
    MemoryData ev = memRead(line);
    nd.macro_idx = ev.macro_idx;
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
                   ": id = " + String(d.id) + " macro_idx = " + String(d.macro_idx) +
                   " lora addr = " + String(d.lora_addr) + " age = " + String(d.lru));
  }
  Serial.println("---");
}

// On startup initialize free lora addrs and macro indices, reserve those already in memory
void InitSets() {
  memInit();
  for (int i = 2; i < 9; i++) {
    unassigned_lora_addrs.insert(i);
  }
  for (int i = 0; i < MAX_NODES; i++) {
    unassigned_macro_idx.insert(i);
  }

  for (int i = 0; i < MEM_LINES; i++) {
    MemoryData d = memRead(i);
    if (d.isValid()) {
      unassigned_lora_addrs.remove(d.lora_addr);
      unassigned_macro_idx.remove(d.macro_idx);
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

void handleMessage(uint16_t from, const String &data) {
  // receiver acknowledged a button press: light that receiver's LED here
  if (data.startsWith("T:")) {
    uint16_t recId = data.substring(2).toInt();
    for (uint8_t i = 0; i < nodesDone; i++) {
      if (receivers[i].id == recId) {
        digitalWrite(LED_PINS[receivers[i].macro_idx], HIGH);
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

    if (line >= 0) {   // known id: reuse macro idx, mark as recently used
      Serial.println("Found id " + String(pendingId) + " in EEPROM");
      info = memRead(line);
      memTouch(line);
    } else {           // new id: store it (evicting if the table is full)
      int macro_idx = 0;
      // Take macro idx when a free line exists else reuse evicted macro idx
      if (memFreeLine() >= 0) {
        macro_idx = unassigned_macro_idx.pop();
        if (macro_idx < 0) macro_idx = 0;
      }
      MemoryData stored = memAdd(MemoryData(macro_idx, pendingId, pendingAddr));
      if (!stored.isValid()) {
        Serial.println("[TX] Could not store id " + String(pendingId));
        if (pendingAddrIsNew) unassigned_lora_addrs.insert(pendingAddr);
        pendingId = 0;
        return;
      }
      info = stored;
    }

    uint8_t s = (slot >= 0) ? slot : nodesDone;
    receivers[s] = ReceiverData(info.macro_idx, pendingId, pendingAddr);
    if (slot < 0) nodesDone++;

    blinkLed(LED_PINS[receivers[s].macro_idx]);
    Serial.println("Receiver " + String(pendingId) + " confirmed at address " +
                   String(receivers[s].lora_addr) + ", macro " + String(receivers[s].macro_idx));
    memPrint();
    pendingId = 0;   // handshake finished
    if (nodesDone == MAX_NODES) {
      Serial.println("All " + String(MAX_NODES) + " receivers set up");
    }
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
  for (uint8_t i = 0; i < MAX_NODES; i++) {
    pinMode(LED_PINS[i], OUTPUT);
    digitalWrite(LED_PINS[i], LOW);
#if BTN_ACTIVE_LOW
    pinMode(BTN_PINS[i], INPUT_PULLUP);
#else
    pinMode(BTN_PINS[i], INPUT);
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
  Serial.println("Transmitter ready");
}

void loop() {
  // turn off receiver-acknowledge LEDs when their time is up
  for (uint8_t i = 0; i < nodesDone; i++) {
    if (receivers[i].ledOffAt && (long)(millis() - receivers[i].ledOffAt) >= 0) {
      digitalWrite(LED_PINS[receivers[i].macro_idx], LOW);
      receivers[i].ledOffAt = 0;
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

  // setup message dropped: no ACK in time
  if (pendingId != 0 && (millis() - pendingTimer > ACK_TIMEOUT)) {
    Serial.println("[TX] No ACK for id: " + String(pendingId) + ", sending RESET");
    sendTo(TEMP_ADDR, "RESET");
    // give back an address that was taken from the pool for this attempt
    if (pendingAddrIsNew) unassigned_lora_addrs.insert(pendingAddr);
    pendingId = 0;
  }

  // buttons: send one "T" per press (edge detect + lockout)
  for (uint8_t i = 0; i < nodesDone; i++) {
    uint8_t m = receivers[i].macro_idx;
#if BTN_ACTIVE_LOW
    bool down = !digitalRead(BTN_PINS[m]);
#else
    bool down = digitalRead(BTN_PINS[m]);
#endif
    uint32_t now = millis();
    if (down && !receivers[i].wasDown && now - receivers[i].lastSend >= SEND_LOCKOUT) {
      receivers[i].lastSend = now;
      Serial.println("[TX] Button " + String(m) + " -> receiver at address " + String(receivers[i].lora_addr));
      sendTo(receivers[i].lora_addr, "T");
    }
    receivers[i].wasDown = down;
  }
}
