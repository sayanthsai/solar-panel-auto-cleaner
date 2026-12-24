#include <WiFi.h>
#include <ESPAsyncWebServer.h>
#include <HTTPClient.h>

/* ------------ WIFI ------------ */
const char* ssid = "YOUR_WIFI_NAME";
const char* password = "YOUR_WIFI_PASSWORD";

/* ------------ SERVER UPLOAD ------------ */
String apiKeyValue = "YOUR_API_KEY";
String sensorName = "ESP32 Solar Panel Cleaner";
String sensorLocation = "YOUR_LOCATION";
const char* serverName = "http://YOUR_SERVER/post-esp-data.php";
unsigned long lastUploadTime = 0;
const unsigned long uploadInterval = 3000; // Upload every 3 seconds
unsigned long cleaningStartTime = 0;
unsigned long totalCleaningTime = 0; // in seconds

/* ------------ PINS ------------ */
#define VOLTAGE_PIN 35
#define LDR_PIN     33

// SINGLE WIPER - DUAL MOTOR GANTRY SYSTEM
#define MOTOR1_IN1 19  // Left side motor
#define MOTOR1_IN2 18
#define MOTOR2_IN1 17  // Right side motor
#define MOTOR2_IN2 16

// Water Pump Relay
#define RELAY_PIN 14

// Limit Switches
#define LIMIT_SWITCH_TOP    27  // Top position (Home)
#define LIMIT_SWITCH_BOTTOM 26  // Bottom position

/* ------------ THRESHOLDS ------------ */
#define DIRTY_VOLTAGE_THRESHOLD  8.0   // Below this = might be dirty
#define DIRTY_LIGHT_THRESHOLD    70    // Above this = enough light to clean
#define NIGHT_LIGHT_THRESHOLD    30    // Below this = night mode

#define PUMP_TIME           5000   // Pump runs for 5 seconds
#define BOTTOM_PAUSE_TIME   4000   // Wait 4 seconds at bottom
#define CYCLE_PAUSE_TIME    20000  // Wait 20 seconds after all cycles
#define CHECK_INTERVAL      5000   // Check conditions every 5 seconds
#define CLEANING_CYCLES     3      // Clean 3 times total

#define DEBOUNCE_TIME       20     // Debounce time in milliseconds

/* ------------ ADC ------------ */
const float ADC_MAX = 4095.0;
const float REF_VOLTAGE = 3.3;
const float VOLTAGE_DIVIDER_RATIO = 5.0;

/* ------------ DEBOUNCE VARIABLES ------------ */
struct SwitchDebounce {
  bool rawState;           // Current raw reading
  bool stableState;        // Debounced stable state
  unsigned long lastChangeTime;
  bool wasPressed;         // Track if it was pressed before
};

SwitchDebounce topSwitch = {false, false, 0, false};
SwitchDebounce bottomSwitch = {false, false, 0, false};

/* ------------ STATE ------------ */
AsyncWebServer server(80);

enum State {
  IDLE,
  HOMING,
  WAITING_TO_CHECK,
  SPRAYING_BEFORE_CLEAN,
  MOVING_DOWN,
  PAUSE_AT_BOTTOM,
  MOVING_UP,
  PAUSE_AFTER_CYCLES,
  NIGHT_MODE
};

State state = IDLE;
unsigned long stateTimer = 0;

bool isHomed = false;
bool pumpActive = false;
int currentCycle = 0;

String systemStatus = "Initializing";
String motor1Status = "Stopped";
String motor2Status = "Stopped";
String pumpStatus = "Off";

/* ------------ SERVER UPLOAD FUNCTION (NON-BLOCKING) ------------ */

