/*
  =========================================================
       4-DOF ROBOTIC SORTING ARM - ESP32
       WEB CONTROL + AUTOMATIC SORTING + VOICE
  =========================================================

  SEQUENCE:
      IR -> SOIL -> COLOR -> SORT

  Sensors:
      IR Sensor
      Soil Moisture Digital Output
      TCS3200 Color Sensor

  Actuators:
      4 x SG90 Servo
        Base
        Shoulder
        Elbow
        Gripper

  Display:
      16x2 I2C LCD

  WiFi:
      SSID     : SortingArm
      Password : set a unique password locally before flashing
      IP       : 192.168.4.1

  IMPORTANT:
      OBJECT DETECTED = LOW

  NO POTENTIOMETERS
  NO PHYSICAL BUTTON
  PHONE WEB SERVER ONLY

  Existing EEPROM positions are preserved.
*/

// =========================================================
// LIBRARIES
// =========================================================

#include <WiFi.h>
#include <WebServer.h>
#include <ESP32Servo.h>
#include <Wire.h>
#include <EEPROM.h>
#include <LiquidCrystal_I2C.h>

// =========================================================
// WIFI
// =========================================================

const char* AP_SSID = "SortingArm";
const char* AP_PASS = "CHANGE_ME_123"; // Replace locally with a unique password (8+ characters).

IPAddress local_IP(192, 168, 4, 1);
IPAddress gateway(192, 168, 4, 1);
IPAddress subnet(255, 255, 255, 0);

WebServer server(80);

// =========================================================
// LCD
// =========================================================

LiquidCrystal_I2C lcd(0x27, 16, 2);

// =========================================================
// PIN DEFINITIONS
// =========================================================

// IR
#define IR_PIN        4

// Soil
#define SOIL_PIN      5

// TCS3200
#define S0            16
#define S1            17
#define S2            18
#define S3            19
#define COLOR_OUT     23

// Servos
#define BASE_PIN      13
#define SHOULDER_PIN  14
#define ELBOW_PIN     27
#define GRIPPER_PIN   26

// =========================================================
// SERVO OBJECTS
// =========================================================

Servo baseServo;
Servo shoulderServo;
Servo elbowServo;
Servo gripperServo;

// =========================================================
// SENSOR SETTINGS
// =========================================================

const int LIGHT_THRESHOLD = 55;

// Soil sensor:
// Change to LOW if your soil sensor gives LOW for wet
const int WET_STATE = LOW;

// IMPORTANT:
// Your corrected IR sensor behavior:
// No object  = HIGH
// Object      = LOW
const int OBJECT_DETECTED = LOW;

// =========================================================
// MOVEMENT SETTINGS
// =========================================================

const int MOVE_DELAY = 15;
const int STEP_DELAY = 400;

// =========================================================
// EEPROM MEMORY
// =========================================================

struct Position {
  int base;
  int shoulder;
  int elbow;
  int gripper;
};

struct ArmMemory {
  Position home;
  Position pickHover;
  Position pickDown;
  Position wet;
  Position light;
  Position dark;

  int gripperOpen;
  int gripperClosed;
};

ArmMemory mem;

const int EEPROM_SIZE = 512;
const int EEPROM_FLAG_ADDR = 0;
const int EEPROM_DATA_ADDR = 1;
const byte EEPROM_VALID_FLAG = 0xAA;

// =========================================================
// LIVE SERVO VALUES
// =========================================================

int liveBase = 110;
int liveShoulder = 65;
int liveElbow = 145;
int liveGripper = 60;

// =========================================================
// SORTING STATE
// =========================================================

bool sortingActive = false;

// Prevent the same object from being processed repeatedly
bool objectLock = false;

// =========================================================
// VOICE ANNOUNCEMENT
// =========================================================

unsigned long announcementID = 0;
String lastAnnouncement = "";

// =========================================================
// DEFAULT POSITIONS
// =========================================================

void loadDefaults() {

  mem.home      = {110, 65, 145, 60};

  mem.pickHover = {110, 65, 145, 60};

  mem.pickDown  = {110, 5, 95, 60};

  mem.wet       = {50, 35, 115, 60};

  mem.light     = {110, 35, 115, 60};

  mem.dark      = {170, 35, 115, 60};

  mem.gripperOpen   = 60;
  mem.gripperClosed = 130;
}

// =========================================================
// SAVE EEPROM
// =========================================================

void saveMemory() {

  EEPROM.put(EEPROM_DATA_ADDR, mem);

  EEPROM.write(
    EEPROM_FLAG_ADDR,
    EEPROM_VALID_FLAG
  );

  EEPROM.commit();

  Serial.println("EEPROM SAVED");
}

// =========================================================
// LOAD EEPROM
// =========================================================

void loadMemory() {

  if (EEPROM.read(EEPROM_FLAG_ADDR) == EEPROM_VALID_FLAG) {

    EEPROM.get(
      EEPROM_DATA_ADDR,
      mem
    );

    Serial.println("Existing trained positions loaded.");

  } else {

    Serial.println("No trained positions found.");
    Serial.println("Loading default positions.");

    loadDefaults();
    saveMemory();
  }
}

