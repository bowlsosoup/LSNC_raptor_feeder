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


//--------------------------------------------------TRANSMITTER HERE-----------------------------------

#include <SoftwareSerial.h>
#include <string.h>
#define PushButton 7
#define RST_Pin 8
SoftwareSerial LoRa(4, 5); //set to RX,TX, so 4 to LoRa Tx, 5 to LoRa Rx

int Button_state = LOW;
int Button_new = LOW;

void setup() {
  Serial.begin(115200);
  LoRa.begin(115200);
  pinMode(RST_Pin, OUTPUT);
  digitalWrite(RST_Pin, HIGH);
  delay(1000);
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

  while(LoRa.available()) Serial.println(LoRa.readString());
  Serial.println("Transmitter ready");

  pinMode(PushButton, INPUT);
  Button_state = digitalRead(PushButton);
}

void loop() {
  static int last_button = HIGH;
  int current_button = digitalRead(PushButton);
  
  if(current_button == LOW && last_button == HIGH) {  // Button press
    // Just send 'T' for toggle
    LoRa.println("AT+SEND=2,1,T");
    Serial.println("Toggle sent");
    
    delay(50);  // Debounce
  }
  
  last_button = current_button;
}
