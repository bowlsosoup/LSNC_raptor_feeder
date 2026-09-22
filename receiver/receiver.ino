// #include <SoftwareSerial.h>
// #include <string.h>
// #define PushButton 7
// #define RST_Pin 8
// SoftwareSerial LoRa(2, 3);
// String in_str;

// void setup() {
//   pinMode(RST_Pin, OUTPUT);
//   digitalWrite(RST_Pin, HIGH);
//   Serial.begin(115200);
//   LoRa.begin(115200);
  
//   Serial.println("Testing LoRa...");
//   LoRa.println("AT");
//   delay(500);
// //   in_str = "";
// //   while(LoRa.available()) {
// //     char c = LoRa.read();
// //     in_str += c;
// //     delay(10);  // Small delay to let more data arrive
// //   }
  
// //   Serial.println("Response: [" + in_str + "]");
  
// //   if(in_str.indexOf("+OK") >= 0) {
// //     Serial.println("LoRa module working!");
// //   } else {
// //     Serial.println("Unexpected response");
// //   }
// // }
//   if(LoRa.available()) {
//     in_str = LoRa.readString();
//     delay(500);
//     Serial.println(in_str);
//     if(in_str.indexOf("+OK") >= 0) {
//       Serial.println("LoRa module working!");
//     } else {
//       Serial.println("Unexpected response");
//     }
//   } else {
//     Serial.println("No response - check wiring/baud rate");
//   }
// }

// void loop() {

// }

//--------------------------------------------------RECEIVER HERE-----------------------------------

#include <string.h>
#include <SoftwareSerial.h>
#define LED_pin 10
#define RST_Pin 6
#define motor_1a 7
#define motor_2a 8
#define motor_en 9
#define limit1 2

SoftwareSerial LoRa(4, 5); //set to RX,TX, so 4 to LoRa Tx, 5 to LoRa Rx
volatile char last_command = 0;  // 'H' or 'L'
volatile bool new_data = false;

void limit_ISR() {
  digitalWrite(motor_1a, LOW);
  digitalWrite(LED_pin, LOW);
}

void setup() {
  Serial.begin(115200);
  LoRa.begin(115200);
  pinMode(RST_Pin, OUTPUT);
  digitalWrite(RST_Pin, HIGH);
  pinMode(motor_1a, OUTPUT);
  pinMode(motor_2a, OUTPUT);
  pinMode(motor_en, OUTPUT);
  pinMode(limit1, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(limit1), limit_ISR, LOW); //trigger when low
  // Fast configuration
  LoRa.println("AT+RESET");
  delay(100);
  LoRa.println("AT+BAND=915000000");
  delay(100);
  LoRa.println("AT+ADDRESS=2");
  delay(100);
  LoRa.println("AT+NETWORKID=6");
  delay(100);
  LoRa.println("AT+PARAMETER=9,7,1,12");
  delay(100);
  LoRa.println("AT+CRFOP=22");
  delay(100);
  // LoRa.println("AT+BAUD=115200");
  // delay(100);
  while(LoRa.available()) Serial.println(LoRa.readString());
  // while(LoRa.available()) LoRa.read();  // Clear buffer
  Serial.println("Receiver ready");
  pinMode(LED_pin, OUTPUT);
  digitalWrite(LED_pin, LOW);
  analogWrite(motor_en, 50);
}

void loop() {
  while(LoRa.available()) {
    char c = LoRa.read();
    
    if(c == 'T') {
      digitalWrite(LED_pin, HIGH);
      digitalWrite(motor_1a, HIGH);
      Serial.println(c);
    }
    delay(50);
  }
  
}