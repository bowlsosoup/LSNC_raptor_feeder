//------------------------------------transmitter------------------------------------
#include <SoftwareSerial.h>
#include <EEPROM.h>

#define RECEIVERS_RST_PIN 2
//-----------------NEW PINOUT-----------------
#define LORA_RST_PIN 5
#define btn_0 6
#define btn_1 7
#define btn_2 8
#define btn_3 9

//-----------------OLD PINOUT-----------------
// #define LORA_RST_PIN 6
// #define btn_0 9
// #define btn_1 10
// #define btn_2 11
// #define btn_3 12

#define led_0 17   // A3
#define led_1 16   // A2
#define led_2 15   // A1
#define led_3 14   // A0

// 0 = buttons wired to 5V with external pull-downs (pressed = HIGH)
// 1 = buttons wired to GND (internal pull-ups, pressed = LOW)
#define BTN_ACTIVE_LOW 0

struct MacroData {
  uint8_t btn_macro;
  uint8_t led_macro;
  uint16_t id;

  MacroData(uint8_t btn = 0, uint8_t led = 0, uint16_t _id = 0)
    : btn_macro(btn), led_macro(led), id(_id) {}
};

struct MemoryData : public MacroData {
  MemoryData(uint8_t btn = 0, uint8_t led = 0, uint16_t _id = 0)
    : MacroData(btn, led, _id) {}
};

struct ReceiverData : public MacroData {
  uint16_t lora_addr;
  bool wasDown;
  uint32_t lastSend;
  uint32_t ledOffAt;

  ReceiverData(uint8_t btn = 0, uint8_t led = 0, uint16_t addr = 9, uint16_t _id = 0)
    : MacroData(btn, led, _id),
      lora_addr(addr),
      wasDown(false),
      lastSend(0),
      ledOffAt(0) {}
};
int MEMORY_ADDR = 0;

// OLD PINOUT: SoftwareSerial LoRa(4, 5);  // D3 = RX (to LoRa TXD), D4 = TX (to LoRa RXD)
SoftwareSerial LoRa(3, 4);  // D3 = RX (to LoRa TXD), D4 = TX (to LoRa RXD)

const uint16_t TRANS_ADDR = 1;
const uint16_t TEMP_ADDR = 9;   // temporary address unassigned receivers sit on
const uint16_t FIRST_NODE = 2;  // first receiver gets address 2
const uint8_t  MAX_NODES = 4;
const uint16_t ACK_TIMEOUT = 3000;
const uint16_t DEBOUNCE = 40;
const uint16_t SEND_LOCKOUT = 750;   // min ms between presses sent per button
const uint16_t LED_ON_MS = 1000;

const uint8_t BTN_PINS[MAX_NODES] = {btn_0, btn_1, btn_2, btn_3};
const uint8_t LED_PINS[MAX_NODES] = {led_0, led_1, led_2, led_3};

uint8_t nodesDone = 0;  // receivers that have confirmed their address
uint16_t pendingId = 0;
uint16_t pendingAddr = 0;
unsigned long pendingTimer = 0;
ReceiverData receivers[MAX_NODES];

String heldRx;  // an +RCV line that arrived while waiting for +OK

