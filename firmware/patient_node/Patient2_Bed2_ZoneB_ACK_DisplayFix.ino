#include <WiFi.h>
#include <HTTPClient.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <time.h>
#include <math.h>
#include <string.h>

#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64

Adafruit_SSD1306 display(
  SCREEN_WIDTH,
  SCREEN_HEIGHT,
  &Wire,
  -1
);


// ============================================================
// PATIENT CONFIGURATION
// ============================================================
// CHANGE ONLY THESE TWO VALUES FOR EACH PATIENT NODE.
//
// PATIENT 1:
//     PATIENT_BED  = 1
//     PATIENT_ZONE = "A"
//
// PATIENT 2:
//     PATIENT_BED  = 2
//     PATIENT_ZONE = "B"
// ============================================================

int PATIENT_BED = 2;

const char* PATIENT_ZONE = "B";


// ============================================================
// WIFI
// ============================================================

const char* ssid = "DeepakHotspot";
const char* password = "12345678";


// ============================================================
// NURSE CONFIGURATION
// ============================================================
// BOTH NURSES RECEIVE EVERY PATIENT CALL.
//
// Nurse A -> 172.20.10.8 -> Zone A
// Nurse B -> 172.20.10.2 -> Zone B
//
// The patient zone is used to determine which nurse is
// geographically preferred.
//
// IMPORTANT:
// Both nurses are STILL notified.
// ============================================================

const char* nurseIPs[] = {
  "172.20.10.8",   // Nurse A
  "172.20.10.3"    // Nurse B
};

const char* nurseZones[] = {
  "A",
  "B"
};

const int NURSE_COUNT = 2;


WiFiServer patientServer(80);


// ============================================================
// PINS
// ============================================================

#define CALL_BUTTON 4
#define PIR_PIN 5
#define BED_BUTTON 16
#define RISK_BUTTON 17
#define WARD_BUTTON 18

// OLED + MPU6050
#define SDA_PIN 21
#define SCL_PIN 22

#define MPU_ADDR 0x68

#define PWR_MGMT_1   0x6B
#define ACCEL_CONFIG 0x1C
#define GYRO_CONFIG  0x1B
#define ACCEL_XOUT_H 0x3B


// ============================================================
// PATIENT DATA
// ============================================================

int riskLevel = 1;

int wardLevel = 2;


// ============================================================
// WARD NAME
// ============================================================

const char* wardName(int w) {

  if (w == 1)
    return "GENERAL";

  if (w == 2)
    return "POST-OP";

  if (w == 3)
    return "ICU";

  return "EMERGENCY";
}


// ============================================================
// TIME
// ============================================================

int timeLevel = 1;

bool ntpValid = false;

int currentHour = -1;

unsigned long lastNtpUpdate = 0;


// India Standard Time
const long GMT_OFFSET_SEC = 19800;

const int DAYLIGHT_OFFSET_SEC = 0;


// ============================================================
// UPDATE TIME
// ============================================================

void updateTimeLevel() {

  struct tm timeInfo;


  if (
    getLocalTime(
      &timeInfo,
      1000
    )
  ) {

    ntpValid = true;

    currentHour =
      timeInfo.tm_hour;


    // DAY
    // 06:00 - 17:59
    if (
      currentHour >= 6 &&
      currentHour < 18
    ) {

      timeLevel = 0;
    }


    // EVENING
    // 18:00 - 21:59
    else if (
      currentHour >= 18 &&
      currentHour < 22
    ) {

      timeLevel = 1;
    }


    // NIGHT
    // 22:00 - 05:59
    else {

      timeLevel = 2;
    }
  }


  else {

    ntpValid = false;

    currentHour = -1;

    // Explicit fallback
    timeLevel = 1;
  }
}


// ============================================================
// TIME NAME
// ============================================================

const char* timeName() {

  if (!ntpValid)
    return "NTP?";

  if (timeLevel == 0)
    return "DAY";

  if (timeLevel == 1)
    return "EVE";

  return "NIGHT";
}


// ============================================================
// ZONE DISTANCE
// ============================================================
// Prototype walking-distance model.
//
// Same zone       = 0
// Adjacent zone   = 1
// Other/farther   = 2
//
// This is NOT GPS.
// ============================================================

int zoneDistance(
  const char* a,
  const char* b
) {

  if (
    strcmp(a, b) == 0
  ) {

    return 0;
  }


  if (
    (strcmp(a, "A") == 0 &&
     strcmp(b, "B") == 0) ||

    (strcmp(a, "B") == 0 &&
     strcmp(b, "A") == 0)
  ) {

    return 1;
  }


  if (
    (strcmp(a, "B") == 0 &&
     strcmp(b, "C") == 0) ||

    (strcmp(a, "C") == 0 &&
     strcmp(b, "B") == 0)
  ) {

    return 1;
  }


  return 2;
}


// ============================================================
// MPU6050 MOTION
// ============================================================

enum MotionLevel {

  MOTION_REST = 0,

  MOTION_NORMAL = 1,

  MOTION_ABNORMAL = 3,

