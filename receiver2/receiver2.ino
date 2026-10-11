//-----------------------------------------receiver-----------------------------------------

#include <string.h>
#include <SoftwareSerial.h>
#include <SparkFunTMP102.h>

#define LED_pin 3
// #define RST_Pin 11
#define RST_Pin 8

#define limit 2
#define motor2 7
#define motor1 9
#define motor_en 6

// #define heater 10
TMP102 sensorRight; // default I2C address = 0x49
TMP102 sensorLeft; // default I2C address = 0x48

// SoftwareSerial LoRa(13, 12); //set to RX,TX, so 4 to LoRa Tx, 5 to LoRa Rx
SoftwareSerial LoRa(10, 11);
volatile char last_command = 0;  // 'H' or 'L'
char readChar;
const char StartPacket = 'Z';
const char EndPacket = 'X';
char command[2];

volatile bool pressed = false;
volatile uint32_t prev_time = 0;
const uint16_t DEBOUNCE = 40;

volatile uint32_t prev_time_heat = 0;
const uint16_t DEBOUNCE_HEAT = 1000;
float tempCLeft = 0.0;
float tempCRight = 0.0;

void limit_ISR() {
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
  pinMode(LED_pin, OUTPUT);
  pinMode(motor1, OUTPUT);
  pinMode(motor2, OUTPUT);
  // Fast configuration
  // LoRa.println("AT+RESET");
  // delay(100);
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
  LoRa.println("AT+IPR=9600");
  delay(100);
  LoRa.end();
  LoRa.begin(9600);
  // while(LoRa.available()) Serial.println(LoRa.readString());
  // while(LoRa.available()) LoRa.read();  // Clear buffer

  pinMode(limit, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(limit), limit_ISR, FALLING); //trigger when low

  Wire.begin();
  // tmp102_setup();

  Serial.println("Receiver ready");
  // analogWrite(motor_en, 80);
  digitalWrite(motor1, HIGH);
  digitalWrite(motor2, LOW);

  digitalWrite(LED_pin, LOW);
}

void loop() {
  if(LoRa.available()) {
    String res = LoRa.readStringUntil('\n');
    res.trim();

    if(res.startsWith("+RCV=")) {
      parsePacket(res);
    }
  }
  if(pressed) {
    pressed = false;
    digitalWrite(LED_pin, LOW);
    analogWrite(motor_en, 0);
    Serial.println("limit sent");
    delay(50);
  }

  //still blocking
  // uint32_t curr_time_heat = millis();
  // if(curr_time_heat - prev_time_heat >= DEBOUNCE_HEAT) {
  //   tempCRight = sensorRight.readTempC();
  //   tempCLeft = sensorLeft.readTempC();

  //   if (tempCRight <= 5 || tempCLeft <= 5) {
  //     digitalWrite(heater, HIGH);
  //   }
  //   else {
  //     digitalWrite(heater, LOW);
  //   }
  //   prev_time_heat = curr_time_heat;
  // }



  // float tempFRight = (tempCRight * 9/5) + 32;
  // float tempFLeft = (tempCLeft * 9/5) + 32;

  // Serial.print(tempFRight);
  // Serial.print(",");
  // Serial.println(tempFLeft);

}

void tmp102_setup() {
  while(!sensorRight.begin(0x48)){
    Serial.println("TMP102 Right not detected. Check wiring!");
  }

  while(!sensorLeft.begin(0x49)){
    Serial.println("TMP102 Left not detected. Check wiring!");
  }

  Serial.println("Right & Left Conected!");
  return;
}

void parsePacket(String res) {
  int firstComma = res.indexOf(',');
  if (firstComma == -1) return;

  int sendAddr = res.substring(5, firstComma).toInt();

  int secondComma = res.indexOf(',', firstComma + 1);
  if (secondComma == -1) return;

  int resLen = res.substring(firstComma + 1, secondComma).toInt();

  String msg = res.substring(secondComma + 1, secondComma + 1 + resLen);

  Serial.print("Sender ");
  Serial.print(sendAddr);
  Serial.print(": ");
  Serial.println(msg);

  if(msg == "l") {
    last_command = !last_command;
    digitalWrite(LED_pin, HIGH);
    analogWrite(motor_en, 180);
  }
}


// void loop() {
//   while(LoRa.available()) {
//     char c = LoRa.read();
    