// =========================================================
// HTML PAGE
// =========================================================

const char htmlPage[] PROGMEM = R"rawliteral(

<!DOCTYPE html>

<html>

<head>

<meta name="viewport"
      content="width=device-width, initial-scale=1">

<title>Robotic Sorting Arm</title>

<style>

body {
  font-family: Arial;
  text-align: center;
  background: #1e1e2f;
  color: white;
  margin: 0;
  padding: 20px;
}

h2 {
  color: #4fc3f7;
}

h3 {
  color: #eeeeee;
}

.slider-box {
  margin: 18px auto;
  max-width: 400px;
}

label {
  display: block;
  font-size: 16px;
  margin-bottom: 5px;
}

input[type=range] {
  width: 100%;
}

.val {
  color: #4fc3f7;
  font-weight: bold;
}

.btn {
  padding: 12px 18px;
  margin: 6px;
  border: none;
  border-radius: 8px;
  font-size: 14px;
  cursor: pointer;
}

.save {
  background: #2e7d32;
  color: white;
}

.start {
  background: #1565c0;
  color: white;
  font-size: 18px;
  padding: 16px 30px;
}

.stop {
  background: #c62828;
  color: white;
  font-size: 18px;
  padding: 16px 30px;
}

.voice {
  background: #8e24aa;
  color: white;
  font-size: 17px;
  padding: 14px 25px;
}

.status {
  margin-top: 15px;
  font-size: 15px;
  color: #ffca28;
  min-height: 25px;
}

.result {
  margin: 20px auto;
  max-width: 400px;
  padding: 15px;
  border-radius: 10px;
  background: #292942;
}

.grid {
  display: grid;
  grid-template-columns: 1fr 1fr;
  gap: 8px;
  max-width: 420px;
  margin: 15px auto;
}

</style>

</head>

<body>

<h2>🤖 Robotic Sorting Arm</h2>

<div class="result">

<h3>System Status</h3>

<div id="statusMsg">
Mode: TEACH
</div>

<div id="resultMsg">
Waiting...
</div>

</div>

<h3>Servo Control</h3>

<div class="slider-box">

<label>
Base:
<span class="val" id="baseVal">110</span>
</label>

<input
 type="range"
 min="0"
 max="180"
 value="110"
 id="base"
 oninput="moveServo('base', this.value)"
>

</div>


<div class="slider-box">

<label>
Shoulder:
<span class="val" id="shoulderVal">65</span>
</label>

<input
 type="range"
 min="0"
 max="180"
 value="65"
 id="shoulder"
 oninput="moveServo('shoulder', this.value)"
>

</div>


<div class="slider-box">

<label>
Elbow:
<span class="val" id="elbowVal">145</span>
</label>

<input
 type="range"
 min="0"
 max="180"
 value="145"
 id="elbow"
 oninput="moveServo('elbow', this.value)"
>

</div>


<div class="slider-box">

<label>
Gripper:
<span class="val" id="gripperVal">60</span>
</label>

<input
 type="range"
 min="0"
 max="180"
 value="60"
 id="gripper"
 oninput="moveServo('gripper', this.value)"
>

</div>


<h3>Save Position</h3>

<div class="grid">

<button class="btn save"
onclick="savePos('h')">
Home
</button>

<button class="btn save"
onclick="savePos('u')">
Pick-Hover
</button>

<button class="btn save"
onclick="savePos('g')">
Pick-Down
</button>

<button class="btn save"
onclick="savePos('w')">
Wet Spot
</button>

<button class="btn save"
onclick="savePos('l')">
Light Spot
</button>

<button class="btn save"
onclick="savePos('d')">
Dark Spot
</button>

<button class="btn save"
onclick="savePos('o')">
Gripper Open
</button>

<button class="btn save"
onclick="savePos('c')">
Gripper Closed
</button>

</div>


<h3>Voice</h3>

<button
 class="btn voice"
 onclick="testVoice()">
🔊 TEST VOICE
</button>


<h3>Automatic Mode</h3>

<button
 class="btn start"
 onclick="setMode('start')">
▶ START SORTING
</button>

<br>

<button
 class="btn stop"
 onclick="setMode('stop')">
⏹ STOP / TEACH
</button>


<script>

// ======================================================
// VOICE
// ======================================================

function speak(text) {

  if (!('speechSynthesis' in window)) {

    alert("Voice is not supported by this browser.");

    return;
  }

  window.speechSynthesis.cancel();

  let msg =
    new SpeechSynthesisUtterance(text);

  msg.lang = "en-US";
  msg.rate = 0.9;
  msg.pitch = 1.0;
  msg.volume = 1.0;

  window.speechSynthesis.speak(msg);
}


function testVoice() {

  speak(
    "Voice system is working."
  );
}


// ======================================================
// SERVO
// ======================================================

function moveServo(joint, value) {

  document.getElementById(
    joint + 'Val'
  ).innerText = value;

  fetch(
    '/slider?joint=' +
    joint +
    '&value=' +
    value
  ).catch(() => {});
}


