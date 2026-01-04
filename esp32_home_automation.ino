
#include <WiFi.h>
#include <WiFiManager.h>
#include <FirebaseESP32.h>
#include <LiquidCrystal_I2C.h>
#include <Keypad.h>

// Firebase configuration
#define FIREBASE_HOST "home-automation-43b96-default-rtdb.europe-west1.firebasedatabase.app"
#define FIREBASE_AUTH "AIzaSyDyA3WwxWCr9OyU8A-e7ZwEoKLqVd4vEFE"

// Pin Definitions
#define PIR_PIN 13
#define GAS_PIN 34
#define LDR_PIN 35
#define DOOR_PIN 27
#define BUZZER_PIN 26
#define WHITE_LED 25
#define GREEN_LED 14
#define RED_LED 12
#define YELLOW_LED 33

// LCD Configuration
LiquidCrystal_I2C lcd(0x27, 16, 2);

// Keypad Configuration
const byte ROWS = 4;
const byte COLS = 4;
char keys[ROWS][COLS] = {
  {'1', '2', '3', 'A'},
  {'4', '5', '6', 'B'},
  {'7', '8', '9', 'C'},
  {'*', '0', '#', 'D'}
};
byte rowPins[ROWS] = {16, 17, 18, 19}; // R1, R2, R3, R4
byte colPins[COLS] = {23, 5, 4, 15};    // C1, C2, C3, C4
Keypad keypad = Keypad(makeKeymap(keys), rowPins, colPins, ROWS, COLS);

// Firebase objects
FirebaseData firebaseData;
FirebaseConfig firebaseConfig;
FirebaseAuth firebaseAuth;

// WiFiManager object
WiFiManager wifiManager;

// Global variables
String systemPassword = "1234"; // Default password (will be updated from Firebase on first check)
bool isArmed = false;
bool alarmTriggered = false;
String inputPassword = "";
unsigned long lastSensorUpdate = 0;
const unsigned long SENSOR_INTERVAL = 500; // Check sensors every 500ms
int wrongPasswordAttempts = 0; // Track wrong password attempts
const int MAX_WRONG_ATTEMPTS = 3; // Trigger alarm after 3 wrong attempts

// Current sensor readings
bool motionDetected = false;
int gasValue = 0;
int lightPercentage = 0;
bool doorOpen = false;

// Previous sensor readings (to detect changes)
bool prevMotionDetected = false;
int prevGasValue = -1;
int prevLightPercentage = -1;
bool prevDoorOpen = false;

void setup() {
  Serial.begin(115200);

  // Initialize pins
  pinMode(PIR_PIN, INPUT);
  pinMode(GAS_PIN, INPUT);
  pinMode(LDR_PIN, INPUT);
  pinMode(DOOR_PIN, INPUT_PULLUP);
  pinMode(BUZZER_PIN, OUTPUT);
  pinMode(WHITE_LED, OUTPUT);
  pinMode(GREEN_LED, OUTPUT);
  pinMode(RED_LED, OUTPUT);
  pinMode(YELLOW_LED, OUTPUT);

  // Turn off all outputs initially
  digitalWrite(BUZZER_PIN, LOW);
  digitalWrite(WHITE_LED, LOW);
  digitalWrite(GREEN_LED, LOW);
  digitalWrite(RED_LED, LOW);
  digitalWrite(YELLOW_LED, LOW);

  // Initialize LCD
  lcd.init();
  lcd.backlight();
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("System Starting");
  delay(1000);

  // Setup WiFi using WiFiManager
  setupWiFiManager();

  // Initialize Firebase
  firebaseConfig.host = FIREBASE_HOST;
  firebaseConfig.signer.tokens.legacy_token = FIREBASE_AUTH;

  Firebase.begin(&firebaseConfig, &firebaseAuth);
  Firebase.reconnectWiFi(true);

  // Set up Firebase stream for alarm status
  if (!Firebase.beginStream(firebaseData, "/security/alarm")) {
    Serial.println("Stream begin error: " + firebaseData.errorReason());
  }

  // Fetch password from Firebase once at startup
  Serial.println("Fetching initial password from Firebase...");
  if (Firebase.getString(firebaseData, "/security/password/value")) {
    String firebasePassword = firebaseData.stringData();
    if (firebasePassword.length() >= 4 && firebasePassword.length() <= 8) {
      systemPassword = firebasePassword;
      Serial.println("Initial password loaded from Firebase");
    }
  } else {
    Serial.println("Using default password: 1234");
  }

  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("System Ready");
  delay(2000);
  updateLCDStatus();
}

