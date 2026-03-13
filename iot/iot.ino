#define BLYNK_TEMPLATE_ID   "TMPL3GxJe36tk"
#define BLYNK_TEMPLATE_NAME "SmartLibrary"
#define BLYNK_AUTH_TOKEN    "qzIBAx34mq2P_SFqdelvIbdvR3HJcLRH"

#define BLYNK_PRINT Serial  

#include <ESP8266WiFi.h>
#include <BlynkSimpleEsp8266.h>
#include <SPI.h>
#include <MFRC522.h>


char ssid[] = "hi";     
char pass[] = "12345678"; 


#define SS_PIN   4 
#define RST_PIN  5   
#define IR_PIN   0   


#define VPIN_BOOK_STATUS  V0 
#define VPIN_STUDENT_NAME V1 
#define VPIN_STUDENT_UID  V2   

MFRC522 rfid(SS_PIN, RST_PIN);
MFRC522::MIFARE_Key key;


String        lastStudentName = "";
String        lastStudentUID  = "";
bool          studentPresent  = false;
bool          bookAlerted     = false;  
unsigned long studentTime     = 0;
unsigned long lastIRTime      = 0;
const unsigned long SESSION_TIMEOUT = 300000; 
const unsigned long IR_COOLDOWN     = 5000;   

BlynkTimer timer;


void setup() {
  Serial.begin(9600);
  delay(1000);

  SPI.begin();
  rfid.PCD_Init();
  pinMode(IR_PIN, INPUT);
  for (byte i = 0; i < 6; i++) key.keyByte[i] = 0xFF;


  Blynk.begin(BLYNK_AUTH_TOKEN, ssid, pass);


  timer.setInterval(500L, checkIRSensor);


  timer.setInterval(10000L, checkSessionTimeout);

  Serial.println("==================================");
  Serial.println("  Smart Library — Blynk Connected");
  Serial.println("  Waiting for student scan...");
  Serial.println("==================================");


  Blynk.virtualWrite(VPIN_BOOK_STATUS,  0);
  Blynk.virtualWrite(VPIN_STUDENT_NAME, "No Student");
  Blynk.virtualWrite(VPIN_STUDENT_UID,  "--");
}


void loop() {
  Blynk.run();   
  timer.run();   
  checkRFID();   
}


void checkRFID() {
  if (!rfid.PICC_IsNewCardPresent()) return;
  if (!rfid.PICC_ReadCardSerial())   return;


  String uid = "";
  for (byte i = 0; i < rfid.uid.size; i++) {
    if (rfid.uid.uidByte[i] < 0x10) uid += "0";
    uid += String(rfid.uid.uidByte[i], HEX);
    if (i < rfid.uid.size - 1) uid += ":";
  }
  uid.toUpperCase();


  String studentName = readNameFromTag();


  lastStudentUID  = uid;
  lastStudentName = studentName;
  studentPresent  = true;
  bookAlerted     = false; 
  studentTime     = millis();


  Blynk.virtualWrite(VPIN_STUDENT_NAME, studentName);
  Blynk.virtualWrite(VPIN_STUDENT_UID,  uid);
  Blynk.virtualWrite(VPIN_BOOK_STATUS,  0); 

  Serial.println("==================================");
  Serial.println("STUDENT ENTERED:");
  Serial.println("  Name : " + studentName);
  Serial.println("  UID  : " + uid);
  Serial.println("==================================");


  Blynk.logEvent("student_entry", "Student: " + studentName);

  rfid.PICC_HaltA();
  rfid.PCD_StopCrypto1();
  delay(1000);
}


String readNameFromTag() {
  byte block  = 4;
  byte buffer[18];
  byte size   = sizeof(buffer);

  MFRC522::StatusCode status;
  status = rfid.PCD_Authenticate(
    MFRC522::PICC_CMD_MF_AUTH_KEY_A,
    block, &key, &(rfid.uid)
  );

  if (status != MFRC522::STATUS_OK) return "Unknown";

  status = rfid.MIFARE_Read(block, buffer, &size);
  if (status != MFRC522::STATUS_OK) return "Unknown";

  String name = "";
  for (byte i = 0; i < 16; i++) {
    name += (char)buffer[i];
  }
  name.trim();
  return name;
}


void checkIRSensor() {
  int irValue = digitalRead(IR_PIN);

  if (irValue == LOW) {

    if (millis() - lastIRTime < IR_COOLDOWN) return;
    lastIRTime = millis();


    Blynk.virtualWrite(VPIN_BOOK_STATUS, 255);

    if (studentPresent) {
      String msg = "Book removed by: " + lastStudentName
                   + " (" + lastStudentUID + ")";
      Serial.println("==================================");
      Serial.println("BOOK REMOVED — AUTHORIZED");
      Serial.println("  Student : " + lastStudentName);
      Serial.println("  UID     : " + lastStudentUID);
      Serial.println("==================================");


      Blynk.logEvent("book_removed", msg);

    } else {
      Serial.println("==================================");
      Serial.println("*** ALERT — UNAUTHORIZED! ***");
      Serial.println("  Book removed — no student scan!");
      Serial.println("==================================");


      Blynk.logEvent("unauthorized_removal",
                     "ALERT! Book removed without student check-in!");
    }

  } else {

    Blynk.virtualWrite(VPIN_BOOK_STATUS, 0);
  }
}


void checkSessionTimeout() {
  if (studentPresent) {
    if (millis() - studentTime > SESSION_TIMEOUT) {
      studentPresent  = false;
      lastStudentUID  = "";
      lastStudentName = "";

      Blynk.virtualWrite(VPIN_STUDENT_NAME, "No Student");
      Blynk.virtualWrite(VPIN_STUDENT_UID,  "--");
      Blynk.virtualWrite(VPIN_BOOK_STATUS,  0);

      Serial.println("----------------------------------");
      Serial.println("Session expired — student cleared");
      Serial.println("----------------------------------");
    }
  }
}
