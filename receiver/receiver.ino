//------------------------------------receiver------------------------------------
#include <Wire.h>
#include <SoftwareSerial.h>
#include <SparkFunTMP102.h>
#include <EEPROM.h>

// ---------------- pins ----------------
// I2C (TMP102) is fixed on A4 = SDA, A5 = SCL
#define RST_PIN       8
#define LIMIT         2    // INT0
#define MOTOR1        7
#define MOTOR2        9
#define MOTOR_EN      6    // PWM
#define HEATER_PIN    10   // free now that LoRa moved to D4/D5
#define ADDR_RIGHT    0x48 // ADD0 -> GND
#define ADDR_LEFT     0x49 // ADD0 -> V+

// Set to 0 while testing with only the right sensor plugged in
#define USE_LEFT      1

// ----------------- previous id stored in memory --------
const int MEMORY_ADDR = 0;
typedef struct
{
  uint16_t OLD_ID;
  bool VALID;
} DATA;

DATA old_data;
// ---------------- temperature ----------------
const uint16_t TEMP_INTERVAL = 250;   // ms between reads
const float HEAT_ON_BELOW  = 12.0;    // C: heater on when all sensors below this
const float HEAT_OFF_ABOVE = 15.0;    // C: heater off when any sensor reaches this
uint32_t prevTempTime = 0;
bool heaterOn = false;
TMP102 sensorRight;
TMP102 sensorLeft;

// ---------------- LoRa ----------------
SoftwareSerial LoRa(5, 4);  // D5 = RX (to LoRa TXD), D4 = TX (to LoRa RXD)
const uint16_t TRANS_ADDR = 1;
const uint16_t TEMP_ADDR  = 9;
uint16_t myAddr = TEMP_ADDR;
uint16_t id = 0;
bool assigned = false;

// ---------------- limit switch ----------------
volatile bool pressed = false;
volatile uint32_t prevTime = 0;
const uint16_t DEBOUNCE = 40;

// randomly generate receiver unique id
void generateId() {
  randomSeed(analogRead(A0) + micros());
  id = random(1000, 9999);
  Serial.println("[RX] Generated new ID: " + String(id));
}

// module answers every command w/ +OK/+ERR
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

void handleMessage(const String &data) {
  // toggle command
  if (data == "T") {
    Serial.println("[RX] Transmitter sent toggle command to this receiver module");
    analogWrite(MOTOR_EN, 150);
    sendTo(TRANS_ADDR, "T:" + String(id));
    return;
  }

  if (assigned) return;

  // id assignment failed, try again
  if (data == "RESET") {
    Serial.println("[RX ERROR] Transmitter broadcasted RESET. Retrying...");
    generateId();
    delay(random(100, 500));
    return;
  }

  if (data.startsWith("SETADDR:")) {  // SETADDR:<targetID>:<assignedAddr>
    int c1 = data.indexOf(':', 8);
    uint16_t targetId = data.substring(8, c1).toInt();
    uint16_t assignedAddr = data.substring(c1 + 1).toInt();

    if (targetId == id) {
      myAddr = assignedAddr;
      listen("AT+ADDRESS=" + String(myAddr));
      assigned = true;
      Serial.println("[RX SUCCESS] Assigned to address " + String(myAddr));

      // repeat ACK in case one drops
      for (int i = 0; i < 3; i++) {
        sendTo(TRANS_ADDR, "ACK:" + String(myAddr));
        delay(200);
      }

      // save confirmed data to EEPROM
      old_data.OLD_ID = id;
      old_data.VALID = true;
      EEPROM.put(MEMORY_ADDR, old_data);
    } else {
      Serial.println("[RX] " + String(id) + " ignored SETADDR meant for ID: " + String(targetId));
    }
  }
}

void limitISR() {
  uint32_t now = millis();
  if (now - prevTime < DEBOUNCE) return;
  prevTime = now;
  pressed = true;
}

// Non-blocking: just reports what is present. checkTemps() re-checks every cycle,
// so a sensor plugged in later is picked up automatically.
void tmp102Setup() {
  bool rightOK = sensorRight.begin(ADDR_RIGHT);
  Serial.println(rightOK ? "Right TMP102 found" : "Right TMP102 missing");
#if USE_LEFT
  bool leftOK = sensorLeft.begin(ADDR_LEFT);
  Serial.println(leftOK ? "Left TMP102 found" : "Left TMP102 missing");
#endif
  heaterOn = false;
  digitalWrite(HEATER_PIN, LOW);
}

bool sensorPresent(uint8_t addr) {
  Wire.beginTransmission(addr);
  return Wire.endTransmission() == 0;
}

