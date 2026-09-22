//------------------------------------transmitter------------------------------------
#include <string.h>
#include <SoftwareSerial.h>
#define LED_pin 2
#define RST_Pin 6

#define btn_0 3
#define btn_1 9
#define btn_2 10
#define btn_3 11

volatile bool pressed = false;
volatile uint32_t prev_time = 0;
const uint16_t DEBOUNCE = 40;

SoftwareSerial LoRa(4, 5); //set to RX,TX, so 4 to LoRa Tx, 5 to LoRa Rx
// int button = LOW;

void btn_ISR() {
  uint32_t curr_time = millis();
  if(curr_time - prev_time < DEBOUNCE) {
    return;
  }
  prev_time = curr_time;
  pressed = true;
}

void setup() {
  Serial.begin(115200);
  LoRa.begin(9600);
  pinMode(RST_Pin, OUTPUT);
  digitalWrite(RST_Pin, HIGH);
  pinMode(btn_0, INPUT);
  pinMode(LED_pin, OUTPUT);
  // Fast configuration
  // LoRa.println("AT+RESET");
  // delay(100);
  LoRa.println("AT+BAND=915000000");
  delay(100);
  LoRa.println("AT+ADDRESS=1");
  delay(100);
  LoRa.println("AT+NETWORKID=6");
  delay(100);
  LoRa.println("AT+PARAMETER=9,7,1,12");
  delay(100);
  LoRa.println("AT+CRFOP=22");
  delay(100);
  LoRa.println("AT+IPR=9600");
  delay(100);
  LoRa.end();
  LoRa.begin(9600);
  // while(LoRa.available()) Serial.println(LoRa.readString());
  // while(LoRa.available()) LoRa.read();  // Clear buffer
  attachInterrupt(digitalPinToInterrupt(btn_0), btn_ISR, FALLING);


  Serial.println("Transmitter ready");
}

void loop() {
  // int button = digitalRead(LED_pin);
  // Serial.println(button);
  // if (!button) {
  //   LoRa.println("AT+SEND=2,3,ZlX");
  //   Serial.println("Toggle sent");
  //   delay(100);
  // }
  if(pressed) {
    pressed = false;
    digitalWrite(LED_pin, HIGH);
    LoRa.println("AT+SEND=2,1,l");
    delay(50);
    Serial.println("Toggle sent");
    digitalWrite(LED_pin, LOW);
  }

  
}






// #include <SoftwareSerial.h>

// #define BUTTON_PIN 2
// #define LED_PIN    3
// #define RST_Pin    11

// SoftwareSerial LoRa(13, 12);

// volatile bool pressed = false;
// volatile uint32_t prev_time = 0;
// const uint16_t DEBOUNCE = 80;

// void btn_ISR() {
//   uint32_t curr = millis();
//   if (curr - prev_time < DEBOUNCE) return;
//   prev_time = curr;
//   pressed = true;
// }

// void setup() {
//   Serial.begin(115200);
//   LoRa.begin(115200);           // Start at default baud
  
//   pinMode(RST_Pin, OUTPUT);
//   digitalWrite(RST_Pin, HIGH);
//   pinMode(BUTTON_PIN, INPUT_PULLUP);
//   pinMode(LED_PIN, OUTPUT);
//   digitalWrite(LED_PIN, LOW);
  
//   delay(500);                    // Let module boot
  
//   LoRa.println("AT+RESET");      delay(200);
//   LoRa.println("AT+BAND=915000000"); delay(100);
//   LoRa.println("AT+ADDRESS=1");  delay(100);
//   LoRa.println("AT+NETWORKID=6"); delay(100);
//   LoRa.println("AT+PARAMETER=9,7,1,12"); delay(100);
//   LoRa.println("AT+CRFOP=22");   delay(100);
//   LoRa.println("AT+IPR=9600");   delay(200);
  
//   LoRa.end();
//   LoRa.begin(9600);              // Now at 9600
//   delay(100);
  
//   // Drain any boot-up messages
//   while (LoRa.available()) LoRa.read();
  
//   attachInterrupt(digitalPinToInterrupt(BUTTON_PIN), btn_ISR, FALLING);
//   Serial.println("Transmitter ready");
// }

// void loop() {
//   if (pressed) {
//     pressed = false;
//     digitalWrite(LED_PIN, HIGH);
//     LoRa.println("AT+SEND=2,1,l");
//     Serial.println("Toggle sent");
//     delay(50);                   // Let TX complete
//     digitalWrite(LED_PIN, LOW);
//   }
// }