void uploadDataToServer() {
  // ⚠️ CRITICAL: DO NOT UPLOAD DURING CRITICAL STATES
  // HTTP requests are BLOCKING and will prevent limit switch reading!
  if (state == HOMING || state == MOVING_DOWN || state == MOVING_UP) {
    // Skip upload during motor movement - switches need constant monitoring
    return;
  }
  
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("[SERVER] WiFi not connected - skipping upload");
    return;
  }

  float voltage = getPanelVoltage();
  int lightIntensity = getLightPercentage();
  
  // Calculate cleaning time
  unsigned long currentCleaningTime = totalCleaningTime;
  if (state == SPRAYING_BEFORE_CLEAN || state == MOVING_DOWN || 
      state == PAUSE_AT_BOTTOM || state == MOVING_UP) {
    // Currently cleaning - add elapsed time since cleaning started
    currentCleaningTime += (millis() - cleaningStartTime) / 1000;
  }

  HTTPClient http;
  http.begin(serverName);
  http.addHeader("Content-Type", "application/x-www-form-urlencoded");
  
  String httpRequestData = "api_key=" + apiKeyValue +
                          "&sensor=" + sensorName +
                          "&location=" + sensorLocation +
                          "&value1=" + String(voltage, 2) +           // Voltage
                          "&value2=" + systemStatus +                  // Cleaning Status
                          "&value3=" + String(lightIntensity) +        // Light Intensity
                          "&value4=" + String(currentCleaningTime);    // Cleaning Time (seconds)
  
  Serial.println("\n[SERVER] Uploading data...");
  Serial.print("[SERVER] Data: ");
  Serial.println(httpRequestData);
  
  int httpResponseCode = http.POST(httpRequestData);
  
  Serial.print("[SERVER] Response code: ");
  Serial.println(httpResponseCode);
  
  if (httpResponseCode > 0) {
    String response = http.getString();
    Serial.print("[SERVER] Response: ");
    Serial.println(response);
  } else {
    Serial.print("[SERVER] Error: ");
    Serial.println(http.errorToString(httpResponseCode));
  }
  
  http.end();
}

/* ------------ DEBOUNCED SWITCH FUNCTIONS ------------ */

bool readDebouncedSwitch(int pin, SwitchDebounce &sw) {
  // Read current state - LOW = PRESSED (with pullup)
  bool reading = digitalRead(pin) == LOW;
  
  // Check if state has changed from last raw reading
  if (reading != sw.rawState) {
    // State change detected - reset timer
    sw.lastChangeTime = millis();
    sw.rawState = reading;
  }
  
  // If state has been stable for debounce time, update stable state
  if ((millis() - sw.lastChangeTime) >= DEBOUNCE_TIME) {
    if (sw.rawState != sw.stableState) {
      sw.stableState = sw.rawState;
      
      // Log state changes (only on press, not release)
      if (sw.stableState && !sw.wasPressed) {
        if (pin == LIMIT_SWITCH_TOP) {
          Serial.println("[SWITCH] TOP switch PRESSED");
        } else {
          Serial.println("[SWITCH] BOTTOM switch PRESSED");
        }
        sw.wasPressed = true;
      } else if (!sw.stableState) {
        if (pin == LIMIT_SWITCH_TOP) {
          Serial.println("[SWITCH] TOP switch RELEASED");
        } else {
          Serial.println("[SWITCH] BOTTOM switch RELEASED");
        }
        sw.wasPressed = false;
      }
    }
  }
  
  return sw.stableState;
}

// EMERGENCY: Read switch immediately without debounce for safety stops
bool readSwitchImmediate(int pin) {
  return digitalRead(pin) == LOW;
}

/* ------------ SENSOR FUNCTIONS ------------ */

float getPanelVoltage() {
  int adc = analogRead(VOLTAGE_PIN);
  float voltage = ((adc / ADC_MAX) * REF_VOLTAGE) * VOLTAGE_DIVIDER_RATIO;
  return voltage;
}

int getLightPercentage() {
  int adc = analogRead(LDR_PIN);
  // Higher ADC = Darker, Lower ADC = Brighter
  int percent = map(adc, 0, 4095, 100, 0);
  percent = constrain(percent, 0, 100);
  return percent;
}