  MOTION_POSSIBLE_FALL = 5
};

MotionLevel motionLevel =
  MOTION_REST;


// ============================================================
// MOTION THRESHOLDS
// ============================================================

const float REST_DYNAMIC = 0.10;

const float REST_GYRO = 20.0;

const float ABNORMAL_DYNAMIC = 1.00;

const float ABNORMAL_GYRO = 140.0;


// ============================================================
// FALL THRESHOLDS
// ============================================================

const float THRESHOLD_FALL_LOW_ACC = 0.30;

const float THRESHOLD_FALL_IMPACT_ACC = 1.70;

const float THRESHOLD_FALL_ROTATION = 250.0;

const float FALL_STILL_DYNAMIC = 0.20;

const float FALL_STILL_GYRO = 30.0;


// ============================================================
// FALL TIMING
// ============================================================

const unsigned long LOW_ACC_TIMEOUT = 3000;

const unsigned long IMPACT_TIMEOUT = 3000;

const unsigned long ROTATION_TIMEOUT = 3000;

const unsigned long STILLNESS_REQUIRED = 800;


// ============================================================
// FALL STATE
// ============================================================

enum FallState {

  STATE_FALL_IDLE,

  STATE_FALL_LOW_ACC,

  STATE_FALL_IMPACT,

  STATE_FALL_ROTATION,

  STATE_FALL_STILLNESS,

  STATE_FALL_CONFIRMED
};


FallState fallState =
  STATE_FALL_IDLE;


unsigned long lowAccTime = 0;

unsigned long impactTime = 0;

unsigned long rotationTime = 0;

unsigned long stillnessStart = 0;


bool impactDetected = false;

bool rotationDetected = false;


// ============================================================
// MPU VARIABLES
// ============================================================

unsigned long lastMPUSample = 0;

int16_t rawAx;
int16_t rawAy;
int16_t rawAz;

int16_t rawGx;
int16_t rawGy;
int16_t rawGz;

float latestAcc = 1.0;

float latestDynamic = 0.0;

float latestGyro = 0.0;


// ============================================================
// MPU WRITE
// ============================================================

void writeMPU(
  byte reg,
  byte value
) {

  Wire.beginTransmission(
    MPU_ADDR
  );

  Wire.write(reg);

  Wire.write(value);

  Wire.endTransmission();
}


// ============================================================
// MPU READ
// ============================================================

void readMPU() {

  Wire.beginTransmission(
    MPU_ADDR
  );

  Wire.write(
    ACCEL_XOUT_H
  );

  Wire.endTransmission(
    false
  );

  Wire.requestFrom(
    MPU_ADDR,
    14
  );


  if (
    Wire.available() >= 14
  ) {

    rawAx =
      Wire.read() << 8 |
      Wire.read();

    rawAy =
      Wire.read() << 8 |
      Wire.read();

    rawAz =
      Wire.read() << 8 |
      Wire.read();


    // Temperature
    Wire.read();
    Wire.read();


    rawGx =
      Wire.read() << 8 |
      Wire.read();

    rawGy =
      Wire.read() << 8 |
      Wire.read();

    rawGz =
      Wire.read() << 8 |
      Wire.read();
  }
}


// ============================================================
// RESET FALL
// ============================================================

void resetFall() {

  fallState =
    STATE_FALL_IDLE;

  impactDetected =
    false;

  rotationDetected =
    false;

  lowAccTime =
    0;

  impactTime =
    0;

  rotationTime =
    0;

  stillnessStart =
    0;
}


// ============================================================
// FALL DETECTOR
// ============================================================

