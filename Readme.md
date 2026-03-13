# 🏛️ Smart Library Book Removal Alert


> An IoT-based system to detect and alert unauthorized book removal from library racks using ESP8266, IR Sensor, RFID, and Blynk App.

---

## 📌 Problem Statement

Books are often removed from library racks without proper entry or authorization, causing loss of records and difficulty in tracking which books are missing and who took them. Traditional libraries have no real-time mechanism to detect this. The librarian is unaware until a manual check is done, which may happen too late.

---

## 🎯 Objective

- Detect when a book is removed from the library shelf using an IR Sensor.
- Identify the student who entered the library using an RFID card scan.
- Send an instant notification to the librarian through the Blynk mobile app.
- Log the student ID and book removal event on the cloud dashboard.
- Alert the librarian if a book is removed without a prior student check-in (unauthorized removal).

---

## 🔧 Components Required

| Component | Quantity | Purpose |
|---|---|---|
| ESP8266 NodeMCU | 1 | Main microcontroller with WiFi |
| IR Sensor (FC-51) | 1 | Detects book removal from shelf |
| RFID Reader RC522 | 1 | Reads student ID cards at entrance |
| RFID Card / Tag | 1–5 | Student identity cards |
| Breadboard | 1 | Circuit connections |
| Jumper Wires | 10–15 | Connecting components |
| Blynk App | — | Mobile dashboard and alerts |
| USB Cable | 1 | Power and programming ESP8266 |
| Laptop / PC | 1 | Arduino IDE for uploading code |

---

## ⚙️ Working Principle

The system works in **three stages**:

### Stage 1 — Student Entry (RFID)
1. A student approaching the library scans their RFID card at the entrance reader.
2. The ESP8266 reads the unique UID from the card.
3. The UID is logged and sent to the Blynk dashboard (Virtual Pin V1).
4. The student is now considered "present" in the system for a 5-minute session.

### Stage 2 — Book Removal Detection (IR Sensor)
1. An IR Sensor is placed inside the book rack facing the books.
2. When a book is physically removed, the IR beam is no longer blocked, causing the sensor output to go LOW.
3. The ESP8266 reads this change and checks if a student was recently scanned.

### Stage 3 — Alert / Logging (Blynk)
- **If student was scanned** → The system logs the event as authorized and sends the message: *"Book removed by Student: [UID]"*
- **If NO student was scanned** → The system triggers an unauthorized alert: *"ALERT! Book removed without student check-in!"*
- In both cases, the Blynk LED widget (V0) lights up and the event is logged on the cloud.

---

## 🔌 Circuit Connections

### IR Sensor → ESP8266

| IR Sensor Pin | ESP8266 Pin | Wire Color |
|---|---|---|
| VCC | 3V3 | Red |
| GND | GND | Black |
| OUT | D3 (GPIO0) | Yellow |

### RFID RC522 → ESP8266

| RFID Pin | ESP8266 Pin | Wire Color |
|---|---|---|
| VCC (3.3V only!) | 3V3 | Red |
| GND | GND | Black |
| SCK | D5 | Green |
| MISO | D6 | Blue |
| MOSI | D7 | Orange |
| SDA (SS) | D8 | Purple |
| RST | D0 | White |

> ⚠️ **Important:** RFID RC522 works on **3.3V only**. Do NOT connect to 5V — it will damage the module.

---

## 💻 Program Code

```cpp
// ============================================================
//  Smart Library Book Removal Alert
//  ITM Skills University — IoT Project #10
//  Components: ESP8266 + IR Sensor + RFID RC522 + Blynk
// ============================================================

#define BLYNK_TEMPLATE_ID   "TMPLxxxxxxxxx"
#define BLYNK_TEMPLATE_NAME "SmartLibrary"
#define BLYNK_AUTH_TOKEN    "YourBlynkAuthTokenHere"

#include <ESP8266WiFi.h>
#include <BlynkSimpleEsp8266.h>
#include <SPI.h>
#include <MFRC522.h>

// WiFi Credentials
char ssid[] = "YourWiFiName";
char pass[] = "YourWiFiPassword";

// Pin Definitions
#define IR_PIN   0   // D3 (GPIO0) — IR Sensor OUT
#define SS_PIN   15  // D8         — RFID SDA/SS
#define RST_PIN  16  // D0         — RFID RST

// Blynk Virtual Pins
// V0 = IR Sensor status  (LED Widget)
// V1 = RFID student UID  (Value Display Widget)

MFRC522 rfid(SS_PIN, RST_PIN);

String        lastStudentUID = "";
bool          studentPresent = false;
unsigned long studentTime    = 0;
const unsigned long SESSION_TIMEOUT = 300000; // 5 minutes

void setup() {
  Serial.begin(115200);
  SPI.begin();
  rfid.PCD_Init();
  pinMode(IR_PIN, INPUT);
  Blynk.begin(BLYNK_AUTH_TOKEN, ssid, pass);
  Serial.println("Smart Library System Ready!");
}

void loop() {
  Blynk.run();
  checkRFID();
  checkIRSensor();
  checkSessionTimeout();
}

// ── RFID Check ──────────────────────────────────────────────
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

  lastStudentUID = uid;
  studentPresent = true;
  studentTime    = millis();

  Serial.println("Student entered: " + uid);
  Blynk.virtualWrite(V1, uid);

  rfid.PICC_HaltA();
  rfid.PCD_StopCrypto1();
}

// ── IR Sensor Check ─────────────────────────────────────────
void checkIRSensor() {
  int irValue = digitalRead(IR_PIN);

  if (irValue == LOW) {
    Blynk.virtualWrite(V0, 255); // LED ON

    if (studentPresent) {
      String msg = "Book removed by Student: " + lastStudentUID;
      Serial.println(msg);
      Blynk.logEvent("book_removed", msg);
    } else {
      String alert = "ALERT! Book removed without student check-in!";
      Serial.println(alert);
      Blynk.logEvent("unauthorized_removal", alert);
    }
    delay(3000); // debounce

  } else {
    Blynk.virtualWrite(V0, 0); // LED OFF
  }
}

// ── Session Timeout ─────────────────────────────────────────
void checkSessionTimeout() {
  if (studentPresent) {
    if (millis() - studentTime > SESSION_TIMEOUT) {
      studentPresent = false;
      lastStudentUID  = "";
      Serial.println("Session expired.");
      Blynk.virtualWrite(V1, "--");
    }
  }
}
```