void printTemp(const char *label, bool ok, float t) {
  Serial.print(label);
  if (ok) Serial.print(t, 2); else Serial.print("--");
}

void checkTemps() {
  if (millis() - prevTempTime < TEMP_INTERVAL) return;
  prevTempTime = millis();

  bool okR = sensorPresent(ADDR_RIGHT);
  float tR = okR ? sensorRight.readTempC() : NAN;
  bool fault = !okR || tR < -40 || tR > 125;

  bool okL = true;
  float tL = NAN;
#if USE_LEFT
  okL = sensorPresent(ADDR_LEFT);
  tL = okL ? sensorLeft.readTempC() : NAN;
  fault = fault || !okL || tL < -40 || tL > 125;
#endif

  if (fault) {
    heaterOn = false;                       // fail-safe: heater off on any bad/missing sensor
  } else {
    bool anyHot  = tR >= HEAT_OFF_ABOVE;
    bool allCold = tR <  HEAT_ON_BELOW;
#if USE_LEFT
    anyHot  = anyHot  || tL >= HEAT_OFF_ABOVE;
    allCold = allCold && tL <  HEAT_ON_BELOW;
#endif
    if (anyHot) heaterOn = false;
    else if (allCold) heaterOn = true;      // between the two thresholds: keep previous state
  }
  digitalWrite(HEATER_PIN, heaterOn ? HIGH : LOW);

  printTemp("R: ", okR, tR);
#if USE_LEFT
  printTemp("  L: ", okL, tL);
#endif
  Serial.print(fault ? "  FAULT" : "");
  Serial.println(heaterOn ? "  heater ON" : "  heater OFF");
}

void setup() {
  Serial.begin(115200);
  Serial.println("starting up");
  LoRa.begin(9600);
  pinMode(RST_PIN, OUTPUT);
  digitalWrite(RST_PIN, HIGH);
  pinMode(MOTOR1, OUTPUT);
  pinMode(MOTOR2, OUTPUT);
  pinMode(MOTOR_EN, OUTPUT);
  pinMode(HEATER_PIN, OUTPUT);
  digitalWrite(HEATER_PIN, LOW);
  analogWrite(MOTOR_EN, 0);
  delay(500);

  while (LoRa.available()) LoRa.read();
  if (!listen("AT")) Serial.println("No reply from module: check baud rate (AT+IPR), TX/RX wiring, 3.3V power");
  listen("AT+BAND=915000000");
  listen("AT+NETWORKID=6");
  listen("AT+PARAMETER=9,7,1,12");
  listen("AT+CRFOP=22");
  listen("AT+ADDRESS=" + String(TEMP_ADDR));

  pinMode(LIMIT, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(LIMIT), limitISR, FALLING);
  digitalWrite(MOTOR1, HIGH);
  digitalWrite(MOTOR2, LOW);

  Wire.begin();
  Wire.setWireTimeout(3000, true);  // auto-reset the bus if it hangs
  tmp102Setup();
  Serial.println("Receiver ready");
  TryIdFromMemory();
}

void loop() {
  // read messages from module
  static String line;
  while (LoRa.available()) {
    char c = LoRa.read();
    if (c != '\n') { line += c; continue; }
    line.trim();
    if (line.startsWith("+RCV=")) {
      Serial.println("[rx] " + line);
      int c1 = line.indexOf(',');
      int c2 = line.indexOf(',', c1 + 1);
      int len = line.substring(c1 + 1, c2).toInt();
      handleMessage(line.substring(c2 + 1, c2 + 1 + len));
    }
    line = "";
  }

  // keep requesting an address, with jitter so receivers don't collide
  static unsigned long last = 0, interval = 3000;
  if (!assigned && millis() - last > interval) {
    last = millis();
    interval = 3000 + random(0, 2000);
    Serial.println("Sending SETUP with id " + String(id));
    sendTo(TRANS_ADDR, "SETUP:" + String(id));
  }

  // limit switch hit: stop motor
  if (pressed) {
    pressed = false;
    // analogWrite(MOTOR_EN, 0);
    digitalWrite(MOTOR1, LOW);
    digitalWrite(MOTOR2, HIGH);
    analogWrite(MOTOR_EN, 100);
    delay(5);
    analogWrite(MOTOR_EN, 0);
    digitalWrite(MOTOR1, HIGH);
    digitalWrite(MOTOR2, LOW);
    Serial.println("limit hit, motor stopped");
  }

  checkTemps();
}

void TryIdFromMemory() {
  DATA prev_data;
  EEPROM.get(MEMORY_ADDR, prev_data);
  if (prev_data.VALID) {
    id = prev_data.OLD_ID;
    Serial.println("[RX] Found old ID in memory: " + String(id));
  } else {
    generateId();
  }
}