void updateFallDetector() {

  unsigned long now =
    millis();


  // Confirmed fall remains active
  if (
    fallState ==
    STATE_FALL_CONFIRMED
  ) {

    motionLevel =
      MOTION_POSSIBLE_FALL;

    return;
  }


  // ----------------------------------------------------------
  // IDLE -> LOW ACC
  // ----------------------------------------------------------

  if (
    fallState ==
    STATE_FALL_IDLE
  ) {

    if (
      latestAcc <=
      THRESHOLD_FALL_LOW_ACC
    ) {

      lowAccTime =
        now;

      impactDetected =
        false;

      rotationDetected =
        false;

      fallState =
        STATE_FALL_LOW_ACC;

      Serial.println(
        ">>> LOW ACC DETECTED"
      );
    }
  }


  // ----------------------------------------------------------
  // LOW ACC
  // ----------------------------------------------------------

  else if (
    fallState ==
    STATE_FALL_LOW_ACC
  ) {

    if (
      latestAcc >=
      THRESHOLD_FALL_IMPACT_ACC
    ) {

      impactDetected =
        true;

      impactTime =
        now;

      Serial.println(
        ">>> IMPACT DETECTED"
      );
    }


    if (
      latestGyro >=
      THRESHOLD_FALL_ROTATION
    ) {

      rotationDetected =
        true;

      rotationTime =
        now;

      Serial.println(
        ">>> ROTATION DETECTED"
      );
    }


    if (
      impactDetected &&
      rotationDetected
    ) {

      fallState =
        STATE_FALL_ROTATION;

      Serial.println(
        ">>> IMPACT + ROTATION CONFIRMED"
      );
    }


    if (
      now -
      lowAccTime >
      LOW_ACC_TIMEOUT
    ) {

      resetFall();
    }
  }


  // ----------------------------------------------------------
  // IMPACT
  // ----------------------------------------------------------

  else if (
    fallState ==
    STATE_FALL_IMPACT
  ) {

    if (
      latestGyro >=
      THRESHOLD_FALL_ROTATION
    ) {

      rotationDetected =
        true;

      rotationTime =
        now;

      fallState =
        STATE_FALL_ROTATION;
    }


    if (
      now -
      impactTime >
      IMPACT_TIMEOUT
    ) {

      resetFall();
    }
  }


  // ----------------------------------------------------------
  // ROTATION
  // ----------------------------------------------------------

  else if (
    fallState ==
    STATE_FALL_ROTATION
  ) {

    if (
      latestDynamic <=
      FALL_STILL_DYNAMIC &&
      latestGyro <=
      FALL_STILL_GYRO
    ) {

      if (
        stillnessStart == 0
      ) {

        stillnessStart =
          now;

        fallState =
          STATE_FALL_STILLNESS;
      }
    }


    if (
      now -
      rotationTime >
      ROTATION_TIMEOUT
    ) {

      resetFall();
    }
  }


  // ----------------------------------------------------------
  // STILLNESS
  // ----------------------------------------------------------

  else if (
    fallState ==
    STATE_FALL_STILLNESS
  ) {

    if (
      latestDynamic <=
      FALL_STILL_DYNAMIC &&
      latestGyro <=
      FALL_STILL_GYRO
    ) {

      if (
        now -
        stillnessStart >=
        STILLNESS_REQUIRED
      ) {

        fallState =
          STATE_FALL_CONFIRMED;

        motionLevel =
          MOTION_POSSIBLE_FALL;


        Serial.println();
        Serial.println(
          "================================"
        );

        Serial.println(
          "*** POSSIBLE FALL DETECTED ***"
        );

        Serial.println(
          "================================"
        );
      }
    }


    else {

      resetFall();
    }
  }


  // ==========================================================
  // MOTION CLASSIFICATION
  // ==========================================================

  if (
    fallState ==
    STATE_FALL_CONFIRMED
  ) {

    motionLevel =
      MOTION_POSSIBLE_FALL;
  }

  else if (
    latestDynamic <=
    REST_DYNAMIC &&
    latestGyro <=
    REST_GYRO
  ) {

    motionLevel =
      MOTION_REST;
  }

  else if (
    latestDynamic >=
    ABNORMAL_DYNAMIC ||
    latestGyro >=
    ABNORMAL_GYRO
  ) {

    motionLevel =
      MOTION_ABNORMAL;
  }

  else {

    motionLevel =
      MOTION_NORMAL;
  }
}


// ============================================================
// UPDATE MPU
// ============================================================

void updateMPU() {

  if (
    millis() -
    lastMPUSample <
    20
  )
    return;


  lastMPUSample =
    millis();


  readMPU();


  float ax =
    rawAx / 8192.0;

  float ay =
    rawAy / 8192.0;

  float az =
    rawAz / 8192.0;


  float gx =
    rawGx / 65.5;

  float gy =
    rawGy / 65.5;

  float gz =
    rawGz / 65.5;


  latestAcc =
    sqrt(
      ax * ax +
      ay * ay +
      az * az
    );


  latestDynamic =
    fabs(
      latestAcc - 1.0
    );


  latestGyro =
    sqrt(
      gx * gx +
      gy * gy +
      gz * gz
    );


  updateFallDetector();
}


// ============================================================
// MOTION NAME
// ============================================================

const char* motionName() {

  if (
    motionLevel ==
    MOTION_REST
  )
    return "REST";

  if (
    motionLevel ==
    MOTION_NORMAL
  )
    return "NORMAL";

  if (
    motionLevel ==
    MOTION_ABNORMAL
  )
    return "ABNORMAL";

  return "FALL";
}


// ============================================================
// PRIORITY SCORING
// ============================================================

int calculateRiskContribution() {

  return riskLevel * 5;
}


int calculateWardContribution() {

  return wardLevel * 2;
}


int calculateTimeContribution() {

  return timeLevel;
}


int calculateMotionContribution() {

  return
    ((int)motionLevel) * 3;
}


int calculateScore() {

  return
    calculateRiskContribution() +
    calculateWardContribution() +
    calculateTimeContribution() +
    calculateMotionContribution();
}


// ============================================================
// PRIORITY
// ============================================================

const char* priorityFromScore(
  int score
) {

  if (
    score <= 14
  )
    return "High";

  if (
    score <= 24
  )
    return "Emergency";

  return "Critical";
}


// ============================================================
// CALL STATE
// ============================================================

bool callActive = false;

bool accepted = false;

bool waitingForAck = false;

bool escalated = false;

unsigned long activeCallId = 0;
unsigned long nextCallId = 0;
bool assignmentNoticePending = false;