// module answers every command w/ +OK / +ERR
bool waitOK(uint16_t timeout = 1000) {
  static String line;
  unsigned long t = millis();
  while (millis() - t < timeout) {
    while (LoRa.available()) {
      char c = LoRa.read();
      if (c != '\n') { line += c; continue; }
      line.trim();
      if (line.length()) Serial.println("[module] " + line);
      bool ok = line.startsWith("+OK"), err = line.startsWith("+ERR");
      if (line.startsWith("+RCV=") && heldRx.length() == 0) heldRx = line;  // keep it, loop() handles it
      line = "";
      if (ok || err) return ok;
    }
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

void handleMessage(uint16_t from, const String &data) {
  // receiver acknowledged a button press: light that receiver's LED here
  if (data.startsWith("T:")) {
    uint16_t recId = data.substring(2).toInt();
    for (uint8_t i = 0; i < nodesDone; i++) {
      if (receivers[i].id == recId) {
        digitalWrite(receivers[i].led_macro, HIGH);
        receivers[i].ledOffAt = millis() + LED_ON_MS;   // switched off in loop()
      }
    }
    return;
  }

  if (nodesDone >= MAX_NODES) return;
  uint16_t nextAddr = FIRST_NODE + nodesDone;

  if (data.startsWith("SETUP:")) {  // SETUP:<id>
    if (pendingId != 0) return;     // one handshake at a time
    int c1 = data.indexOf(':');
    int c2 = data.indexOf(':', c1 + 1);   // -1 when no old data was sent
    String idStr = (c2 < 0) ? data.substring(c1 + 1) : data.substring(c1 + 1, c2);
    uint16_t targetId = idStr.toInt();
    if (targetId == 0) return;
    pendingId = targetId;
    pendingAddr = nextAddr;
    Serial.println("[TX] Received SETUP from " + String(targetId));
    sendTo(TEMP_ADDR, "SETADDR:" + String(targetId) + ":" + String(nextAddr));
    pendingTimer = millis();   // start the clock after the blocking send
  } else if (pendingId != 0 && data.startsWith("ACK:") && data.substring(4).toInt() == pendingAddr) {
    // iterate through EEPROM to see if we have mapped this to a button and led already
    MEMORY_ADDR = 0;
    bool flag = false;
    for(int i = 0; i < nodesDone; i++) {
      MemoryData mem_data;
      EEPROM.get(MEMORY_ADDR, mem_data);
      if (mem_data.id == pendingId) {
        receivers[nodesDone] = ReceiverData(mem_data.btn_macro, mem_data.led_macro, pendingAddr, mem_data.id);
        flag = true;
      }
      MEMORY_ADDR += sizeof(mem_data);
    }

    // not found in EEPROM
    if (!flag) {
      receivers[nodesDone] = ReceiverData(BTN_PINS[nodesDone], LED_PINS[nodesDone], pendingAddr, pendingId);
      MemoryData mem_data = MemoryData(BTN_PINS[nodesDone], LED_PINS[nodesDone], pendingId);
      EEPROM.put(MEMORY_ADDR, mem_data);
      MEMORY_ADDR = nodesDone * sizeof(MemoryData);
    }
    nodesDone++;
    Serial.println("Receiver " + String(pendingId) + " confirmed at address " + String(pendingAddr));
    pendingId = 0;   // handshake finished
    if (nodesDone == MAX_NODES) Serial.println("All " + String(MAX_NODES) + " receivers set up");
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
  LoRa.begin(9600);  // check AT+IPR=9600 thru monitor sends +IPR=9600 back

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
  Serial.println("Transmitter ready");
}

void loop() {
  // turn off receiver-acknowledge LEDs when their time is up
  for (uint8_t i = 0; i < nodesDone; i++) {
    if (receivers[i].ledOffAt && (long)(millis() - receivers[i].ledOffAt) >= 0) {
      digitalWrite(receivers[i].led_macro, LOW);
      receivers[i].ledOffAt = 0;
    }
  }

  // handle a message that arrived during a blocking send
  if (heldRx.length()) {
    String h = heldRx;
    heldRx = "";
    processLine(h);
  }

  // handle messages received
  static String line;
  while (LoRa.available()) {
    char c = LoRa.read();
    if (c != '\n') { line += c; continue; }
    line.trim();
    processLine(line);
    line = "";
  }

  // setup message dropped: no ACK in time
  if (pendingId != 0 && (millis() - pendingTimer > ACK_TIMEOUT)) {
    Serial.println("[TX] No ACK for id: " + String(pendingId) + ", sending RESET");
    sendTo(TEMP_ADDR, "RESET");
    pendingId = 0;
  }

  // buttons: send one "T" per press (edge detect + debounce + lockout)
  for (uint8_t i = 0; i < nodesDone; i++) {
#if BTN_ACTIVE_LOW
    bool down = !digitalRead(receivers[i].btn_macro);
#else
    bool down = digitalRead(receivers[i].btn_macro);
#endif
    uint32_t now = millis();
    if (down && !receivers[i].wasDown && now - receivers[i].lastSend >= SEND_LOCKOUT) {
      receivers[i].lastSend = now;
      Serial.println("[TX] Button " + String(i + 1) + " -> receiver at address " + String(receivers[i].lora_addr));
      sendTo(receivers[i].lora_addr, "T");
    }
    receivers[i].wasDown = down;
  }
}