//     if(c == 'l') {
//       last_command = !last_command;
//       digitalWrite(LED_pin, last_command);
//       Serial.println(c);
//     }
//     delay(50);
//   }


//   // if(!parsePacket()) return;
//   // if(command[0] == 'l') {
//   //   last_command = !last_command;
//   //   digitalWrite(LED_pin, last_command);
//   // }
//   // else if(command[0] == 'V') {

//   // }
//   // else {
//   //   Serial.println("ERROR: Invalid command.");
//   //   return;
//   // }
  
// }

// bool parsePacket() {
//   for(int i = 0; i < 9; i++) {
//     while(LoRa.available() < 1);
//     readChar = LoRa.read(); //throw away (minimum) starting receive bytes
//   }

//   while(LoRa.available() < 1); //reads one byte at a time
//   readChar = LoRa.read(); //check startPacket
//   if(readChar != StartPacket) {
//     Serial.print("StartPacket Error: ");
//     Serial.print(readChar);
//     Serial.print(" invalid.\n");
//     return false;
//   }

//   while(LoRa.available() < 1);
//   readChar = LoRa.read(); //read command
//   if(readChar == StartPacket || readChar == EndPacket) {
//     Serial.print("Invalid Command: ");
//     Serial.print(readChar);
//     Serial.print(" invalid.\n");
//     return false;
//   }
//   command[0] = (char)readChar;
//   command[1] = '\0';

//   while(LoRa.available() <1);
//   readChar = LoRa.read(); //check endPacket
//   if(readChar != EndPacket) {
//     Serial.print("EndPacket Error: ");
//     Serial.print(readChar);
//     Serial.print(" invalid.\n");
//     return false;
//   }
//   else {
//     return true;
//   }
//   Serial.println("ERROR: Escaped Parser!"); //should never run
//   return false;
// }





// #include <SoftwareSerial.h>
// #include <string.h>

// #define LED_PIN 3
// #define RST_Pin 11

// SoftwareSerial LoRa(13, 12);

// char lineBuf[80];                // Fixed buffer, no String

// void setup() {
//   Serial.begin(115200);
//   LoRa.begin(115200);
  
//   pinMode(RST_Pin, OUTPUT);
//   digitalWrite(RST_Pin, HIGH);
//   pinMode(LED_PIN, OUTPUT);
//   digitalWrite(LED_PIN, LOW);
  
//   delay(500);
  
//   LoRa.println("AT+RESET");      delay(200);
//   LoRa.println("AT+BAND=915000000"); delay(100);
//   LoRa.println("AT+ADDRESS=2");  delay(100);
//   LoRa.println("AT+NETWORKID=6"); delay(100);
//   LoRa.println("AT+PARAMETER=9,7,1,12"); delay(100);
//   LoRa.println("AT+CRFOP=22");   delay(100);
//   LoRa.println("AT+IPR=9600");   delay(200);
  
//   LoRa.end();
//   LoRa.begin(9600);
//   delay(100);
  
//   while (LoRa.available()) LoRa.read();  // Drain boot messages
  
//   Serial.println("Receiver ready");
// }

// void loop() {
//   if (!LoRa.available()) return;
  
//   // Read one line into fixed buffer
//   uint8_t idx = 0;
//   while (LoRa.available() && idx < sizeof(lineBuf) - 1) {
//     char c = LoRa.read();
//     if (c == '\n') break;
//     if (c != '\r') lineBuf[idx++] = c;
//   }
//   lineBuf[idx] = '\0';
  
//   if (strncmp(lineBuf, "+RCV=", 5) != 0) return;
  
//   // Parse: +RCV=<addr>,<len>,<data>,<rssi>,<snr>
//   char *saveptr;
//   char *token = strtok_r(lineBuf + 5, ",", &saveptr);  // addr
//   if (!token) return;
//   int sendAddr = atoi(token);
  
//   token = strtok_r(NULL, ",", &saveptr);               // len
//   if (!token) return;
//   int msgLen = atoi(token);
  
//   token = strtok_r(NULL, ",", &saveptr);               // data
//   if (!token) return;
  
//   Serial.print("Sender ");
//   Serial.print(sendAddr);
//   Serial.print(": ");
//   Serial.println(token);
  
//   if (strcmp(token, "l") == 0) {
//     digitalWrite(LED_PIN, !digitalRead(LED_PIN));
//   }
// }