// ======================================================
// SAVE
// ======================================================

function savePos(code) {

  fetch('/save?pos=' + code)

  .then(
    response => response.text()
  )

  .then(
    text => {

      document.getElementById(
        'statusMsg'
      ).innerText = text;

    }
  )

  .catch(
    error => {

      document.getElementById(
        'statusMsg'
      ).innerText =
        "Connection error";

    }
  );
}


// ======================================================
// MODE
// ======================================================

function setMode(action) {

  fetch(
    '/mode?state=' +
    action
  )

  .then(
    response => response.text()
  )

  .then(
    text => {

      document.getElementById(
        'statusMsg'
      ).innerText = text;

      if (action == "start") {

        speak(
          "Automatic sorting started."
        );
      }

    }
  )

  .catch(
    error => {

      document.getElementById(
        'statusMsg'
      ).innerText =
        "Connection error";

    }
  );
}


// ======================================================
// STATUS
// ======================================================

let lastID = -1;

function updateStatus() {

  fetch('/status')

  .then(
    response => response.json()
  )

  .then(
    data => {

      document.getElementById(
        'statusMsg'
      ).innerText =
        data.mode;

      document.getElementById(
        'resultMsg'
      ).innerText =
        data.result;

      if (
        data.id != lastID &&
        data.id > 0
      ) {

        lastID = data.id;

        if (data.result == "WET") {

          speak(
            "The object is wet."
          );

        }

        else if (
          data.result ==
          "DRY+LIGHT"
        ) {

          speak(
            "The object is slightly dry and light."
          );

        }

        else if (
          data.result ==
          "DRY+DARK"
        ) {

          speak(
            "The object is dry and dark."
          );

        }

      }

    }
  )

  .catch(() => {});
}


// Check ESP32 every 1 second

setInterval(
  updateStatus,
  1000
);

updateStatus();

</script>

</body>

</html>

)rawliteral";

// =========================================================
// FORWARD DECLARATIONS
// =========================================================

void handleRoot();
void handleSlider();
void handleSave();
void handleMode();
void handleStatus();

void runSortMode();

void moveArm(
  int targetBase,
  int targetShoulder,
  int targetElbow
);

void pickObject();
void releaseObject();

int readColorRaw();

void showWaitingScreen();

void announceResult(
  String result
);

// =========================================================
// SETUP
// =========================================================

void setup() {

  Serial.begin(115200);

  delay(100);

  Serial.println();
  Serial.println();
  Serial.println("================================");
  Serial.println("   SMART SORTING ARM");
  Serial.println("================================");


  // ======================================================
  // WIFI AP FIRST
  // ======================================================

  WiFi.mode(WIFI_AP);

  WiFi.setSleep(false);

  bool configOK =
    WiFi.softAPConfig(
      local_IP,
      gateway,
      subnet
    );

  Serial.print(
    "AP Config: "
  );

  Serial.println(
    configOK ? "OK" : "FAILED"
  );


  bool apStarted =
    WiFi.softAP(
      AP_SSID,
      AP_PASS,
      1,
      false,
      4
    );


  Serial.print(
    "AP Start: "
  );

  Serial.println(
    apStarted ? "OK" : "FAILED"
  );


  Serial.print(
    "SSID: "
  );

  Serial.println(
    AP_SSID
  );


  // Password is intentionally not printed to Serial Monitor.

Serial.print(
    "IP Address: "
  );

  Serial.println(
    WiFi.softAPIP()
  );


  // ======================================================
  // WEB SERVER
  // ======================================================

  server.on(
    "/",
    HTTP_GET,
    handleRoot
  );

  server.on(
    "/slider",
    HTTP_GET,
    handleSlider
  );

  server.on(
    "/save",
    HTTP_GET,
    handleSave
  );

  server.on(
    "/mode",
    HTTP_GET,
    handleMode
  );

  server.on(
    "/status",
    HTTP_GET,
    handleStatus
  );


  server.onNotFound(
    []() {

      server.send(
        404,
        "text/plain",
        "404 - Not Found"
      );

    }
  );


  server.begin();


  Serial.println(
    "Web server started!"
  );

  Serial.println(
    "Open: http://192.168.4.1"
  );


  // ======================================================
  // EEPROM
  // ======================================================

  EEPROM.begin(
    EEPROM_SIZE
  );


  // ======================================================
  // SENSOR PINS
  // ======================================================

  pinMode(
    IR_PIN,
    INPUT
  );

  pinMode(
    SOIL_PIN,
    INPUT
  );


  // ======================================================
  // TCS3200
  // ======================================================

  pinMode(
    S0,
    OUTPUT
  );

  pinMode(
    S1,
    OUTPUT
  );

  pinMode(
    S2,
    OUTPUT
  );

  pinMode(
    S3,
    OUTPUT
  );

  pinMode(
    COLOR_OUT,
    INPUT
  );


  // 20% frequency scaling

  digitalWrite(
    S0,
    HIGH
  );

  digitalWrite(
    S1,
    LOW
  );