void loop() {
  unsigned long currentMillis = millis();

  // Check WiFi connection
  if (WiFi.status() != WL_CONNECTED) {
    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print("WiFi Lost!");
    lcd.setCursor(0, 1);
    lcd.print("Reconnecting...");
    digitalWrite(RED_LED, HIGH);

    // Try to reconnect
    WiFi.reconnect();
    delay(5000);

    // If still not connected after 5 seconds, restart ESP32
    if (WiFi.status() != WL_CONNECTED) {
      lcd.clear();
      lcd.setCursor(0, 0);
      lcd.print("Restarting...");
      delay(2000);
      ESP.restart();
    }

    digitalWrite(RED_LED, LOW);
    return;
  }

  // Read sensors and update Firebase only on change
  if (currentMillis - lastSensorUpdate >= SENSOR_INTERVAL) {
    lastSensorUpdate = currentMillis;
    readSensors();
    updateFirebaseIfChanged(); // Only update if values changed
    checkAlarmConditions();
  }

  // Check Firebase stream for alarm status updates
  if (!Firebase.readStream(firebaseData)) {
    Serial.println("Stream read error: " + firebaseData.errorReason());
  }

  if (firebaseData.streamAvailable()) {
    if (firebaseData.dataType() == "json") {
      FirebaseJson &json = firebaseData.jsonObject();
      FirebaseJsonData result;

      if (json.get(result, "armed")) {
        bool newArmedState = result.boolValue;
        if (newArmedState != isArmed) {
          isArmed = newArmedState;
          updateLCDStatus();
          updateLEDStatus();

          if (isArmed) {
            beep(2, 200); // Two short beeps when armed
          } else {
            beep(1, 500); // One long beep when disarmed
            alarmTriggered = false;
            digitalWrite(BUZZER_PIN, LOW);
          }
        }
      }
    }
  }

  // Handle keypad input
  char key = keypad.getKey();
  if (key) {
    handleKeypadInput(key);
  }

  delay(50);
}

void readSensors() {
  // Read PIR motion sensor
  motionDetected = digitalRead(PIR_PIN);

  // Read MQ-2 gas sensor (analog value 0-4095)
  int gasRaw = analogRead(GAS_PIN);
  gasValue = map(gasRaw, 0, 4095, 0, 1000); // Map to 0-1000 ppm

  // Read LDR sensor (analog value 0-4095)
  int ldrRaw = analogRead(LDR_PIN);
  lightPercentage = map(ldrRaw, 0, 4095, 0, 100); // Map to 0-100%

  // Read magnetic reed switch (LOW = closed, HIGH = open)
  doorOpen = !digitalRead(DOOR_PIN); // Inverted because of pull-up

  // Update LEDs based on sensor readings
  digitalWrite(WHITE_LED, lightPercentage < 30 ? HIGH : LOW); // White LED on when dark
  digitalWrite(YELLOW_LED, gasValue > 200 ? HIGH : LOW);      // Yellow LED on for gas warning
}

void updateFirebaseIfChanged() {
  bool anyChange = false;

  // Update motion sensor only if changed
  if (motionDetected != prevMotionDetected) {
    FirebaseJson motionJson;
    motionJson.set("detected", motionDetected);
    motionJson.set("timestamp", (int)millis());
    Firebase.setJSON(firebaseData, "/sensors/motion", motionJson);
    prevMotionDetected = motionDetected;
    anyChange = true;
    Serial.println("Motion status changed: " + String(motionDetected ? "DETECTED" : "CLEAR"));
  }

  // Update gas sensor only if changed (with threshold to avoid noise)
  if (abs(gasValue - prevGasValue) > 5) { // Only update if difference > 5 ppm
    FirebaseJson gasJson;
    gasJson.set("ppm", gasValue);
    gasJson.set("timestamp", (int)millis());
    Firebase.setJSON(firebaseData, "/sensors/gas", gasJson);
    prevGasValue = gasValue;
    anyChange = true;
    Serial.println("Gas value changed: " + String(gasValue) + " ppm");
  }

  // Update light sensor only if changed (with threshold to avoid noise)
  if (abs(lightPercentage - prevLightPercentage) > 2) { // Only update if difference > 2%
    FirebaseJson lightJson;
    lightJson.set("percentage", lightPercentage);
    lightJson.set("timestamp", (int)millis());
    Firebase.setJSON(firebaseData, "/sensors/light", lightJson);
    prevLightPercentage = lightPercentage;
    anyChange = true;
    Serial.println("Light value changed: " + String(lightPercentage) + "%");
  }

  // Update door sensor only if changed
  if (doorOpen != prevDoorOpen) {
    FirebaseJson doorJson;
    doorJson.set("open", doorOpen);
    doorJson.set("timestamp", (int)millis());
    Firebase.setJSON(firebaseData, "/sensors/door", doorJson);
    prevDoorOpen = doorOpen;
    anyChange = true;
    Serial.println("Door status changed: " + String(doorOpen ? "OPEN" : "CLOSED"));
  }

  if (anyChange) {
    Serial.println("Firebase updated with new sensor data");
  }
}