bool isAtTop() {
  return readDebouncedSwitch(LIMIT_SWITCH_TOP, topSwitch);
}

bool isAtBottom() {
  return readDebouncedSwitch(LIMIT_SWITCH_BOTTOM, bottomSwitch);
}

// Immediate check (no debounce) for emergency stops
bool isAtTopNow() {
  return readSwitchImmediate(LIMIT_SWITCH_TOP);
}

bool isAtBottomNow() {
  return readSwitchImmediate(LIMIT_SWITCH_BOTTOM);
}

/* ------------ MOTOR CONTROL (SYNCHRONIZED) ------------ */

void wiperStop() {
  digitalWrite(MOTOR1_IN1, LOW);
  digitalWrite(MOTOR1_IN2, LOW);
  digitalWrite(MOTOR2_IN1, LOW);
  digitalWrite(MOTOR2_IN2, LOW);
  motor1Status = "Stopped";
  motor2Status = "Stopped";
  Serial.println("[WIPER] MOTORS STOPPED");
}

void wiperMoveUp() {
  // Safety check - don't move if already at top
  if (isAtTopNow()) {
    Serial.println("[SAFETY] Already at TOP - Not moving up");
    wiperStop();
    return;
  }
  
  Serial.println("[WIPER] MOVING UP (Counter-Clockwise)");
  digitalWrite(MOTOR1_IN1, HIGH);
  digitalWrite(MOTOR1_IN2, LOW);
  digitalWrite(MOTOR2_IN1, HIGH);
  digitalWrite(MOTOR2_IN2, LOW);
  motor1Status = "Up";
  motor2Status = "Up";
}

void wiperMoveDown() {
  // Safety check - don't move if already at bottom
  if (isAtBottomNow()) {
    Serial.println("[SAFETY] Already at BOTTOM - Not moving down");
    wiperStop();
    return;
  }
  
  Serial.println("[WIPER] MOVING DOWN (Clockwise)");
  digitalWrite(MOTOR1_IN1, LOW);
  digitalWrite(MOTOR1_IN2, HIGH);
  digitalWrite(MOTOR2_IN1, LOW);
  digitalWrite(MOTOR2_IN2, HIGH);
  motor1Status = "Down";
  motor2Status = "Down";
}

/* ------------ PUMP CONTROL ------------ */

void pumpOn() {
  Serial.println("[PUMP] ON - Water spraying");
  digitalWrite(RELAY_PIN, HIGH);
  pumpActive = true;
  pumpStatus = "Active";
}

void pumpOff() {
  if (pumpActive) {
    Serial.println("[PUMP] OFF");
  }
  digitalWrite(RELAY_PIN, LOW);
  pumpActive = false;
  pumpStatus = "Off";
}

/* ------------ HOMING SEQUENCE ------------ */

void startHoming() {
  Serial.println("\n========================================");
  Serial.println("    HOMING: Moving to TOP position     ");
  Serial.println("========================================");
  
  state = HOMING;
  stateTimer = millis();
  systemStatus = "Homing...";
  
  // Read current switch states (immediate, no debounce needed for initial check)
  Serial.println("[HOMING] Checking initial position...");
  
  bool topNow = isAtTopNow();
  bool bottomNow = isAtBottomNow();
  
  Serial.print("[HOMING] TOP switch: ");
  Serial.println(topNow ? "PRESSED" : "Not pressed");
  Serial.print("[HOMING] BOTTOM switch: ");
  Serial.println(bottomNow ? "PRESSED" : "Not pressed");
  
  if (topNow) {
    Serial.println("[HOMING] Already at TOP - Homing complete!");
    isHomed = true;
    state = WAITING_TO_CHECK;
    stateTimer = millis();
    systemStatus = "Ready";
    wiperStop();
    return;
  }
  
  // Move up to find top
  Serial.println("[HOMING] Not at top - Moving UP...");
  wiperMoveUp();
}