int assignedNurse = 0;

String lastPriority = "-";


unsigned long callStartTime = 0;

unsigned long acceptTime = 0;

// Keep the original ACK / nurse-arrival result on OLED for 8 seconds.
// Otherwise the 250 ms live refresh immediately overwrites it with READY.
unsigned long nurseArrivedDisplayAt = 0;
unsigned long nurseArrivalElapsedMs = 0;
int arrivedNurseId = 0;
const unsigned long NURSE_ARRIVED_DISPLAY_MS = 8000;


unsigned long totalResponseTime = 0;

unsigned long totalAcceptTime = 0;

int totalCallsHandled = 0;


// ============================================================
// HTTP GET
// ============================================================

String httpGetBody(
  const char* ip,
  const String& path
) {

  if (
    WiFi.status() !=
    WL_CONNECTED
  )
    return "";


  HTTPClient http;


  String url =
    String("http://") +
    ip +
    path;


  http.begin(
    url
  );


  http.setConnectTimeout(
    500
  );

  http.setTimeout(
    700
  );


  int code =
    http.GET();


  String body =
    (code > 0)
    ? http.getString()
    : "";


  http.end();


  return body;
}


// ============================================================
// SEND GET
// ============================================================

void sendGet(
  const char* ip,
  const String& path
) {

  httpGetBody(
    ip,
    path
  );
}


// ============================================================
// NURSE AVAILABILITY
// ============================================================

bool nurseAvailable(
  int index
) {

  String body =
    httpGetBody(
      nurseIPs[index],
      "/status"
    );


  return
    body.indexOf(
      "AVAILABLE"
    ) >= 0;
}


// ============================================================
// BROADCAST CALL TO BOTH NURSES
// ============================================================
//
// IMPORTANT:
// BOTH nurses receive the call.
//
// Zone is included in the request.
// The nurse closest to the patient is determined using
// the predefined zone model.
//
// Current design:
//   Patient Zone A -> Nurse A preferred
//   Patient Zone B -> Nurse B preferred
//
// But BOTH nurses are notified.
// ============================================================

void broadcastCall() {

  int score =
    calculateScore();


  String priority =
    priorityFromScore(
      score
    );


  lastPriority =
    priority;


  // ----------------------------------------------------------
  // Determine preferred nurse
  // ----------------------------------------------------------

  int preferredNurse =
    0;


  int bestDistance =
    zoneDistance(
      PATIENT_ZONE,
      nurseZones[0]
    );


  for (
    int i = 1;
    i < NURSE_COUNT;
    i++
  ) {

    int d =
      zoneDistance(
        PATIENT_ZONE,
        nurseZones[i]
      );


    if (
      d <
      bestDistance
    ) {

      bestDistance =
        d;

      preferredNurse =
        i;
    }
  }


  Serial.println();

  Serial.println(
    "========== CALL BROADCAST =========="
  );

  Serial.print(
    "Patient Bed: "
  );

  Serial.println(
    PATIENT_BED
  );

  Serial.print(
    "Patient Zone: "
  );

  Serial.println(
    PATIENT_ZONE
  );

  Serial.print(
    "Score: "
  );

  Serial.println(
    score
  );

  Serial.print(
    "Priority: "
  );

  Serial.println(
    priority
  );

  Serial.print(
    "Preferred Nurse: "
  );

  Serial.println(
    preferredNurse + 1
  );

  Serial.println(
    "Sending to BOTH nurses..."
  );


  // ----------------------------------------------------------
  // Create nearest-first order
  // ----------------------------------------------------------

  int order[3] = {
    0,
    1,
    2
  };


  for (
    int a = 0;
    a < NURSE_COUNT - 1;
    a++
  ) {

    for (
      int b = a + 1;
      b < NURSE_COUNT;
      b++
    ) {

      int distanceA =
        zoneDistance(
          PATIENT_ZONE,
          nurseZones[order[a]]
        );


      int distanceB =
        zoneDistance(
          PATIENT_ZONE,
          nurseZones[order[b]]
        );


      if (
        distanceB <
        distanceA
      ) {

        int temp =
          order[a];

        order[a] =
          order[b];

        order[b] =
          temp;
      }
    }
  }


  // ----------------------------------------------------------
  // SEND TO ALL NURSES
  // ----------------------------------------------------------

  for (
    int k = 0;
    k < NURSE_COUNT;
    k++
  ) {

    int i =
      order[k];


    bool available =
      nurseAvailable(
        i
      );


    String path =
      "/call?id=" + String(activeCallId) +
    "&bed=" +
      String(PATIENT_BED) +

      "&patient=" +
      String(PATIENT_BED) +

      "&priority=" +
      priority +

      "&score=" +
      String(score) +

      "&ward=" +
      String(wardLevel) +

      "&motion=" +
      String((int)motionLevel) +

      "&zone=" +
      String(PATIENT_ZONE) +

      "&preferred=" +
      String(
        i == preferredNurse
        ? 1
        : 0
      );


    // Fall calls are explicitly marked.
    if (
      motionLevel ==
      MOTION_POSSIBLE_FALL
    ) {

      path +=
        "&fall=1";
    }


    Serial.print(
      "Nurse "
    );

    Serial.print(
      i + 1
    );

    Serial.print(
      " Zone "
    );

    Serial.print(
      nurseZones[i]
    );

    Serial.print(
      " -> "
    );


    if (
      available
    ) {

      Serial.println(
        "AVAILABLE - CALL SENT"
      );
    }

    else {

      Serial.println(
        "NOT AVAILABLE - CALL STILL SENT"
      );
    }


    // IMPORTANT:
    // We send regardless of availability.
    sendGet(
      nurseIPs[i],
      path
    );
  }


  Serial.println(
    "===================================="
  );
}