void checkAlarmConditions() {
  if (!isArmed || alarmTriggered) {
    return;
  }

  // Check for intrusion conditions
  bool intrusionDetected = false;
  String alertReason = "";

  if (motionDetected) {
    intrusionDetected = true;
    alertReason = "Motion Detected!";
  }

  if (doorOpen) {
    intrusionDetected = true;
    if (alertReason.length() > 0) alertReason += " + ";
    alertReason += "Door Opened!";
  }

  if (gasValue > 300) {
    intrusionDetected = true;
    if (alertReason.length() > 0) alertReason += " + ";
    alertReason += "Gas Alert!";
  }

  if (intrusionDetected) {
    triggerAlarm(alertReason);
  }
}

void triggerAlarm(String reason) {
  alarmTriggered = true;
  digitalWrite(RED_LED, HIGH);
  digitalWrite(BUZZER_PIN, HIGH);

  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("ALARM!");
  lcd.setCursor(0, 1);
  lcd.print(reason.substring(0, 16)); // Display first 16 chars

  Serial.println("ALARM TRIGGERED: " + reason);
}

void handleKeypadInput(char key) {
  if (key == '#') {
    // Submit password - fetch from Firebase only when checking
    if (inputPassword.length() >= 4) {
      // Get latest password from Firebase before verifying
      Serial.println("Fetching password from Firebase...");
      if (Firebase.getString(firebaseData, "/security/password/value")) {
        String firebasePassword = firebaseData.stringData();
        if (firebasePassword.length() >= 4 && firebasePassword.length() <= 8) {
          systemPassword = firebasePassword; // Update cached password
          Serial.println("Password fetched from Firebase");
        }
      }

      // Now verify the entered password
      if (inputPassword == systemPassword) {
        // Correct password - disarm alarm and reset wrong attempts
        wrongPasswordAttempts = 0; // Reset counter on correct password

        lcd.clear();
        lcd.setCursor(0, 0);
        lcd.print("Access Granted");
        digitalWrite(GREEN_LED, HIGH);
        beep(3, 100); // Three short beeps

        if (alarmTriggered) {
          alarmTriggered = false;
          digitalWrite(BUZZER_PIN, LOW);
          digitalWrite(RED_LED, LOW);

          // Disarm the system
          FirebaseJson alarmJson;
          alarmJson.set("armed", false);
          alarmJson.set("timestamp", (int)millis());
          Firebase.setJSON(firebaseData, "/security/alarm", alarmJson);
          isArmed = false;
        }

        delay(1500);
        digitalWrite(GREEN_LED, LOW);
        updateLCDStatus();
      } else {
        // Wrong password
        wrongPasswordAttempts++;

        lcd.clear();
        lcd.setCursor(0, 0);
        lcd.print("Access Denied!");
        lcd.setCursor(0, 1);
        lcd.print("Attempts: ");
        lcd.print(wrongPasswordAttempts);
        lcd.print("/");
        lcd.print(MAX_WRONG_ATTEMPTS);

        digitalWrite(RED_LED, HIGH);
        beep(1, 1000); // One long beep

        Serial.println("Wrong password attempt " + String(wrongPasswordAttempts) + "/" + String(MAX_WRONG_ATTEMPTS));

        // Check if maximum attempts reached
        if (wrongPasswordAttempts >= MAX_WRONG_ATTEMPTS) {
          Serial.println("Maximum wrong attempts reached! Triggering alarm...");
          delay(1000);
          triggerAlarm("Wrong Password!");
          wrongPasswordAttempts = 0; // Reset counter after triggering
        } else {
          delay(1500);
          digitalWrite(RED_LED, LOW);
          updateLCDStatus();
        }
      }
    }
    inputPassword = "";
  } else if (key == '*') {
    // Clear input
    inputPassword = "";
    updateLCDStatus();
  } else if (key >= '0' && key <= '9') {
    // Add digit to password
    if (inputPassword.length() < 8) {
      inputPassword += key;
      lcd.clear();
      lcd.setCursor(0, 0);
      lcd.print("Enter Password:");
      lcd.setCursor(0, 1);
      for (int i = 0; i < inputPassword.length(); i++) {
        lcd.print("*");
      }
    }
  } else if (key == 'A') {
    // Manual arm (requires password first)
    if (inputPassword == systemPassword && inputPassword.length() > 0) {
      FirebaseJson alarmJson;
      alarmJson.set("armed", true);
      alarmJson.set("timestamp", (int)millis());
      Firebase.setJSON(firebaseData, "/security/alarm", alarmJson);
      inputPassword = "";
      lcd.clear();
      lcd.setCursor(0, 0);
      lcd.print("Arming System...");
      delay(1500);
    }
  } else if (key == 'B') {
    // Manual disarm (requires password first)
    if (inputPassword == systemPassword && inputPassword.length() > 0) {
      FirebaseJson alarmJson;
      alarmJson.set("armed", false);
      alarmJson.set("timestamp", (int)millis());
      Firebase.setJSON(firebaseData, "/security/alarm", alarmJson);
      inputPassword = "";
      lcd.clear();
      lcd.setCursor(0, 0);
      lcd.print("Disarming...");
      delay(1500);
    }
  } else if (key == 'D') {
    // Reset WiFi settings (requires password first)
    if (inputPassword == systemPassword && inputPassword.length() > 0) {
      resetWiFiSettings();
    }
  }
}