void updateHoming() {
  // ⚠️ CRITICAL: Check switches EVERY loop during homing
  // This is called from main loop - no blocking operations allowed!
  
  // Check debounced state for confirmed stop
  if (isAtTop()) {
    Serial.println("[HOMING] TOP CONFIRMED - Homing complete!");
    wiperStop();
    isHomed = true;
    state = WAITING_TO_CHECK;
    stateTimer = millis();
    systemStatus = "Ready";
    return;
  }
  
  // Timeout safety (30 seconds)
  if (millis() - stateTimer > 30000) {
    Serial.println("[HOMING] TIMEOUT - Homing failed!");
    Serial.println("[HOMING] Please check:");
    Serial.println("  - Limit switch wiring");
    Serial.println("  - Switch is working (press manually)");
    Serial.println("  - Motors are moving in correct direction");
    wiperStop();
    systemStatus = "Homing Failed - Check switches";
    state = IDLE;
  }
}

/* ------------ CONDITION CHECKING ------------ */

void checkCleaningConditions() {
  Serial.println("\n========================================");
  Serial.println("    CHECKING CLEANING CONDITIONS        ");
  Serial.println("========================================");
  
  float voltage = getPanelVoltage();
  int light = getLightPercentage();
  
  Serial.print("[CHECK] Voltage: ");
  Serial.print(voltage, 2);
  Serial.print("V | Light: ");
  Serial.print(light);
  Serial.println("%");
  
  // ========== DECISION LOGIC ==========
  
  // RULE 1: If voltage >= 8V → CLEAN (no cleaning needed, regardless of light)
  if (voltage >= DIRTY_VOLTAGE_THRESHOLD) {
    Serial.println("========================================");
    Serial.println("    PANEL CLEAN - Good voltage!        ");
    Serial.println("========================================");
    Serial.print("[DECISION] Voltage ");
    Serial.print(voltage, 2);
    Serial.print("V >= ");
    Serial.print(DIRTY_VOLTAGE_THRESHOLD, 1);
    Serial.println("V -> CLEAN (no action needed)");
    state = WAITING_TO_CHECK;
    stateTimer = millis();
    systemStatus = "Panel Clean";
    return;
  }
  
  // From here: voltage < threshold
  
  // RULE 2: Voltage < threshold AND Light < 30% → NIGHT MODE
  if (light < NIGHT_LIGHT_THRESHOLD) {
    Serial.println("========================================");
    Serial.println("    NIGHT MODE - Too dark              ");
    Serial.println("========================================");
    Serial.print("[DECISION] V < ");
    Serial.print(DIRTY_VOLTAGE_THRESHOLD, 1);
    Serial.print("V AND Light ");
    Serial.print(light);
    Serial.println("% < 30% -> NIGHT MODE");
    state = NIGHT_MODE;
    stateTimer = millis();
    systemStatus = "Night Mode";
    return;
  }
  
  // RULE 3: Voltage < threshold AND Light >= 70% → DIRTY (cleaning needed!)
  if (light >= DIRTY_LIGHT_THRESHOLD) {
    Serial.println("========================================");
    Serial.println("    PANEL DIRTY - Dust detected!       ");
    Serial.println("========================================");
    Serial.print("[DECISION] V < ");
    Serial.print(DIRTY_VOLTAGE_THRESHOLD, 1);
    Serial.print("V AND Light ");
    Serial.print(light);
    Serial.println("% >= 70% -> DUST ON PANEL!");
    Serial.println("[ACTION] Starting cleaning sequence:");
    Serial.println("  1. Pump ON for 5 seconds");
    Serial.println("  2. Move DOWN to bottom");
    Serial.println("  3. Wait 4 seconds");
    Serial.println("  4. Move UP to top");
    Serial.println("  5. Repeat 3 times");
    Serial.println("  6. Wait 20 seconds before re-checking");
    
    currentCycle = 0;
    cleaningStartTime = millis(); // Start tracking cleaning time
    state = SPRAYING_BEFORE_CLEAN;
    stateTimer = millis();
    systemStatus = "Spraying water";
    pumpOn();
    return;
  }
  
  // RULE 4: Voltage < threshold AND Light between 30-70% → Unclear, wait
  Serial.println("========================================");
  Serial.println("    Unclear conditions - waiting        ");
  Serial.println("========================================");
  Serial.print("[DECISION] V < ");
  Serial.print(DIRTY_VOLTAGE_THRESHOLD, 1);
  Serial.print("V but Light ");
  Serial.print(light);
  Serial.println("% is between 30-70% -> Monitoring...");
  state = WAITING_TO_CHECK;
  stateTimer = millis();
  systemStatus = "Monitoring";
}

