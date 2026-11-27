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


#define VPIN_BOOK_STATUS   V0 
#define VPIN_STUDENT_NAME  V1 
#define VPIN_STUDENT_UID   V2   
#define VPIN_LAST_BOOK     V3   
#define VPIN_BORROW_TIMER  V4   

// ── Named Book Slots ─────────────────────────────────────────
// Set active = true when you connect an IR sensor to that pin.
struct BookSlot {
  const char*   slotId;
  const char*   bookName;
  byte          pin;
  bool          active;
  bool          isRemoved;
  String        borrowedByUID;
  String        borrowedByName;
  unsigned long borrowStartTime;
  unsigned long lastTriggerTime;
};

BookSlot slots[] = {
  { "SLOT-1", "Clean Code (Tech)",     0,  true,  false, "", "", 0, 0 }, // D3 (GPIO0)  — Primary IR Sensor
  { "SLOT-2", "HR 2030 Handbook",      16, false, false, "", "", 0, 0 }, // D0 (GPIO16) — Enable when 2nd IR wired
  { "SLOT-3", "AI & Workplace Ethics", 2,  false, false, "", "", 0, 0 }  // D4 (GPIO2)  — Enable when 3rd IR wired
};
const int NUM_SLOTS = sizeof(slots) / sizeof(slots[0]);

MFRC522 rfid(SS_PIN, RST_PIN);
MFRC522::MIFARE_Key key;


String        lastStudentName = "";
String        lastStudentUID  = "";
bool          studentPresent  = false;  // true = shelf unlocked for 1 borrow
unsigned long studentTime     = 0;
const unsigned long UNLOCK_TIMEOUT  = 60000;  // 60s window after RFID scan to pick 1 book
const unsigned long IR_COOLDOWN     = 3000;   // 3s debounce per slot

BlynkTimer timer;


int findSlotBorrowedBy(const String& uid) {
  for (int i = 0; i < NUM_SLOTS; i++) {
    if (slots[i].active && slots[i].borrowedByUID == uid) {
      return i;
    }
  }
  return -1;
}


String formatDuration(unsigned long ms) {
  unsigned long totalSec = ms / 1000;
  unsigned long mins     = totalSec / 60;
  unsigned long secs     = totalSec % 60;
  String out = "";
  if (mins < 10) out += "0";
  out += String(mins) + "m ";
  if (secs < 10) out += "0";
  out += String(secs) + "s";
  return out;
}


