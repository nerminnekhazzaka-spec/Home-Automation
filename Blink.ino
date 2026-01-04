
#include <WiFi.h>
#include <WiFiManager.h>
#include <FirebaseESP32.h>
#include <LiquidCrystal_I2C.h>
#include <Keypad.h>

// Firebase configuration
#define FIREBASE_HOST "home-automation-43b96-default-rtdb.europe-west1.firebasedatabase.app"
#define FIREBASE_AUTH "AIzaSyDyA3WwxWCr9OyU8A-e7ZwEoKLqVd4vEFE"

// Pin Definitions
#define PIR_PIN 26
#define GAS_PIN 34
#define LDR_PIN 35
#define DOOR_PIN 27
#define BUZZER_PIN 13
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
unsigned long lastPasswordFetch = 0;
const unsigned long PASSWORD_FETCH_INTERVAL = 60000; // Fetch password from Firebase every 60 seconds
unsigned long lastArmedStatePoll = 0;
const unsigned long ARMED_STATE_POLL_INTERVAL = 3000; // Poll armed state every 3 seconds
unsigned long wifiReconnectStart = 0;
bool wifiReconnecting = false;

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

// Failed password attempt tracking
int failedPasswordAttempts = 0;
const int MAX_PASSWORD_ATTEMPTS = 3;
bool systemLocked = false;
unsigned long lockoutStartTime = 0;
const unsigned long LOCKOUT_DURATION = 30000; // 30 seconds lockout

void setup() {
  Serial.begin(115200);
  delay(100); // Give Serial time to initialize
  while(Serial.available()) Serial.read(); // Clear any boot garbage
  Serial.println("\n\n=== System Starting ===");

  // Initialize pins first (before any other operations)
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

  // Initialize LCD with proper timing
  delay(500); // Wait for LCD to power up
  lcd.init();
  delay(100); // Wait after init
  lcd.backlight();
  lcd.clear();
  delay(50); // Wait after clear
  lcd.setCursor(0, 0);
  lcd.print("System Starting");
  delay(1000);

  // Configure keypad for better responsiveness
  keypad.setDebounceTime(5);   // Reduce debounce time to 5ms for faster response
  keypad.setHoldTime(500);     // Set hold time to 500ms

  // Setup WiFi using WiFiManager
  setupWiFiManager();

  // Initialize Firebase
  Serial.println("Initializing Firebase...");
  firebaseConfig.host = FIREBASE_HOST;
  firebaseConfig.signer.tokens.legacy_token = FIREBASE_AUTH;

  Firebase.begin(&firebaseConfig, &firebaseAuth);
  Firebase.reconnectWiFi(true);

  // Set buffer size for Firebase operations
  firebaseData.setBSSLBufferSize(2048, 2048);
  firebaseData.setResponseSize(2048);

  // Fetch initial armed state from Firebase with timeout protection
  Serial.println("Fetching initial armed state from Firebase...");
  lcd.setCursor(0, 1);
  lcd.print("Loading state...");

  if (Firebase.getBool(firebaseData, "/security/alarm/armed")) {
    isArmed = firebaseData.boolData();
    Serial.println("Initial armed state: " + String(isArmed ? "ARMED" : "DISARMED"));
  } else {
    Serial.println("Failed to get armed state: " + firebaseData.errorReason());
    Serial.println("Defaulting to DISARMED");
    isArmed = false;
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
    Serial.println("Failed to get password: " + firebaseData.errorReason());
    Serial.println("Using default password: 1234");
  }

  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("System Ready");

  // Final confirmation that setup completed
  Serial.println("\n=== Setup Complete ===");
  Serial.println("System is now running...");
  Serial.println("Armed state: " + String(isArmed ? "ARMED" : "DISARMED"));
  Serial.println("======================\n");

  // Test buzzer on startup
  beep(1, 150);

  delay(2000);

  // Read sensors once before displaying on LCD
  readSensors();
  updateLCDStatus();
  updateLEDStatus(); // Set LED status based on armed state

  Serial.println("Entering main loop...");
}