// ============================================================
// ASSIGNMENT NOTIFICATION
// ============================================================

void notifyAssignment() {

  String path =
    "/assigned?id=" + String(activeCallId) +
    "&bed=" +
    String(PATIENT_BED) +

    "&nurse=" +
    String(assignedNurse);


  for (
    int i = 0;
    i < NURSE_COUNT;
    i++
  ) {

    sendGet(
      nurseIPs[i],
      path
    );
  }
}


// ============================================================
// ESCALATION
// ============================================================

void sendEscalation() {

  String path =
    "/escalate?id=" + String(activeCallId) +
    "&bed=" + String(PATIENT_BED) +
    "&priority=Critical" +
    "&score=" +
    String(calculateScore()) +

    "&ward=" +
    String(wardLevel) +

    "&motion=" +
    String((int)motionLevel) +

    "&zone=" +
    String(PATIENT_ZONE) +

    "&escalated=1";


  // Escalation goes to BOTH nurses.
  for (
    int i = 0;
    i < NURSE_COUNT;
    i++
  ) {

    sendGet(
      nurseIPs[i],
      path
    );
  }
}


// ============================================================
// PATIENT OLED
// ============================================================

void showPatientMain() {

  // Preserve the existing confirmation UI until its viewing interval ends.
  // A genuinely new call takes priority over this completed-call message.
  if (!callActive && nurseArrivedDisplayAt != 0 &&
      millis() - nurseArrivedDisplayAt < NURSE_ARRIVED_DISPLAY_MS) {
    display.clearDisplay();
    display.setCursor(0, 0);
    display.println("NURSE ARRIVED");
    display.print("Bed ");
    display.println(PATIENT_BED);
    display.print("Nurse ");
    display.println(arrivedNurseId);
    display.print("Time: ");
    display.print(nurseArrivalElapsedMs / 1000.0, 1);
    display.println(" s");
    display.display();
    return;
  }

  int score =
    calculateScore();


  display.clearDisplay();

  display.setCursor(
    0,
    0
  );


  display.print(
    "BED:"
  );

  display.print(
    PATIENT_BED
  );

  display.print(
    " R:"
  );

  display.println(
    riskLevel
  );


  display.print(
    "ZONE:"
  );

  display.print(
    PATIENT_ZONE
  );

  display.print(
    " W:"
  );

  display.println(
    wardLevel
  );


  display.print(
    "MOTION:"
  );

  display.println(
    motionName()
  );


  display.print(
    "SCORE:"
  );

  display.print(
    score
  );

  display.print(
    " "
  );

  display.println(
    priorityFromScore(
      score
    )
  );


  if (
    ntpValid &&
    currentHour >= 0
  ) {

    struct tm timeInfo;


    if (
      getLocalTime(
        &timeInfo,
        10
      )
    ) {

      char timeText[6];

      strftime(
        timeText,
        sizeof(timeText),
        "%H:%M",
        &timeInfo
      );


      display.print(
        "TIME:"
      );

      display.print(
        timeText
      );

      display.print(
        " "
      );

      display.println(
        timeName()
      );
    }

    else {

      display.println(
        "TIME:NTP?"
      );
    }
  }

  else {

    display.println(
      "TIME:NTP?"
    );
  }


  // ----------------------------------------------------------
  // CALL STATUS
  // ----------------------------------------------------------

  if (
    callActive
  ) {

    if (
      accepted
    ) {

      display.print(
        "NURSE:"
      );

      display.print(
        assignedNurse
      );

      display.println(
        " ASSIGNED"
      );
    }

    else if (
      escalated
    ) {

      display.println(
        "ESCALATED"
      );
    }

    else {

      display.println(
        "CALL ACTIVE"
      );
    }
  }

  else {

    display.println(
      "READY"
    );
  }


  display.display();
}


// ============================================================
// MESSAGE DISPLAY
// ============================================================

void showMessage(
  const String& a,
  const String& b = "",
  const String& c = "",
  const String& d = ""
) {

  display.clearDisplay();

  display.setCursor(
    0,
    0
  );


  display.println(
    a
  );


  if (
    b.length()
  )
    display.println(
      b
    );


  if (
    c.length()
  )
    display.println(
      c
    );


  if (
    d.length()
  )
    display.println(
      d
    );


  display.display();
}


// ============================================================
// REQUEST PARAMETER
// ============================================================