void updateLCDStatus() {
  if (alarmTriggered) {
    return; // Don't update if alarm is triggered
  }

  lcd.clear();
  lcd.setCursor(0, 0);
  if (isArmed) {
    lcd.print("Status: ARMED");
  } else {
    lcd.print("Status: DISARMED");
  }

  lcd.setCursor(0, 1);
  lcd.print("Gas:");
  lcd.print(gasValue);
  lcd.print(" L:");
  lcd.print(lightPercentage);
  lcd.print("%");
}

void updateLEDStatus() {
  if (isArmed) {
    digitalWrite(GREEN_LED, LOW);
    digitalWrite(RED_LED, HIGH);
  } else {
    digitalWrite(GREEN_LED, HIGH);
    digitalWrite(RED_LED, LOW);
  }
}

void beep(int times, int duration) {
  for (int i = 0; i < times; i++) {
    digitalWrite(BUZZER_PIN, HIGH);
    delay(duration);
    digitalWrite(BUZZER_PIN, LOW);
    if (i < times - 1) {
      delay(duration / 2);
    }
  }
}

void setupWiFiManager() {
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("WiFi Setup");

  // Set custom callback for when entering config mode
  wifiManager.setAPCallback([](WiFiManager *myWiFiManager) {
    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print("Config Portal");
    lcd.setCursor(0, 1);
    lcd.print("ESP32-HomeAuto");

    Serial.println("\n=== WiFi Config Mode ===");
    Serial.println("Connect to WiFi:");
    Serial.println("SSID: ESP32-HomeAuto");
    Serial.println("Then go to: 192.168.4.1");

    // Blink yellow LED to indicate config mode
    for (int i = 0; i < 5; i++) {
      digitalWrite(YELLOW_LED, HIGH);
      delay(200);
      digitalWrite(YELLOW_LED, LOW);
      delay(200);
    }
  });

  // Set custom callback for when connected to WiFi
  wifiManager.setSaveConfigCallback([]() {
    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print("WiFi Saved!");
    digitalWrite(GREEN_LED, HIGH);
    delay(1000);
    digitalWrite(GREEN_LED, LOW);
  });

  // Customize portal
  wifiManager.setConfigPortalTimeout(180); // 3 minutes timeout
  wifiManager.setConnectTimeout(20); // 20 seconds to connect to WiFi

  // Set custom AP name and no password (open network for easy config)
  lcd.setCursor(0, 1);
  lcd.print("Starting...");

  // Try to connect to saved WiFi or start config portal
  if (!wifiManager.autoConnect("ESP32-HomeAuto")) {
    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print("WiFi Failed!");
    lcd.setCursor(0, 1);
    lcd.print("Restarting...");
    digitalWrite(RED_LED, HIGH);
    delay(3000);
    // Restart ESP32
    ESP.restart();
  }

  // Connected successfully
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("WiFi Connected!");
  lcd.setCursor(0, 1);
  String ip = WiFi.localIP().toString();
  if (ip.length() > 16) {
    ip = ip.substring(0, 16);
  }
  lcd.print(ip);

  digitalWrite(GREEN_LED, HIGH);
  Serial.println("\n=== WiFi Connected ===");
  Serial.println("IP Address: " + WiFi.localIP().toString());
  Serial.println("Signal Strength: " + String(WiFi.RSSI()) + " dBm");

  delay(3000);
  digitalWrite(GREEN_LED, LOW);
}

// Function to reset WiFi settings (call from keypad if needed)
void resetWiFiSettings() {
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("Resetting WiFi");
  lcd.setCursor(0, 1);
  lcd.print("Please wait...");

  wifiManager.resetSettings();

  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("WiFi Reset!");
  lcd.setCursor(0, 1);
  lcd.print("Restarting...");

  beep(3, 200);
  delay(2000);
  ESP.restart();
}