void setup() {
  Serial.begin(9600);
  delay(1000);

  SPI.begin();
  rfid.PCD_Init();
  for (int i = 0; i < NUM_SLOTS; i++) {
    if (slots[i].active) {
      pinMode(slots[i].pin, INPUT);
    }
  }
  for (byte i = 0; i < 6; i++) key.keyByte[i] = 0xFF;


  Blynk.begin(BLYNK_AUTH_TOKEN, ssid, pass);


  timer.setInterval(500L,   checkIRSensors);
  timer.setInterval(5000L,  checkSessionAndTimers);

  Serial.println("==================================");
  Serial.println("  Smart Library — Blynk Connected");
  Serial.println("  Policy: 1 Student = 1 Book");
  Serial.println("  Named Slots Active:");
  for (int i = 0; i < NUM_SLOTS; i++) {
    if (slots[i].active) {
      Serial.println("    " + String(slots[i].slotId) + " -> " + String(slots[i].bookName));
    }
  }
  Serial.println("  Shelf Status: LOCKED — Scan RFID to borrow");
  Serial.println("==================================");


  Blynk.virtualWrite(VPIN_BOOK_STATUS,  0);
  Blynk.virtualWrite(VPIN_STUDENT_NAME, "LOCKED");
  Blynk.virtualWrite(VPIN_STUDENT_UID,  "--");
  Blynk.virtualWrite(VPIN_LAST_BOOK,    "None");
  Blynk.virtualWrite(VPIN_BORROW_TIMER, "Idle");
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
  int existingIdx    = findSlotBorrowedBy(uid);

  if (existingIdx != -1) {
    // 1-Student-1-Book Policy: student must return current book first
    studentPresent  = false;
    lastStudentUID  = "";
    lastStudentName = "";

    String heldLabel = String(slots[existingIdx].slotId) + ": " + String(slots[existingIdx].bookName);
    Serial.println("==================================");
    Serial.println("POLICY DENIED — 1 BOOK LIMIT!");
    Serial.println("  Student : " + studentName + " (" + uid + ")");
    Serial.println("  Holding : " + heldLabel);
    Serial.println("  Action  : Return 1st book first!");
    Serial.println("==================================");

    Blynk.virtualWrite(VPIN_STUDENT_NAME, "DENIED: " + studentName);
    Blynk.virtualWrite(VPIN_STUDENT_UID,  uid);
    Blynk.virtualWrite(VPIN_LAST_BOOK,    "Return " + String(slots[existingIdx].slotId) + " first");
    Blynk.logEvent("student_entry", "DENIED (1-Book Limit): " + studentName + " holds " + heldLabel);
  } else {
    lastStudentUID  = uid;
    lastStudentName = studentName;
    studentPresent  = true;
    studentTime     = millis();

    Blynk.virtualWrite(VPIN_STUDENT_NAME, studentName + " (Unlocked)");
    Blynk.virtualWrite(VPIN_STUDENT_UID,  uid);

    Serial.println("==================================");
    Serial.println("SHELF UNLOCKED — STUDENT VERIFIED");
    Serial.println("  Name   : " + studentName);
    Serial.println("  UID    : " + uid);
    Serial.println("  Policy : Pick 1 book (Auto-locks after pickup)");
    Serial.println("==================================");

    Blynk.logEvent("student_entry", "Unlocked for: " + studentName);
  }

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


void checkIRSensors() {
  static bool lastAnyRemoved = false;
  bool anyRemoved = false;

  for (int i = 0; i < NUM_SLOTS; i++) {
    if (!slots[i].active) continue;

    int irValue = digitalRead(slots[i].pin);

    if (irValue == LOW) {
      anyRemoved = true;

      if (!slots[i].isRemoved && (millis() - slots[i].lastTriggerTime >= IR_COOLDOWN)) {
        slots[i].isRemoved       = true;
        slots[i].lastTriggerTime = millis();

        String slotLabel = String(slots[i].slotId) + ": " + String(slots[i].bookName);
        Blynk.virtualWrite(VPIN_LAST_BOOK, slotLabel);

        if (studentPresent) {
          // Assign book to verified student + start timer + instant auto-lock
          slots[i].borrowedByUID   = lastStudentUID;
          slots[i].borrowedByName  = lastStudentName;
          slots[i].borrowStartTime = millis();

          String borrowerName = lastStudentName;
          String borrowerUID  = lastStudentUID;
          String msg = slotLabel + " borrowed by " + borrowerName + " (" + borrowerUID + ")";

          Serial.println("==================================");
          Serial.println("BOOK BORROWED — AUTHORIZED");
          Serial.println("  Slot    : " + String(slots[i].slotId));
          Serial.println("  Book    : " + String(slots[i].bookName));
          Serial.println("  Student : " + borrowerName + " (" + borrowerUID + ")");
          Serial.println("  Timer   : Borrow timer STARTED");
          Serial.println("  Shelf   : AUTO-LOCKED");
          Serial.println("==================================");

          Blynk.logEvent("book_removed", msg);

          // Auto-lock shelf immediately after 1 book is taken
          studentPresent  = false;
          lastStudentUID  = "";
          lastStudentName = "";

          Blynk.virtualWrite(VPIN_STUDENT_NAME, "LOCKED (Issued: " + borrowerName + ")");
          Blynk.virtualWrite(VPIN_STUDENT_UID,  borrowerUID);
          Blynk.virtualWrite(VPIN_BORROW_TIMER, "00m 00s (" + borrowerName + ")");
        } else {
          String alertMsg = "ALERT! Unauthorized removal — " + slotLabel;
          Serial.println("==================================");
          Serial.println("*** ALERT — UNAUTHORIZED! ***");
          Serial.println("  Slot : " + String(slots[i].slotId));
          Serial.println("  Book : " + String(slots[i].bookName));
          Serial.println("  Info : Shelf locked — no RFID scan!");
          Serial.println("==================================");

          Blynk.logEvent("unauthorized_removal", alertMsg);
          Blynk.virtualWrite(VPIN_STUDENT_NAME, "ALERT: UNAUTHORIZED");
        }
      }
    } else {
      if (slots[i].isRemoved) {
        slots[i].isRemoved       = false;
        slots[i].lastTriggerTime = millis();

        if (slots[i].borrowedByUID != "") {
          String dur     = formatDuration(millis() - slots[i].borrowStartTime);
          String retName = slots[i].borrowedByName;
          String retUID  = slots[i].borrowedByUID;

          Serial.println("==================================");
          Serial.println("BOOK RETURNED — TIMER RESET");
          Serial.println("  Slot     : " + String(slots[i].slotId));
          Serial.println("  Book     : " + String(slots[i].bookName));
          Serial.println("  By       : " + retName + " (" + retUID + ")");
          Serial.println("  Duration : " + dur);
          Serial.println("  Shelf    : AUTO-LOCKED");
          Serial.println("==================================");

          Blynk.logEvent("book_removed",
                         "RETURNED: " + String(slots[i].slotId) + " (" + String(slots[i].bookName) + ") by " + retName + " [" + dur + "]");

          slots[i].borrowedByUID   = "";
          slots[i].borrowedByName  = "";
          slots[i].borrowStartTime = 0;

          Blynk.virtualWrite(VPIN_LAST_BOOK,    "Returned: " + String(slots[i].slotId));
          Blynk.virtualWrite(VPIN_BORROW_TIMER, "Idle (Returned)");
          if (!studentPresent) {
            Blynk.virtualWrite(VPIN_STUDENT_NAME, "LOCKED");
            Blynk.virtualWrite(VPIN_STUDENT_UID,  "--");
          }
        } else {
          Serial.println("Book placed back -> " + String(slots[i].slotId) + " (" + String(slots[i].bookName) + ") — Shelf LOCKED");
          if (!studentPresent) {
            Blynk.virtualWrite(VPIN_STUDENT_NAME, "LOCKED");
          }
        }
      }
    }
  }

  if (anyRemoved != lastAnyRemoved) {
    lastAnyRemoved = anyRemoved;
    Blynk.virtualWrite(VPIN_BOOK_STATUS, anyRemoved ? 255 : 0);
  }
}


void checkSessionAndTimers() {
  if (studentPresent && (millis() - studentTime > UNLOCK_TIMEOUT)) {
    studentPresent  = false;
    lastStudentUID  = "";
    lastStudentName = "";

    Blynk.virtualWrite(VPIN_STUDENT_NAME, "LOCKED");
    Blynk.virtualWrite(VPIN_STUDENT_UID,  "--");

    Serial.println("----------------------------------");
    Serial.println("Unlock window expired — Shelf Auto-Locked");
    Serial.println("----------------------------------");
  }

  String activeTimers = "";
  for (int i = 0; i < NUM_SLOTS; i++) {
    if (slots[i].active && slots[i].borrowedByUID != "") {
      String entry = String(slots[i].slotId) + " " + formatDuration(millis() - slots[i].borrowStartTime) + " (" + slots[i].borrowedByName + ")";
      Serial.println("ACTIVE BORROW -> " + entry);
      if (activeTimers.length() > 0) activeTimers += " | ";
      activeTimers += entry;
    }
  }
  if (activeTimers.length() > 0) {
    Blynk.virtualWrite(VPIN_BORROW_TIMER, activeTimers);
  }
}