String getParam(
  String req,
  String key
) {

  int p =
    req.indexOf(
      key + "="
    );


  if (
    p < 0
  )
    return "";


  int s =
    p +
    key.length() +
    1;


  int e =
    req.indexOf(
      '&',
      s
    );


  if (
    e < 0
  ) {

    e =
      req.indexOf(
        ' ',
        s
      );
  }


  if (
    e < 0
  ) {

    e =
      req.length();
  }


  return req.substring(
    s,
    e
  );
}


// ============================================================
// SERVER
// ============================================================

void handleServer() {

  WiFiClient client =
    patientServer.available();


  if (
    !client
  )
    return;


  String req =
    client.readStringUntil(
      '\r'
    );


  client.flush();


  String reply = "REJECTED";
  unsigned long requestId = getParam(req, "id").toInt();
  int requestBed = getParam(req, "bed").toInt();
  int requestNurse = getParam(req, "nurse").toInt();
  bool rightCall = callActive && requestId == activeCallId && requestBed == PATIENT_BED;

  // ----------------------------------------------------------
  // ACCEPT
  // ----------------------------------------------------------

  if (
    req.indexOf(
      "/accept"
    ) >= 0 &&
    rightCall &&
    !accepted
  ) {

    int n =
      getParam(
        req,
        "nurse"
      ).toInt();


    if (
      n > 0
    ) {

      assignedNurse =
        n;

      accepted =
        true;

      waitingForAck =
        true;

      acceptTime =
        millis();


      assignmentNoticePending = true;
      reply = "ACCEPTED";


      showMessage(
        "NURSE ASSIGNED",
        "Nurse " +
        String(n),
        "Waiting for ACK"
      );


      Serial.println();

      Serial.println(
        "========== CALL ACCEPTED =========="
      );

      Serial.print(
        "Patient Bed: "
      );

      Serial.println(
        PATIENT_BED
      );

      Serial.print(
        "Accepted by Nurse: "
      );

      Serial.println(
        n
      );

      Serial.print(
        "Call->Accept: "
      );

      Serial.print(
        (millis() -
         callStartTime) /
        1000.0
      );

      Serial.println(
        " s"
      );

      Serial.println(
        "==================================="
      );
    }
  }


  // ----------------------------------------------------------
  // ACK
  // ----------------------------------------------------------

  if (
    req.indexOf(
      "/ack"
    ) >= 0 &&
    rightCall &&
    accepted &&
    requestNurse == assignedNurse
  ) {

    reply = "COMPLETED";
    unsigned long response =
      millis() -
      callStartTime;


    unsigned long acceptDelay =
      acceptTime -
      callStartTime;


    totalCallsHandled++;

    totalResponseTime +=
      response;

    totalAcceptTime +=
      acceptDelay;


    float average =
      (float)
      totalResponseTime /
      totalCallsHandled /
      1000.0;

    nurseArrivedDisplayAt = millis();
    nurseArrivalElapsedMs = response;
    arrivedNurseId = assignedNurse;


    showMessage(
      "NURSE ARRIVED",
      "Bed " +
      String(PATIENT_BED),
      "Time: " +
      String(
        response / 1000.0,
        1
      ) +
      " s"
    );


    Serial.println();

    Serial.println(
      "========== CALL COMPLETE =========="
    );

    Serial.print(
      "Patient Bed: "
    );

    Serial.println(
      PATIENT_BED
    );

    Serial.print(
      "Priority: "
    );

    Serial.println(
      lastPriority
    );

    Serial.print(
      "Call->Accept: "
    );

    Serial.print(
      acceptDelay /
      1000.0,
      1
    );

    Serial.println(
      " s"
    );

    Serial.print(
      "Call->ACK: "
    );

    Serial.print(
      response /
      1000.0,
      1
    );

    Serial.println(
      " s"
    );

    Serial.print(
      "Escalated: "
    );

    Serial.println(
      escalated ?
      "Yes" :
      "No"
    );

    Serial.print(
      "Average Call->ACK: "
    );

    Serial.print(
      average,
      1
    );

    Serial.println(
      " s"
    );

    Serial.println(
      "===================================="
    );


    callActive =
      false;

    accepted =
      false;

    waitingForAck =
      false;

    escalated =
      false;

    assignedNurse =
      0;


    if (
      fallState ==
      STATE_FALL_CONFIRMED
    ) {

      resetFall();

      motionLevel =
        MOTION_REST;
    }
  }


  // ----------------------------------------------------------
  // HTTP RESPONSE
  // ----------------------------------------------------------

  client.println(
    "HTTP/1.1 200 OK"
  );

  client.println(
    "Content-Type: text/plain"
  );

  client.println();

  client.println(reply);

  client.stop();
}


// ============================================================
// AUTOMATIC FALL CALL
// ============================================================

