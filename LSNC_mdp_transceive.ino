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

// #include <SoftwareSerial.h>
// #include <string.h>
// #define PushButton 7
// #define RST_Pin 8

// SoftwareSerial LoRa(2, 3);

// int Button_state = LOW;
// int Button_new = LOW;

// void setup() {
//   Serial.begin(115200);
//   LoRa.begin(115200);
//   pinMode(RST_Pin, OUTPUT);
//   digitalWrite(RST_Pin, HIGH);
//   delay(1000);
//   LoRa.println("AT+BAND=915000000");
//   delay(100);
//   LoRa.println("AT+ADDRESS=1");
//   delay(100);
//   LoRa.println("AT+NETWORKID=6");
//   delay(100);
//   LoRa.println("AT+PARAMETER=9,7,1,12");
//   delay(100);
//   LoRa.println("AT+CRFOP=22");
//   delay(100);

//   while(LoRa.available()) Serial.println(LoRa.readString());
//   Serial.println("Transmitter ready");

//   pinMode(PushButton, INPUT);
//   Button_state = digitalRead(PushButton);
// }

// void loop() {
//   static int last_button = HIGH;
//   int current_button = digitalRead(PushButton);
  
//   if(current_button == LOW && last_button == HIGH) {  // Button press
//     // Just send 'T' for toggle
//     LoRa.println("AT+SEND=2,1,T");
//     Serial.println("Toggle sent");
    
//     delay(50);  // Debounce
//   }
  
//   last_button = current_button;
// }


//--------------------------------------------------RECEIVER HERE-----------------------------------

#include <string.h>
#include <SoftwareSerial.h>
#define LED_pin 10
#define RST_Pin 8
#define motor_1a 5
#define motor_2a 6
#define motor_en 9

SoftwareSerial LoRa(2, 3);
volatile char last_command = 0;  // 'H' or 'L'
volatile bool new_data = false;

void setup() {
  Serial.begin(115200);
  LoRa.begin(115200);
  pinMode(RST_Pin, OUTPUT);
  digitalWrite(RST_Pin, HIGH);
  pinMode(motor_1a, OUTPUT);
  pinMode(motor_2a, OUTPUT);
  pinMode(motor_en, OUTPUT);
  
  // Fast configuration
  LoRa.println("AT+BAND=915000000");
  LoRa.println("AT+ADDRESS=2");
  LoRa.println("AT+NETWORKID=6");
  LoRa.println("AT+PARAMETER=9,7,1,12");
  LoRa.println("AT+CRFOP=22");
  
  delay(100);
  while(LoRa.available()) LoRa.read();  // Clear buffer
  
  Serial.println("Receiver ready");
  pinMode(LED_pin, OUTPUT);
  digitalWrite(LED_pin, LOW);
  analogWrite(motor_en, 50);
}

void loop() {
  while(LoRa.available()) {
    char c = LoRa.read();
    
    if(c == 'T') {  // Toggle command
      static bool led_state = false;
      led_state = !led_state;
      digitalWrite(LED_pin, led_state);
      digitalWrite(motor_1a, led_state);
      Serial.println(led_state ? "LED ON" : "LED OFF");
    }
    delay(50);
  }
  
}