/* ------------ WEB UI ------------ */

#include "webpage.h"

/* ------------ WEB HANDLERS ------------ */

void handleRoot(AsyncWebServerRequest *request) {
  request->send_P(200, "text/html", PAGE);
}

void handleData(AsyncWebServerRequest *request) {
  String json = "{";
  json += "\"voltage\":" + String(getPanelVoltage(), 2) + ",";
  json += "\"light\":" + String(getLightPercentage()) + ",";
  json += "\"status\":\"" + systemStatus + "\",";
  json += "\"motor1\":\"" + motor1Status + "\",";
  json += "\"motor2\":\"" + motor2Status + "\",";
  json += "\"pump\":\"" + pumpStatus + "\",";
  json += "\"limit1\":" + String(isAtTop() ? "true" : "false") + ",";
  json += "\"limit2\":" + String(isAtBottom() ? "true" : "false") + ",";
  json += "\"cycle\":" + String(currentCycle + 1) + "}";
  request->send(200, "application/json", json);
}

void handleHome(AsyncWebServerRequest *request) {
  Serial.println("[WEB] Home button pressed");
  wiperStop();
  pumpOff();
  startHoming();
  request->send(200, "text/plain", "HOMING");
}

void handleStop(AsyncWebServerRequest *request) {
  Serial.println("[WEB] EMERGENCY STOP");
  wiperStop();
  pumpOff();
  state = IDLE;
  systemStatus = "Stopped";
  request->send(200, "text/plain", "STOPPED");
}

void handleSpray(AsyncWebServerRequest *request) {
  Serial.println("[WEB] Pump toggle");
  if (pumpActive) {
    pumpOff();
  } else {
    pumpOn();
  }
  request->send(200, "text/plain", "OK");
}

void handleCheck(AsyncWebServerRequest *request) {
  Serial.println("[WEB] Manual check requested");
  if (state == IDLE || state == WAITING_TO_CHECK || state == NIGHT_MODE) {
    checkCleaningConditions();
  }
  request->send(200, "text/plain", "CHECKING");
}

/* ------------ SETUP ------------ */