void triggerAutomaticFallCall() {

  if (
    callActive
  )
    return;


  updateTimeLevel();


  int score =
    calculateScore();


  // Possible fall is always Critical.
  lastPriority =
    "Critical";


  callStartTime =
    millis();
  activeCallId = ++nextCallId;


  callActive =
    true;

  waitingForAck =
    true;

  accepted =
    false;

  escalated =
    false;


  showMessage(
    "POSSIBLE FALL!",
    "AUTO CALL",
    "Bed: " +
    String(PATIENT_BED),
    "CRITICAL"
  );


  String path =
    "/call?id=" + String(activeCallId) +
    "&bed=" +
    String(PATIENT_BED) +

    "&patient=" +
    String(PATIENT_BED) +

    "&priority=Critical" +

    "&score=" +
    String(score) +

    "&ward=" +
    String(wardLevel) +

    "&motion=5" +

    "&zone=" +
    String(PATIENT_ZONE) +

    "&fall=1";


  // BOTH nurses receive automatic fall alert.
  for (
    int i = 0;
    i < NURSE_COUNT;
    i++
  ) {

    sendGet(
      nurseIPs[i],
      path
    );
  }


  Serial.println(
    "Automatic fall call sent to BOTH nurses."
  );
}


// ============================================================
// BUTTONS
// ============================================================

void handleButtons() {

  static unsigned long lastButton =
    0;


  if (
    millis() -
    lastButton <
    250
  )
    return;


  // ----------------------------------------------------------
  // BED BUTTON
  // ----------------------------------------------------------

  if (
    digitalRead(
      BED_BUTTON
    ) == LOW &&
    !callActive
  ) {

    lastButton =
      millis();


    PATIENT_BED++;


    if (
      PATIENT_BED > 3
    )
      PATIENT_BED = 1;


    showPatientMain();
  }


  // ----------------------------------------------------------
  // RISK BUTTON
  // ----------------------------------------------------------

  else if (
    digitalRead(
      RISK_BUTTON
    ) == LOW
  ) {

    lastButton =
      millis();


    riskLevel++;


    if (
      riskLevel > 4
    )
      riskLevel = 1;


    showPatientMain();
  }


  // ----------------------------------------------------------
  // WARD BUTTON
  // ----------------------------------------------------------

  else if (
    digitalRead(
      WARD_BUTTON
    ) == LOW
  ) {

    lastButton =
      millis();


    wardLevel++;


    if (
      wardLevel > 4
    )
      wardLevel = 1;


    showPatientMain();
  }


  // ----------------------------------------------------------
  // CALL BUTTON
  // ----------------------------------------------------------

  else if (
    digitalRead(
      CALL_BUTTON
    ) == LOW &&
    !callActive
  ) {

    lastButton =
      millis();


    updateTimeLevel();


    int score =
      calculateScore();


    lastPriority =
      priorityFromScore(
        score
      );


    callStartTime =
      millis();
    activeCallId = ++nextCallId;


    callActive =
      true;

    waitingForAck =
      true;

    accepted =
      false;

    escalated =
      false;


    showMessage(
      "SENDING CALL",
      "Bed " +
      String(PATIENT_BED),
      "Score: " +
      String(score),
      lastPriority
    );


    // Send to BOTH nurses.
    broadcastCall();


    delay(
      300
    );


    showPatientMain();
  }
}


// ============================================================
// ESCALATION
// ============================================================

void handleEscalation() {

  if (
    callActive &&
    !accepted &&
    !escalated &&
    millis() -
    callStartTime >=
    10000
  ) {

    escalated =
      true;


    lastPriority =
      "Critical";


    showMessage(
      "NO RESPONSE!",
      "ESCALATING...",
      "ALL NURSES"
    );


    sendEscalation();


    delay(
      500
    );


    showPatientMain();
  }
}


// ============================================================
// WIFI
// ============================================================

void connectWiFi() {

  showMessage(
    "Connecting WiFi..."
  );


  WiFi.mode(
    WIFI_STA
  );


  WiFi.begin(
    ssid,
    password
  );


  unsigned long start =
    millis();


  while (
    WiFi.status() !=
    WL_CONNECTED &&
    millis() -
    start <
    15000
  ) {

    delay(
      300
    );
  }


  if (
    WiFi.status() ==
    WL_CONNECTED
  ) {

    Serial.println();

    Serial.println(
      "================================"
    );

    Serial.print(
      "Patient Bed: "
    );

    Serial.println(
      PATIENT_BED
    );

    Serial.print(
      "Patient Zone: "
    );

    Serial.println(
      PATIENT_ZONE
    );

    Serial.print(
      "Patient IP: "
    );

    Serial.println(
      WiFi.localIP()
    );

    Serial.println(
      "Nurse A IP: 172.20.10.8"
    );

    Serial.println(
      "Nurse B IP: 172.20.10.2"
    );

    Serial.println(
      "================================"
    );


    showMessage(
      "WiFi Connected",
      WiFi.localIP().toString(),
      "Bed:" +
      String(PATIENT_BED),
      "Zone:" +
      String(PATIENT_ZONE)
    );


    delay(
      1000
    );


    // NTP
    configTime(
      GMT_OFFSET_SEC,
      DAYLIGHT_OFFSET_SEC,
      "pool.ntp.org",
      "time.nist.gov"
    );


    Serial.println(
      "Waiting for NTP..."
    );


    unsigned long ntpStart =
      millis();


    while (
      !ntpValid &&
      millis() -
      ntpStart <
      10000
    ) {

      updateTimeLevel();

      delay(
        500
      );
    }


    updateTimeLevel();


    Serial.print(
      "NTP valid: "
    );

    Serial.println(
      ntpValid ?
      "YES" :
      "NO"
    );


    if (
      ntpValid
    ) {

      Serial.print(
        "IST Hour: "
      );

      Serial.println(
        currentHour
      );

      Serial.print(
        "Time Level: "
      );

      Serial.println(
        timeName()
      );
    }
  }


  else {

    showMessage(
      "WiFi FAILED",
      "Check hotspot"
    );
  }
}


