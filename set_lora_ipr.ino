#define LORA_RX_PIN D3   // to LoRa TXD
#define LORA_TX_PIN D4   // to LoRa RXD

HardwareSerial &LoRa = Serial1;

void setup() {
  Serial.begin(115200);
  delay(1500);
  // 1. Type AT into Serial Monitor, continue onwards if you receive +OK (ensure serial monitor has NL & CR on at 115200 baud)
  // 2. Type AT+IPR=9600 into Serial Monitor, continue onwards if you receive junk/mystery text
  // 3. Change Lora.begin(...) to use Lora.begin(9600,...)
  // 4. Upload code again
  // 5. Type AT into Serial Monitor. If you see +OK (w/ serial monitor at 115200 baud and NL & CR on), you're all set
  LoRa.begin(115200, SERIAL_8N1, LORA_RX_PIN, LORA_TX_PIN);
}

void loop() {
  // USB Serial Monitor -> LoRa
  while (Serial.available()) {
    LoRa.write(Serial.read());
  }

  // LoRa -> USB Serial Monitor
  while (LoRa.available()) {
    Serial.write(LoRa.read());
  }
}