void setup() {
  Serial.begin(115200);
  delay(1000);
  Serial.println("\n\n==============================================");
  Serial.println("   SOLAR PANEL CLEANER - AUTO SYSTEM v7      ");
  Serial.println("   NON-BLOCKING SERVER UPLOAD                ");
  Serial.println("   PULLUP Configuration (LOW = PRESSED)      ");
  Serial.println("   GPIO 27/26 Limit Switches                 ");
  Serial.println("==============================================\n");
  
  // Motor pins
  pinMode(MOTOR1_IN1, OUTPUT);
  pinMode(MOTOR1_IN2, OUTPUT);
  pinMode(MOTOR2_IN1, OUTPUT);
  pinMode(MOTOR2_IN2, OUTPUT);
  pinMode(RELAY_PIN, OUTPUT);
  
  // Limit switches with INTERNAL PULL-UP
  Serial.println("[INIT] Configuring limit switches with PULLUP...");
  pinMode(LIMIT_SWITCH_TOP, INPUT_PULLUP);     // PULLUP = LOW when pressed
  pinMode(LIMIT_SWITCH_BOTTOM, INPUT_PULLUP);  // PULLUP = LOW when pressed
  Serial.println("[INIT] Switches: Not pressed = HIGH, Pressed = LOW");
  
  wiperStop();
  pumpOff();
  
  // Test switches
  delay(100);
  Serial.println("\n[INIT] Testing limit switches...");
  bool topRaw = digitalRead(LIMIT_SWITCH_TOP) == LOW;   // LOW = pressed
  bool bottomRaw = digitalRead(LIMIT_SWITCH_BOTTOM) == LOW;  // LOW = pressed
  Serial.print("[INIT] TOP switch (GPIO 27): ");
  Serial.println(topRaw ? "PRESSED" : "Not pressed (HIGH)");
  Serial.print("[INIT] BOTTOM switch (GPIO 26): ");
  Serial.println(bottomRaw ? "PRESSED" : "Not pressed (HIGH)");
  
  // Initialize debounce states
  topSwitch.rawState = topRaw;
  topSwitch.stableState = topRaw;
  topSwitch.lastChangeTime = millis();
  topSwitch.wasPressed = topRaw;
  
  bottomSwitch.rawState = bottomRaw;
  bottomSwitch.stableState = bottomRaw;
  bottomSwitch.lastChangeTime = millis();
  bottomSwitch.wasPressed = bottomRaw;
  
  // ADC
  analogReadResolution(12);
  analogSetPinAttenuation(VOLTAGE_PIN, ADC_11db);
  analogSetPinAttenuation(LDR_PIN, ADC_11db);

  // WiFi
  Serial.println("\n[WIFI] Connecting to " + String(ssid));
  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, password);
  
  int timeout = 0;
  while (WiFi.status() != WL_CONNECTED && timeout < 30) {
    delay(500);
    Serial.print(".");
    timeout++;
  }
  
  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("\n[WIFI] Connected!");
    Serial.println("[WIFI] IP: " + WiFi.localIP().toString());
    Serial.println("[WIFI] Open this in browser: http://" + WiFi.localIP().toString());
    Serial.println("[SERVER] Will upload data to: " + String(serverName));
    Serial.println("[SERVER] ⚠️ UPLOADS DISABLED during homing & motor movement");
    
    // Start homing after WiFi connects
    Serial.println("\n[INIT] Starting homing in 2 seconds...");
    delay(2000);
    startHoming();
  } else {
    Serial.println("\n[WIFI] Connection failed - continuing without WiFi");
    Serial.println("[INIT] Starting homing anyway...");
    delay(1000);
    startHoming();
  }

  // Web server
  server.on("/", HTTP_GET, handleRoot);
  server.on("/data", HTTP_GET, handleData);
  server.on("/home", HTTP_GET, handleHome);
  server.on("/stop", HTTP_GET, handleStop);
  server.on("/spray", HTTP_GET, handleSpray);
  server.on("/check", HTTP_GET, handleCheck);
  server.begin();
  
  Serial.println("[WEB] Server started\n");
}

/* ------------ MAIN LOOP ------------ */

