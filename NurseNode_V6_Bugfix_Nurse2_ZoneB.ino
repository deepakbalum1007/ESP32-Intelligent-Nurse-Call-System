#include <WiFi.h>
#include <HTTPClient.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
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
// NURSE CONFIGURATION
// ============================================================
// CHANGE ONLY THESE TWO VALUES.
//
// NURSE A:
// const int NURSE_ID = 2;
// const char* NURSE_ZONE = "B";
//
// NURSE B:
// const int NURSE_ID = 2;
// const char* NURSE_ZONE = "B";
// ============================================================

const int NURSE_ID = 2;
const char* NURSE_ZONE = "B";


// ============================================================
// WIFI
// ============================================================

const char* ssid = "DeepakHotspot";
const char* password = "12345678";

WiFiServer server(80);


// ============================================================
// PINS
// ============================================================

#define AVAIL_BUTTON 15
#define ACK_BUTTON 23
#define ACCEPT_BUTTON 5

#define RED_LED 2
#define YELLOW_LED 4
#define GREEN_LED 18

#define BUZZER 19


// ============================================================
// NURSE STATES
// ============================================================

enum NurseState {

  OFFLINE,

  AVAILABLE,

  ALERT_RECEIVED,

  ATTENDING
};

NurseState nurseState = OFFLINE;


// ============================================================
// CURRENT CALL
// ============================================================

String currentBed = "-";

String currentPatientIP = "";

String currentPatientZone = "-";

String currentPriority = "-";

int currentScore = 0;

int currentWard = 0;

int currentMotion = 0;

bool escalatedCall = false;
unsigned long currentCallId = 0;
String lastPatientReply = "";


// ============================================================
// PENDING CALL QUEUE
// ============================================================
// Each pending call stores the Patient IP.
// This is critical because there are now TWO patients.
// ============================================================

struct PendingCall {

  bool valid;

  String bed;
  unsigned long callId;

  String patientIP;

  String patientZone;

  String priority;

  int score;

  int ward;

  int motion;

  bool escalated;
};


PendingCall queueCalls[5];


// ============================================================
// CLEAR QUEUE
// ============================================================

void clearQueue() {

  for (
    int i = 0;
    i < 5;
    i++
  ) {

    queueCalls[i].valid = false;
  }
}


// ============================================================
// PRIORITY VALUE
// ============================================================

int priorityValue(
  String priority
) {

  if (
    priority == "Critical"
  )
    return 3;

  if (
    priority == "Emergency"
  )
    return 2;

  return 1;
}


// ============================================================
// WARD NAME
// ============================================================

const char* wardName(
  int ward
) {

  if (ward == 1)
    return "GENERAL";

  if (ward == 2)
    return "POST-OP";

  if (ward == 3)
    return "ICU";

  if (ward == 4)
    return "EMERGENCY";

  return "UNKNOWN";
}


// ============================================================
// MOTION NAME
// ============================================================

const char* motionName(
  int motion
) {

  if (motion == 0)
    return "REST";

  if (motion == 1)
    return "NORMAL";

  if (motion == 3)
    return "ABNORMAL";

  if (motion == 5)
    return "FALL";

  return "UNKNOWN";
}


// ============================================================
// DISPLAY STATUS
// ============================================================