void loop() {
  unsigned long currentMillis = millis();

  // Check if lockout period has expired
  if (systemLocked && (currentMillis - lockoutStartTime >= LOCKOUT_DURATION)) {
    systemLocked = false;
    failedPasswordAttempts = 0;
    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print("System Unlocked");
    beep(2, 100);
    delay(1000);
    updateLCDStatus();
    Serial.println("Lockout period expired. System unlocked.");
  }

  // Check WiFi connection with non-blocking reconnect
  if (WiFi.status() != WL_CONNECTED) {
    if (!wifiReconnecting) {
      // Start WiFi reconnection
      lcd.clear();
      lcd.setCursor(0, 0);
      lcd.print("WiFi Lost!");
      lcd.setCursor(0, 1);
      lcd.print("Reconnecting...");
      digitalWrite(RED_LED, HIGH);
      WiFi.reconnect();
      wifiReconnecting = true;
      wifiReconnectStart = currentMillis;
    } else if (currentMillis - wifiReconnectStart >= 10000) {
      // After 10 seconds of failed reconnection, restart ESP32
      lcd.clear();
      lcd.setCursor(0, 0);
      lcd.print("WiFi Failed!");
      lcd.setCursor(0, 1);
      lcd.print("Restarting...");
      delay(2000);
      ESP.restart();
    }
    // Continue loop to allow keypad to work during WiFi reconnection
    // but skip Firebase operations
  } else {
    // WiFi is connected
    if (wifiReconnecting) {
      // WiFi just reconnected
      wifiReconnecting = false;
      digitalWrite(RED_LED, LOW);
      lcd.clear();
      lcd.setCursor(0, 0);
      lcd.print("WiFi Restored!");
      delay(1000);
      updateLCDStatus();
    }
  }

  // Only perform Firebase operations if WiFi is connected
  if (WiFi.status() == WL_CONNECTED && !wifiReconnecting) {
    // Periodically fetch password from Firebase in background
    if (currentMillis - lastPasswordFetch >= PASSWORD_FETCH_INTERVAL) {
      lastPasswordFetch = currentMillis;
      if (Firebase.getString(firebaseData, "/security/password/value")) {
        String firebasePassword = firebaseData.stringData();
        if (firebasePassword.length() >= 4 && firebasePassword.length() <= 8) {
          systemPassword = firebasePassword;
          Serial.println("Password refreshed from Firebase");
        }
      }
    }

    // Poll armed state every 3 seconds
    if (currentMillis - lastArmedStatePoll >= ARMED_STATE_POLL_INTERVAL) {
      lastArmedStatePoll = currentMillis;
      if (Firebase.getBool(firebaseData, "/security/alarm/armed")) {
        bool newArmedState = firebaseData.boolData();
        if (newArmedState != isArmed) {
          isArmed = newArmedState;
          Serial.println("Armed state changed: " + String(isArmed ? "ARMED" : "DISARMED"));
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

  // Read sensors and update Firebase only on change (runs even without WiFi for local operation)
  if (currentMillis - lastSensorUpdate >= SENSOR_INTERVAL) {
    lastSensorUpdate = currentMillis;
    readSensors();
    if (WiFi.status() == WL_CONNECTED && !wifiReconnecting) {
      updateFirebaseIfChanged(); // Only update Firebase if WiFi connected
    }
    // Only update LCD if not reconnecting WiFi (to avoid overwriting WiFi status messages)
    if (!wifiReconnecting) {
      updateLCDStatus(); // Update LCD with new sensor values
    }
    checkAlarmConditions();
  }

  // Handle keypad input
  char key = keypad.getKey();
  if (key) {
    handleKeypadInput(key);
  }

  // No delay needed - loop runs as fast as possible for best keypad response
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

  // Read magnetic reed switch (LOW = closed/magnet near, HIGH = open/magnet away)
  doorOpen = digitalRead(DOOR_PIN); // HIGH when door is open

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
  }

  // Update gas sensor only if changed (with threshold to avoid noise)
  if (abs(gasValue - prevGasValue) > 5) { // Only update if difference > 5 ppm
    FirebaseJson gasJson;
    gasJson.set("ppm", gasValue);
    gasJson.set("timestamp", (int)millis());
    Firebase.setJSON(firebaseData, "/sensors/gas", gasJson);
    prevGasValue = gasValue;
    anyChange = true;
  }

  // Update light sensor only if changed (with threshold to avoid noise)
  if (abs(lightPercentage - prevLightPercentage) > 2) { // Only update if difference > 2%
    FirebaseJson lightJson;
    lightJson.set("percentage", lightPercentage);
    lightJson.set("timestamp", (int)millis());
    Firebase.setJSON(firebaseData, "/sensors/light", lightJson);
    prevLightPercentage = lightPercentage;
    anyChange = true;
  }

  // Update door sensor only if changed
  if (doorOpen != prevDoorOpen) {
    FirebaseJson doorJson;
    doorJson.set("open", doorOpen);
    doorJson.set("timestamp", (int)millis());
    Firebase.setJSON(firebaseData, "/sensors/door", doorJson);
    prevDoorOpen = doorOpen;
    anyChange = true;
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
  // Check if system is locked
  if (systemLocked) {
    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print("System Locked!");
    lcd.setCursor(0, 1);
    int remainingSeconds = (LOCKOUT_DURATION - (millis() - lockoutStartTime)) / 1000;
    lcd.print("Wait ");
    lcd.print(remainingSeconds);
    lcd.print("s");
    beep(1, 100);
    delay(2000);
    updateLCDStatus();
    return; // Ignore all keypad input while locked
  }

  if (key == '#') {
    // Submit password - use cached password (refreshed periodically in loop)
    if (inputPassword.length() >= 4) {
      // Verify the entered password against cached password
      if (inputPassword == systemPassword) {
        // Correct password - reset failed attempts and disarm alarm
        failedPasswordAttempts = 0;

        lcd.clear();
        lcd.setCursor(0, 0);
        lcd.print("Access Granted");
        digitalWrite(GREEN_LED, HIGH);
        beep(3, 100); // Three short beeps

        if (alarmTriggered) {
          alarmTriggered = false;
          digitalWrite(BUZZER_PIN, LOW);
          digitalWrite(RED_LED, LOW);

          // Disarm the system (only if WiFi is connected)
          if (WiFi.status() == WL_CONNECTED) {
            FirebaseJson alarmJson;
            alarmJson.set("armed", false);
            alarmJson.set("timestamp", (int)millis());
            Firebase.setJSON(firebaseData, "/security/alarm", alarmJson);
          }
          isArmed = false;
        }

        delay(1000);
        updateLCDStatus();
        updateLEDStatus(); // Update LED status to reflect current armed state
      } else {
        // Wrong password - increment failed attempts
        failedPasswordAttempts++;

        lcd.clear();
        lcd.setCursor(0, 0);
        lcd.print("Access Denied!");
        lcd.setCursor(0, 1);
        lcd.print("Attempt ");
        lcd.print(failedPasswordAttempts);
        lcd.print("/");
        lcd.print(MAX_PASSWORD_ATTEMPTS);

        digitalWrite(RED_LED, HIGH);
        beep(1, 500); // One shorter beep

        Serial.println("Failed password attempt " + String(failedPasswordAttempts) + "/" + String(MAX_PASSWORD_ATTEMPTS));

        // Check if max attempts reached
        if (failedPasswordAttempts >= MAX_PASSWORD_ATTEMPTS) {
          systemLocked = true;
          lockoutStartTime = millis();

          lcd.clear();
          lcd.setCursor(0, 0);
          lcd.print("LOCKED OUT!");
          lcd.setCursor(0, 1);
          lcd.print("Wait 30 seconds");

          // Sound alarm for lockout
          for (int i = 0; i < 5; i++) {
            digitalWrite(BUZZER_PIN, HIGH);
            digitalWrite(RED_LED, HIGH);
            delay(200);
            digitalWrite(BUZZER_PIN, LOW);
            digitalWrite(RED_LED, LOW);
            delay(200);
          }

          digitalWrite(RED_LED, HIGH);
          Serial.println("SYSTEM LOCKED! Too many failed attempts.");

          // Log to Firebase if connected
          if (WiFi.status() == WL_CONNECTED) {
            FirebaseJson lockoutJson;
            lockoutJson.set("locked", true);
            lockoutJson.set("timestamp", (int)millis());
            Firebase.setJSON(firebaseData, "/security/lockout", lockoutJson);
          }
        } else {
          delay(1000);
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
      // Update Firebase only if WiFi is connected
      if (WiFi.status() == WL_CONNECTED) {
        FirebaseJson alarmJson;
        alarmJson.set("armed", true);
        alarmJson.set("timestamp", (int)millis());
        Firebase.setJSON(firebaseData, "/security/alarm", alarmJson);
      }
      inputPassword = "";

      // Update local state immediately
      isArmed = true;

      lcd.clear();
      lcd.setCursor(0, 0);
      lcd.print("Arming System...");
      beep(2, 150); // Two short beeps
      delay(800);

      updateLCDStatus();
      updateLEDStatus();
    }
  } else if (key == 'B') {
    // Manual disarm (requires password first)
    if (inputPassword == systemPassword && inputPassword.length() > 0) {
      // Update Firebase only if WiFi is connected
      if (WiFi.status() == WL_CONNECTED) {
        FirebaseJson alarmJson;
        alarmJson.set("armed", false);
        alarmJson.set("timestamp", (int)millis());
        Firebase.setJSON(firebaseData, "/security/alarm", alarmJson);
      }
      inputPassword = "";

      // Update local state immediately
      isArmed = false;
      alarmTriggered = false;
      digitalWrite(BUZZER_PIN, LOW);

      lcd.clear();
      lcd.setCursor(0, 0);
      lcd.print("Disarming...");
      beep(1, 300); // One shorter beep
      delay(800);

      updateLCDStatus();
      updateLEDStatus();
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

  if (inputPassword.length() > 0) {
    return; // Don't update if user is entering password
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
  // Don't change LED status if alarm is actively triggered
  if (alarmTriggered) {
    return;
  }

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

  // Disable debug output to prevent serial spam
  wifiManager.setDebugOutput(false);

  // Set custom callback for when entering config mode
  wifiManager.setAPCallback([](WiFiManager *myWiFiManager) {
    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print("ESP32-HomeAuto");
    lcd.setCursor(0, 1);
    lcd.print("192.168.4.1");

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
  wifiManager.setConnectTimeout(30); // 30 seconds to connect to WiFi
  wifiManager.setConnectRetries(3); // Limit connection retries to 3 attempts

  // Set custom AP name and no password (open network for easy config)
  lcd.setCursor(0, 1);
  lcd.print("Starting...");

  // Try to connect to saved WiFi or start config portal
  Serial.println("\nAttempting WiFi connection...");
  if (!wifiManager.autoConnect("ESP32-HomeAuto")) {
    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print("WiFi Failed!");
    lcd.setCursor(0, 1);
    lcd.print("Restarting...");
    digitalWrite(RED_LED, HIGH);
    Serial.println("WiFi connection failed after retries. Restarting ESP32...");
    delay(3000);
    // Restart ESP32
    ESP.restart();
  }
  Serial.println("\n=== WiFi Connection Successful ===");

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