---

## ☁️ Cloud Platform Setup (Blynk)

### Step 1 — Create Account
Go to [https://blynk.cloud](https://blynk.cloud) and sign up for a free account.

### Step 2 — Create New Template
- Click **+ New Template**
- Name: `SmartLibrary`
- Hardware: `ESP8266`
- Connection: `WiFi`

### Step 3 — Get Auth Token
- Go to **Devices → Add New Device**
- Copy the **Auth Token** and paste it in the code.

### Step 4 — Add Widgets to Dashboard

| Widget | Virtual Pin | Setting |
|---|---|---|
| LED | V0 | Shows IR sensor status (book removed = ON) |
| Value Display | V1 | Shows last scanned student UID |
| Event Log | — | Logs `book_removed` and `unauthorized_removal` events |

### Step 5 — Enable Notifications
- Go to **Automations** → create automation triggered by event `unauthorized_removal`
- Set action to **Send Notification to App**

### Step 6 — Install Libraries in Arduino IDE
```
Tools → Manage Libraries → Search and Install:
  1. Blynk      (by Volodymyr Shymanskyy)
  2. MFRC522    (by GithubCommunity)
```

---

## 📊 Output

| Scenario | IR Sensor | RFID Scanned | Blynk Output |
|---|---|---|---|
| Student scans card only | No change | ✅ Yes | UID logged on V1 |
| Authorized book removal | Book removed | ✅ Yes | Log: "Book removed by [UID]" |
| Unauthorized removal | Book removed | ❌ No | 🚨 Alert: "Unauthorized removal!" |
| No activity | No change | ❌ No | LED OFF, no event |

**Serial Monitor Output Example:**
```
Smart Library System Ready!
Waiting for RFID card...
Student entered: A3:4F:2B:91
Book removed by Student: A3:4F:2B:91
Session expired. Cleared student record.
ALERT! Book removed without student check-in!
```

---

## 🌐 Applications

- **College and University Libraries** — Track book movement in real time.
- **School Libraries** — Prevent unauthorized book borrowing by students.
- **Public Libraries** — Monitor book racks 24/7 without manual supervision.
- **Research Labs** — Track equipment or document removal from restricted racks.
- **Corporate Knowledge Centers** — Control access to confidential printed materials.

---

## ✅ Advantages

- **Real-time alerts** — Librarian is notified instantly via mobile.
- **Student accountability** — RFID tracks exactly who was in the library when a book was removed.
- **Low cost** — All components are cheap and widely available.
- **Easy to build** — Simple wiring on breadboard, no PCB required.
- **Cloud logging** — All events stored on Blynk cloud for future reference.
- **Scalable** — Multiple IR sensors can be added for multiple racks.
- **No manual work** — Fully automated detection and notification.

---

## ⚠️ Limitations

- **Single book detection** — One IR sensor can only detect if any book was removed from a slot, not which specific book.
- **No book identification** — The system knows WHO removed a book but not WHICH book was removed (unless RFID tags are added to books).
- **WiFi dependency** — System does not work if WiFi goes down.
- **RFID range** — Student must be close (within 5–10 cm) to scan the card.
- **Session-based** — If multiple students enter, only the last scanned UID is tracked.
- **False triggers** — IR sensor may trigger if someone waves their hand near the shelf.

---

## 🚀 Future Scope

- **RFID tags on individual books** — Identify exactly which book was removed, not just that a removal happened.
- **Face recognition at entrance** — Replace RFID cards with camera-based student identification.
- **Multiple shelf monitoring** — Add one IR sensor per shelf slot for precise location tracking.
- **Database integration** — Connect to the college library database to auto-update issue/return records.
- **SMS/Email alerts** — Expand beyond Blynk to send SMS or email notifications to library staff.
- **Mobile app for students** — Students can see which books are available without physically visiting.
- **AI-based pattern detection** — Detect suspicious patterns like repeated removals from the same person.
- **Battery backup** — Add UPS/battery so system works during power cuts.

---

## 🏁 Conclusion

The **Smart Library Book Removal Alert** system successfully addresses the problem of untracked book removal from library racks. By combining an **IR Sensor** for physical detection with **RFID** for student identification and **Blynk** for real-time cloud notifications, the system provides a complete, low-cost IoT solution for library management.

The project demonstrates how basic IoT components can be combined to solve a real-world institutional problem. The system not only alerts the librarian instantly but also logs student activity, making it easy to track and manage library resources effectively.

This project can be further enhanced with book-level RFID tagging and database integration to build a fully automated smart library management system.

---

## 👨‍💻 Project Details

| Field | Details |
|---|---|
| University | ITM Skills University |
| Project No. | 10 |
| Platform | Arduino IDE + Blynk Cloud |
| Microcontroller | ESP8266 NodeMCU |
| Communication | WiFi (802.11 b/g/n) |
| Cloud | Blynk IoT |

---