void showStatus() {

  // Turn all LEDs OFF first.
  digitalWrite(
    RED_LED,
    LOW
  );

  digitalWrite(
    YELLOW_LED,
    LOW
  );

  digitalWrite(
    GREEN_LED,
    LOW
  );


  display.clearDisplay();

  display.setCursor(
    0,
    0
  );


  // ==========================================================
  // OFFLINE
  // ==========================================================

  if (
    nurseState ==
    OFFLINE
  ) {

    display.println(
      "NURSE OFFLINE"
    );

    display.print(
      "ID:"
    );

    display.println(
      NURSE_ID
    );

    display.print(
      "ZONE:"
    );

    display.println(
      NURSE_ZONE
    );
  }


  // ==========================================================
  // AVAILABLE
  // ==========================================================

  else if (
    nurseState ==
    AVAILABLE
  ) {

    display.println(
      "AVAILABLE"
    );

    display.print(
      "NURSE:"
    );

    display.println(
      NURSE_ID
    );

    display.print(
      "ZONE:"
    );

    display.println(
      NURSE_ZONE
    );

    display.println(
      "Waiting for call"
    );


    digitalWrite(
      GREEN_LED,
      HIGH
    );
  }


  // ==========================================================
  // ALERT RECEIVED
  // ==========================================================

  else if (
    nurseState ==
    ALERT_RECEIVED
  ) {

    display.println(
      "ALERT RECEIVED"
    );

    display.print(
      "BED:"
    );

    display.println(
      currentBed
    );

    display.print(
      "P:"
    );

    display.println(
      currentPriority
    );

    display.print(
      "SCORE:"
    );

    display.println(
      currentScore
    );

    display.print(
      "Z:"
    );

    display.print(
      currentPatientZone
    );

    display.print(
      " W:"
    );

    display.println(
      currentWard
    );


    if (
      currentPriority ==
      "High"
    ) {

      digitalWrite(
        YELLOW_LED,
        HIGH
      );
    }

    else {

      digitalWrite(
        RED_LED,
        HIGH
      );
    }
  }


  // ==========================================================
  // ATTENDING
  // ==========================================================

  else {

    display.println(
      "ATTENDING"
    );

    display.print(
      "BED:"
    );

    display.println(
      currentBed
    );

    display.print(
      "NURSE:"
    );

    display.println(
      NURSE_ID
    );

    display.print(
      "P:"
    );

    display.println(
      currentPriority
    );

    display.print(
      "SCORE:"
    );

    display.println(
      currentScore
    );


    digitalWrite(
      YELLOW_LED,
      HIGH
    );
  }


  display.display();
}


// ============================================================
// MESSAGE
// ============================================================