// ============================================================
// SETUP
// ============================================================

void setup() {

  Serial.begin(
    115200
  );


  delay(
    500
  );


  // ----------------------------------------------------------
  // BUTTONS
  // ----------------------------------------------------------

  pinMode(
    CALL_BUTTON,
    INPUT_PULLUP
  );

  pinMode(
    BED_BUTTON,
    INPUT_PULLUP
  );

  pinMode(
    RISK_BUTTON,
    INPUT_PULLUP
  );

  pinMode(
    WARD_BUTTON,
    INPUT_PULLUP
  );


  // PIR retained physically.
  // NOT USED for priority or motion classification.
  pinMode(
    PIR_PIN,
    INPUT
  );


  // ----------------------------------------------------------
  // I2C
  // ----------------------------------------------------------

  Wire.begin(
    SDA_PIN,
    SCL_PIN
  );


  // ----------------------------------------------------------
  // OLED
  // ----------------------------------------------------------

  if (
    !display.begin(
      SSD1306_SWITCHCAPVCC,
      0x3C
    )
  ) {

    Serial.println(
      "OLED initialization failed!"
    );
  }


  display.setTextSize(
    1
  );

  display.setTextColor(
    WHITE
  );


  // ----------------------------------------------------------
  // MPU6050
  // ----------------------------------------------------------

  writeMPU(
    PWR_MGMT_1,
    0x00
  );

  delay(
    100
  );


  // ±4g
  writeMPU(
    ACCEL_CONFIG,
    0x08
  );


  // ±500°/s
  writeMPU(
    GYRO_CONFIG,
    0x08
  );


  // ----------------------------------------------------------
  // WIFI
  // ----------------------------------------------------------

  connectWiFi();


  // ----------------------------------------------------------
  // SERVER
  // ----------------------------------------------------------

  patientServer.begin();


  showPatientMain();


  // ----------------------------------------------------------
  // STARTUP SERIAL
  // ----------------------------------------------------------

  Serial.println();

  Serial.println(
    "========================================"
  );

  Serial.println(
    "PATIENT NODE V6 READY"
  );

  Serial.println(
    "========================================"
  );

  Serial.print(
    "Patient Bed: "
  );

  Serial.println(
    PATIENT_BED
  );

  Serial.print(
    "Patient Zone: "
  );

  Serial.println(
    PATIENT_ZONE
  );

  Serial.println(
    "Nurse A: 172.20.10.8 / Zone A"
  );

  Serial.println(
    "Nurse B: 172.20.10.2 / Zone B"
  );

  Serial.println(
    "Every call -> BOTH nurses"
  );

  Serial.println(
    "Zone -> preferred nurse"
  );

  Serial.println(
    "First valid ACCEPT -> assignment"
  );

  Serial.println(
    "========================================"
  );
}


// ============================================================
// LOOP
// ============================================================

void loop() {

  // Patient HTTP server
  handleServer();

  if (assignmentNoticePending) {
    assignmentNoticePending = false;
    if (callActive && accepted) notifyAssignment();
  }


  // Continuous MPU6050
  updateMPU();


  // Buttons
  handleButtons();


  // Escalation
  handleEscalation();


  // NTP update every 60 seconds
  if (
    millis() -
    lastNtpUpdate >=
    60000
  ) {

    lastNtpUpdate =
      millis();

    updateTimeLevel();
  }


  // ----------------------------------------------------------
  // LIVE OLED
  // ----------------------------------------------------------

  static unsigned long lastDisplayUpdate =
    0;


  if (
    millis() -
    lastDisplayUpdate >=
    250
  ) {

    lastDisplayUpdate =
      millis();


    // During active calls the call state
    // should remain visible.
    showPatientMain();
  }


  // ----------------------------------------------------------
  // FALL TRANSITION
  // ----------------------------------------------------------

  static MotionLevel previousMotion =
    MOTION_REST;


  if (
    motionLevel !=
    previousMotion
  ) {

    previousMotion =
      motionLevel;


    Serial.print(
      "Motion changed: "
    );

    Serial.println(
      motionName()
    );


    if (
      motionLevel ==
      MOTION_POSSIBLE_FALL &&
      !callActive
    ) {

      Serial.println(
        "POSSIBLE FALL -> AUTO CALL"
      );


      triggerAutomaticFallCall();
    }
  }
}