void loop() {
  // ⚠️ CRITICAL: Call switch reading EVERY loop for continuous monitoring
  // This must happen BEFORE any other operations
  isAtTop();
  isAtBottom();
  
  // Upload data to server periodically (ONLY during safe states)
  if (millis() - lastUploadTime >= uploadInterval) {
    lastUploadTime = millis();
    uploadDataToServer();  // This function now checks state and skips if unsafe
  }
  
  // HOMING STATE
  if (state == HOMING) {
    updateHoming();  // Non-blocking - checks switches every loop
    return;
  }
  
  // WAITING TO CHECK (every 5 seconds)
  if (state == WAITING_TO_CHECK) {
    if (millis() - stateTimer >= CHECK_INTERVAL) {
      checkCleaningConditions();
    }
    return;
  }
  
  // SPRAYING BEFORE CLEANING (5 seconds)
  if (state == SPRAYING_BEFORE_CLEAN) {
    if (millis() - stateTimer >= PUMP_TIME) {
      Serial.println("[SPRAY] 5 seconds complete - Turning off pump");
      pumpOff();
      Serial.println("[CLEAN] Starting wiper movement DOWN...");
      state = MOVING_DOWN;
      stateTimer = millis();
      systemStatus = "Cleaning - Cycle " + String(currentCycle + 1);
      wiperMoveDown();
    }
    return;
  }
  
  // MOVING DOWN - Continuous switch checking (non-blocking)
  if (state == MOVING_DOWN) {
    if (isAtBottom()) {
      Serial.println("[CYCLE] BOTTOM CONFIRMED - Pausing 4 seconds");
      wiperStop();
      state = PAUSE_AT_BOTTOM;
      stateTimer = millis();
      systemStatus = "Paused at bottom";
    }
    return;
  }
  
  // PAUSE AT BOTTOM (4 seconds)
  if (state == PAUSE_AT_BOTTOM) {
    if (millis() - stateTimer >= BOTTOM_PAUSE_TIME) {
      Serial.println("[CYCLE] 4 second pause complete - Moving UP");
      state = MOVING_UP;
      stateTimer = millis();
      wiperMoveUp();
    }
    return;
  }
  
  // MOVING UP - Continuous switch checking (non-blocking)
  if (state == MOVING_UP) {
    if (isAtTop()) {
      Serial.println("[CYCLE] TOP CONFIRMED");
      wiperStop();
      currentCycle++;
      
      Serial.print("[CYCLE] Completed ");
      Serial.print(currentCycle);
      Serial.print(" of ");
      Serial.println(CLEANING_CYCLES);
      
      if (currentCycle >= CLEANING_CYCLES) {
        // All 3 cycles done - Calculate total cleaning time
        unsigned long cleaningDuration = (millis() - cleaningStartTime) / 1000; // Convert to seconds
        totalCleaningTime += cleaningDuration;
        
        Serial.println("========================================");
        Serial.println("   ALL 3 CYCLES COMPLETE!              ");
        Serial.println("========================================");
        Serial.print("[CLEAN] Total cleaning time: ");
        Serial.print(cleaningDuration);
        Serial.println(" seconds");
        Serial.println("[CLEAN] Waiting 20 seconds before re-checking conditions...");
        
        state = PAUSE_AFTER_CYCLES;
        stateTimer = millis();
        systemStatus = "Cycles complete - Waiting";
        currentCycle = 0;
        
        // Upload data immediately after cleaning completes (safe state)
        uploadDataToServer();
      } else {
        // More cycles to go
        Serial.println("[CYCLE] Starting next cycle - Moving DOWN");
        state = MOVING_DOWN;
        stateTimer = millis();
        systemStatus = "Cleaning - Cycle " + String(currentCycle + 1);
        wiperMoveDown();
      }
    }
    return;
  }
  
  // PAUSE AFTER ALL CYCLES (20 seconds)
  if (state == PAUSE_AFTER_CYCLES) {
    if (millis() - stateTimer >= CYCLE_PAUSE_TIME) {
      Serial.println("[CLEAN] 20 second wait complete - Rechecking conditions");
      state = WAITING_TO_CHECK;
      stateTimer = millis();
      checkCleaningConditions();
    }
    return;
  }
  
  // NIGHT MODE (check every 5 seconds)
  if (state == NIGHT_MODE) {
    if (millis() - stateTimer >= CHECK_INTERVAL) {
      Serial.println("[NIGHT] Rechecking...");
      stateTimer = millis();
      checkCleaningConditions();
    }
    return;
  }
}