void message(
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
// ALERT SOUND
// ============================================================

void alertSound(
  bool critical
) {

  int loops;

  int duration;


  if (
    critical
  ) {

    loops = 6;

    duration = 150;
  }

  else if (
    currentPriority ==
    "Emergency"
  ) {

    loops = 4;

    duration = 250;
  }

  else {

    loops = 3;

    duration = 300;
  }


  for (
    int i = 0;
    i < loops;
    i++
  ) {

    if (
      currentPriority ==
      "High"
    ) {

      digitalWrite(
        YELLOW_LED,
        HIGH
      );
    }

    else {

      digitalWrite(
        RED_LED,
        HIGH
      );
    }


    digitalWrite(
      BUZZER,
      HIGH
    );


    delay(
      duration
    );


    digitalWrite(
      RED_LED,
      LOW
    );

    digitalWrite(
      YELLOW_LED,
      LOW
    );

    digitalWrite(
      BUZZER,
      LOW
    );


    delay(
      duration
    );
  }


  showStatus();
}


// ============================================================
// PENDING CALL FLASH
// ============================================================

void flashPending() {

  for (
    int i = 0;
    i < 3;
    i++
  ) {

    digitalWrite(
      RED_LED,
      HIGH
    );

    digitalWrite(
      BUZZER,
      HIGH
    );


    delay(
      150
    );


    digitalWrite(
      RED_LED,
      LOW
    );

    digitalWrite(
      BUZZER,
      LOW
    );


    delay(
      150
    );
  }
}


// ============================================================
// ADD PENDING CALL
// ============================================================

bool addPending(
  unsigned long incomingCallId,
  String bed,
  String patientIP,
  String patientZone,
  String priority,
  int score,
  int ward,
  int motion,
  bool escalated
) {

  for (int i=0; i<5; i++) {
    if (queueCalls[i].valid && queueCalls[i].patientIP == patientIP &&
        queueCalls[i].callId == incomingCallId) {
      queueCalls[i].escalated |= escalated;
      if (escalated) queueCalls[i].priority = "Critical";
      return true;
    }
  }

  for (
    int i = 0;
    i < 5;
    i++
  ) {

    if (
      !queueCalls[i].valid
    ) {

      queueCalls[i].valid =
        true;

      queueCalls[i].bed =
        bed;
      queueCalls[i].callId = incomingCallId;

      queueCalls[i].patientIP =
        patientIP;

      queueCalls[i].patientZone =
        patientZone;

      queueCalls[i].priority =
        priority;

      queueCalls[i].score =
        score;

      queueCalls[i].ward =
        ward;

      queueCalls[i].motion =
        motion;

      queueCalls[i].escalated =
        escalated;


      return true;
    }
  }


  return false;
}


// ============================================================
// POP HIGHEST PRIORITY PENDING CALL
// ============================================================

bool popHighestPending() {

  int best = -1;


  for (
    int i = 0;
    i < 5;
    i++
  ) {

    if (
      !queueCalls[i].valid
    )
      continue;


    if (
      best < 0
    ) {

      best = i;

      continue;
    }


    // Highest score first.
    if (
      queueCalls[i].score >
      queueCalls[best].score
    ) {

      best = i;
    }


    // Priority is tie-breaker.
    else if (
      queueCalls[i].score ==
      queueCalls[best].score
    ) {

      if (
        priorityValue(
          queueCalls[i].priority
        )
        >
        priorityValue(
          queueCalls[best].priority
        )
      ) {

        best = i;
      }
    }
  }


  if (
    best < 0
  )
    return false;


  // ----------------------------------------------------------
  // Load selected call
  // ----------------------------------------------------------

  currentBed =
    queueCalls[best].bed;
  currentCallId = queueCalls[best].callId;

  currentPatientIP =
    queueCalls[best].patientIP;

  currentPatientZone =
    queueCalls[best].patientZone;

  currentPriority =
    queueCalls[best].priority;

  currentScore =
    queueCalls[best].score;

  currentWard =
    queueCalls[best].ward;

  currentMotion =
    queueCalls[best].motion;

  escalatedCall =
    queueCalls[best].escalated;


  queueCalls[best].valid =
    false;


  Serial.println();

  Serial.println(
    "Loaded pending call:"
  );

  Serial.print(
    "Patient IP: "
  );

  Serial.println(
    currentPatientIP
  );

  Serial.print(
    "Bed: "
  );

  Serial.println(
    currentBed
  );


  return true;
}


// ============================================================
// GET HTTP PARAMETER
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
// SEND REQUEST TO CURRENT PATIENT
// ============================================================
//
// IMPORTANT:
// Uses the IP stored from the incoming call.
// Therefore Nurse can serve Patient 1 OR Patient 2.
// ============================================================

int sendToPatient(
  const String& path
) {

  if (
    currentPatientIP.length() == 0
  ) {

    Serial.println(
      "ERROR: No Patient IP stored"
    );

    return -1;
  }


  if (
    WiFi.status() !=
    WL_CONNECTED
  ) {

    Serial.println(
      "ERROR: WiFi not connected"
    );

    return -1;
  }


  HTTPClient http;


  String url =
    String("http://") +
    currentPatientIP +
    path;


  Serial.print(
    "Sending to Patient: "
  );

  Serial.println(
    currentPatientIP
  );


  Serial.print(
    "URL: "
  );

  Serial.println(
    url
  );


  http.begin(
    url
  );


  http.setConnectTimeout(
    800
  );

  http.setTimeout(
    1000
  );


  int code =
    http.GET();


  Serial.print(
    "Patient HTTP response: "
  );

  Serial.println(
    code
  );


  lastPatientReply = code > 0 ? http.getString() : "";
  lastPatientReply.trim();
  http.end();


  return code;
}


// ============================================================
// HANDLE INCOMING CALL
// ============================================================
//
// senderIP comes directly from the TCP connection.
// This is more reliable than trying to send the Patient IP
// as a manually configured value.
// ============================================================

void handleCall(
  String req,
  String senderIP
) {
  unsigned long incomingCallId = getParam(req, "id").toInt();
  if (!incomingCallId) return;

  // ----------------------------------------------------------
  // Parse incoming call
  // ----------------------------------------------------------

  String bed =
    getParam(
      req,
      "bed"
    );


  String patientZone =
    getParam(
      req,
      "zone"
    );


  String priority =
    getParam(
      req,
      "priority"
    );


  int score =
    getParam(
      req,
      "score"
    ).toInt();


  int ward =
    getParam(
      req,
      "ward"
    ).toInt();


  int motion =
    getParam(
      req,
      "motion"
    ).toInt();


  bool escalated =
    getParam(
      req,
      "escalated"
    ) == "1";


  bool fallCall =
    getParam(
      req,
      "fall"
    ) == "1";


  // Critical priority and fall are NOT escalation events.
  // Escalation is represented only by /escalate.


  // ----------------------------------------------------------
  // Serial information
  // ----------------------------------------------------------

  Serial.println();

  Serial.println(
    "========== INCOMING CALL =========="
  );

  Serial.print(
    "Patient IP: "
  );

  Serial.println(
    senderIP
  );

  Serial.print(
    "Patient Zone: "
  );

  Serial.println(
    patientZone
  );

  Serial.print(
    "Bed: "
  );

  Serial.println(
    bed
  );

  Serial.print(
    "Priority: "
  );

  Serial.println(
    priority
  );

  Serial.print(
    "Score: "
  );

  Serial.println(
    score
  );

  Serial.print(
    "Ward: "
  );

  Serial.println(
    wardName(
      ward
    )
  );

  Serial.print(
    "Motion: "
  );

  Serial.println(
    motionName(
      motion
    )
  );

  Serial.print(
    "Fall: "
  );

  Serial.println(
    fallCall ?
    "YES" :
    "NO"
  );

  Serial.println(
    "==================================="
  );


  // Duplicate delivery of the same call must not create a pending copy.
  if (currentPatientIP == senderIP && currentCallId == incomingCallId &&
      (nurseState == ALERT_RECEIVED || nurseState == ATTENDING)) return;

  // ==========================================================
  // AVAILABLE NURSE
  // ==========================================================

  if (
    nurseState ==
    AVAILABLE
  ) {

    currentBed =
      bed;
    currentCallId = incomingCallId;

    currentPatientIP =
      senderIP;

    currentPatientZone =
      patientZone;

    currentPriority =
      priority;

    currentScore =
      score;

    currentWard =
      ward;

    currentMotion =
      motion;

    escalatedCall =
      escalated;


    nurseState =
      ALERT_RECEIVED;


    showStatus();


    alertSound(
      escalatedCall
    );
  }


  // ==========================================================
  // NURSE BUSY / OFFLINE / ALREADY ALERTED
  // ==========================================================

  else {

    bool stored =
      addPending(
        incomingCallId,
        bed,
        senderIP,
        patientZone,
        priority,
        score,
        ward,
        motion,
        escalated
      );


    if (
      stored
    ) {

      Serial.print(
        "Call queued - Bed "
      );

      Serial.print(
        bed
      );

      Serial.print(
        " from Patient "
      );

      Serial.println(
        senderIP
      );


      flashPending();


      showStatus();
    }


    else {

      Serial.println(
        "WARNING: Pending queue FULL"
      );


      message(
        "QUEUE FULL",
        "Call not stored"
      );


      delay(
        800
      );


      showStatus();
    }
  }
}


// ============================================================
// HANDLE ASSIGNMENT
// ============================================================
//
// Patient sends /assigned?nurse=X&bed=Y
//
// If this nurse won:
//     ALERT_RECEIVED -> ATTENDING
//
// If another nurse won:
//     ALERT_RECEIVED -> next pending / AVAILABLE
// ============================================================

void handleAssigned(
  String req, String senderIP
) {
  unsigned long assignedId = getParam(req, "id").toInt();
  if (!assignedId) return;
  for (int i=0;i<5;i++) {
    if (queueCalls[i].valid && queueCalls[i].patientIP == senderIP &&
        queueCalls[i].callId == assignedId) queueCalls[i].valid=false;
  }

  int assigned =
    getParam(
      req,
      "nurse"
    ).toInt();


  String assignedBed =
    getParam(
      req,
      "bed"
    );


  Serial.println();

  Serial.println(
    "========== ASSIGNMENT =========="
  );

  Serial.print(
    "Assigned Nurse: "
  );

  Serial.println(
    assigned
  );

  Serial.print(
    "Current Nurse: "
  );

  Serial.println(
    NURSE_ID
  );

  Serial.print(
    "Bed: "
  );

  Serial.println(
    assignedBed
  );

  Serial.println(
    "================================"
  );


  // ==========================================================
  // THIS NURSE WON
  // ==========================================================

  if (
    assigned ==
    NURSE_ID
  ) {

    if (
      nurseState == ALERT_RECEIVED && currentPatientIP == senderIP &&
      currentCallId == assignedId
    ) {

      // Confirm that the assignment belongs
      // to the alert currently shown.
      if (
        assignedBed.length() == 0 ||
        assignedBed == currentBed
      ) {

        nurseState =
          ATTENDING;


        message(
          "CALL ACCEPTED",
          "Bed " +
          currentBed,
          "Nurse " +
          String(NURSE_ID)
        );


        delay(
          700
        );


        showStatus();


        Serial.println(
          "Assignment confirmed - ATTENDING"
        );
      }
    }
  }


  // ==========================================================
  // ANOTHER NURSE WON
  // ==========================================================

  else {

    if (
      nurseState == ALERT_RECEIVED && currentPatientIP == senderIP &&
      currentCallId == assignedId
    ) {

      if (
        assignedBed.length() == 0 ||
        assignedBed == currentBed
      ) {

        message(
          "CALL ASSIGNED",
          "Nurse " +
          String(assigned),
          "No action needed"
        );


        delay(
          600
        );


        // If another call is waiting,
        // immediately take the highest priority one.
        if (
          popHighestPending()
        ) {

          nurseState =
            ALERT_RECEIVED;


          showStatus();


          alertSound(
            escalatedCall
          );
        }

        else {

          nurseState =
            AVAILABLE;


          showStatus();
        }
      }
    }
  }
}


// Escalation is a reminder for an EXISTING call, not a second /call.
void handleEscalate(String req, String senderIP) {
  unsigned long id = getParam(req, "id").toInt();
  if (!id) return;
  if (nurseState == ALERT_RECEIVED && currentPatientIP == senderIP && currentCallId == id) {
    if (!escalatedCall) {
      escalatedCall = true;
      currentPriority = "Critical";
      showStatus();
      alertSound(true);
    }
    return;
  }
  for (int i=0;i<5;i++) {
    if (queueCalls[i].valid && queueCalls[i].patientIP == senderIP && queueCalls[i].callId == id) {
      queueCalls[i].escalated = true;
      queueCalls[i].priority = "Critical";
      return;
    }
  }
  // Unknown or completed call: ignore stale escalation packet.
}

// ============================================================
// HANDLE HTTP REQUEST
// ============================================================

void handleRequest() {

  WiFiClient client =
    server.available();


  if (
    !client
  )
    return;


  // ----------------------------------------------------------
  // Get the actual sender IP.
  // This identifies which Patient Node sent the call.
  // ----------------------------------------------------------

  String senderIP =
    client.remoteIP().toString();


  String req =
    client.readStringUntil(
      '\r'
    );


  client.flush();


  String response =
    "OK";


  // ==========================================================
  // STATUS
  // ==========================================================

  if (
    req.indexOf(
      "/status"
    ) >= 0
  ) {

    if (
      nurseState ==
      AVAILABLE
    ) {

      response =
        "AVAILABLE";
    }

    else if (
      nurseState ==
      OFFLINE
    ) {

      response =
        "OFFLINE";
    }

    else if (
      nurseState ==
      ALERT_RECEIVED
    ) {

      response =
        "ALERT";
    }

    else {

      response =
        "ATTENDING";
    }
  }


  // ==========================================================
  // CALL
  // ==========================================================

  else if (
    req.indexOf(
      "/call"
    ) >= 0
  ) {

    handleCall(
      req,
      senderIP
    );
  }


  // ==========================================================
  // ASSIGNMENT
  // ==========================================================

  else if (req.indexOf("/escalate") >= 0) {
    handleEscalate(req, senderIP);
  }
  else if (req.indexOf("/assigned") >= 0) {
    handleAssigned(req, senderIP);
  }


  // ==========================================================
  // HTTP RESPONSE
  // ==========================================================

  client.println(
    "HTTP/1.1 200 OK"
  );

  client.println(
    "Content-Type: text/plain"
  );

  client.println();

  client.println(
    response
  );

  client.stop();
}


// ============================================================
// BUTTONS
// ============================================================

void handleButtons() {

  static unsigned long lastButton = 0;
  static bool prevAvail = false, prevAccept = false, prevAck = false;
  bool av = digitalRead(AVAIL_BUTTON) == LOW;
  bool ac = digitalRead(ACCEPT_BUTTON) == LOW;
  bool ak = digitalRead(ACK_BUTTON) == LOW;
  bool avPress = av && !prevAvail;
  bool acPress = ac && !prevAccept;
  bool akPress = ak && !prevAck;
  prevAvail = av; prevAccept = ac; prevAck = ak;


  if (
    millis() -
    lastButton <
    250
  )
    return;


  // ==========================================================
  // AVAILABILITY BUTTON
  // ==========================================================

  if (
    avPress
  ) {

    lastButton =
      millis();


    // --------------------------------------------------------
    // OFFLINE -> AVAILABLE
    // --------------------------------------------------------

    if (
      nurseState ==
      OFFLINE
    ) {

      nurseState =
        AVAILABLE;


      Serial.println(
        "Nurse is now AVAILABLE"
      );
    }


    // --------------------------------------------------------
    // AVAILABLE -> OFFLINE
    // --------------------------------------------------------

    else if (
      nurseState ==
      AVAILABLE
    ) {

      nurseState =
        OFFLINE;


      Serial.println(
        "Nurse is now OFFLINE"
      );
    }


    // --------------------------------------------------------
    // ATTENDING -> NEXT PENDING CALL
    // --------------------------------------------------------

    else if (
      nurseState ==
      ATTENDING
    ) {

      if (
        popHighestPending()
      ) {

        nurseState =
          ALERT_RECEIVED;


        showStatus();


        alertSound(
          escalatedCall
        );
      }

      else {

        nurseState =
          AVAILABLE;


        Serial.println(
          "No pending calls - Nurse AVAILABLE"
        );
      }
    }


    showStatus();
  }


  // ==========================================================
  // ACCEPT BUTTON
  // ==========================================================

  if (
    acPress &&
    nurseState ==
    ALERT_RECEIVED
  ) {

    lastButton =
      millis();


    // --------------------------------------------------------
    // Send ACCEPT to the exact Patient Node
    // --------------------------------------------------------

    String path =
      "/accept?id=" + String(currentCallId) +
      "&nurse=" +
      String(NURSE_ID) +

      "&bed=" +
      currentBed;


    Serial.println();

    Serial.println(
      "ACCEPT button pressed"
    );


    int code =
      sendToPatient(
        path
      );


    // --------------------------------------------------------
    // DO NOT immediately become ATTENDING.
    //
    // Patient will send /assigned confirmation.
    // --------------------------------------------------------

    if (code == 200 && lastPatientReply == "ACCEPTED") {

      message(
        "ACCEPT SENT",
        "Waiting...",
        "Patient confirm"
      );


      delay(
        400
      );


      // Patient confirmed first acceptance.
      nurseState = ATTENDING;
      showStatus();
    }

    else {

      message(
        "ACCEPT FAILED",
        "Check WiFi"
      );


      delay(
        700
      );


      showStatus();
    }
  }


  // ==========================================================
  // ACK BUTTON
  // ==========================================================

  if (
    akPress &&
    nurseState ==
    ATTENDING
  ) {

    lastButton =
      millis();


    String path =
      "/ack?id=" + String(currentCallId) +
      "&nurse=" +
      String(NURSE_ID) +

      "&bed=" +
      currentBed;


    Serial.println();

    Serial.println(
      "ACK button pressed"
    );


    int code =
      sendToPatient(
        path
      );


    if (code == 200 && lastPatientReply == "COMPLETED") {

      Serial.println(
        "ACK sent - Patient reached"
      );


      // ------------------------------------------------------
      // Current call complete.
      // Load next pending call.
      // ------------------------------------------------------

      if (
        popHighestPending()
      ) {

        nurseState =
          ALERT_RECEIVED;


        showStatus();


        alertSound(
          escalatedCall
        );
      }

      else {

        nurseState =
          AVAILABLE;


        showStatus();
      }
    }

    else {

      message(
        "ACK FAILED",
        "Check WiFi"
      );


      delay(
        700
      );


      showStatus();
    }
  }
}


// ============================================================
// WIFI
// ============================================================

void connectWiFi() {

  message(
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
      "Nurse ID: "
    );

    Serial.println(
      NURSE_ID
    );

    Serial.print(
      "Nurse Zone: "
    );

    Serial.println(
      NURSE_ZONE
    );

    Serial.print(
      "Nurse IP: "
    );

    Serial.println(
      WiFi.localIP()
    );

    Serial.println(
      "Multi-Patient Mode: ENABLED"
    );

    Serial.println(
      "================================"
    );


    message(
      "WiFi Connected",
      WiFi.localIP().toString(),
      "Nurse:" +
      String(NURSE_ID),
      "Zone:" +
      String(NURSE_ZONE)
    );


    delay(
      1000
    );
  }


  else {

    Serial.println(
      "WiFi connection FAILED"
    );


    message(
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
    AVAIL_BUTTON,
    INPUT_PULLUP
  );

  pinMode(
    ACCEPT_BUTTON,
    INPUT_PULLUP
  );

  pinMode(
    ACK_BUTTON,
    INPUT_PULLUP
  );


  // ----------------------------------------------------------
  // OUTPUTS
  // ----------------------------------------------------------

  pinMode(
    RED_LED,
    OUTPUT
  );

  pinMode(
    YELLOW_LED,
    OUTPUT
  );

  pinMode(
    GREEN_LED,
    OUTPUT
  );

  pinMode(
    BUZZER,
    OUTPUT
  );


  digitalWrite(
    RED_LED,
    LOW
  );

  digitalWrite(
    YELLOW_LED,
    LOW
  );

  digitalWrite(
    GREEN_LED,
    LOW
  );

  digitalWrite(
    BUZZER,
    LOW
  );


  // ----------------------------------------------------------
  // I2C
  // ----------------------------------------------------------

  Wire.begin(
    21,
    22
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
  // QUEUE
  // ----------------------------------------------------------

  clearQueue();


  // ----------------------------------------------------------
  // WIFI
  // ----------------------------------------------------------

  connectWiFi();


  // ----------------------------------------------------------
  // SERVER
  // ----------------------------------------------------------

  server.begin();


  // ----------------------------------------------------------
  // INITIAL STATUS
  // ----------------------------------------------------------

  showStatus();


  Serial.println();

  Serial.println(
    "========================================"
  );

  Serial.println(
    "NURSE NODE V6 READY"
  );

  Serial.println(
    "========================================"
  );

  Serial.print(
    "Nurse ID: "
  );

  Serial.println(
    NURSE_ID
  );

  Serial.print(
    "Nurse Zone: "
  );

  Serial.println(
    NURSE_ZONE
  );

  Serial.println(
    "Availability: GPIO 15"
  );

  Serial.println(
    "ACCEPT: GPIO 5"
  );

  Serial.println(
    "ACK: GPIO 23"
  );

  Serial.println(
    "Patient 1: 172.20.10.9"
  );

  Serial.println(
    "Patient 2: 172.20.10.2"
  );

  Serial.println(
    "Multi-Patient: ENABLED"
  );

  Serial.println(
    "========================================"
  );
}


// ============================================================
// LOOP
// ============================================================

void loop() {

  handleRequest();

  handleButtons();
}