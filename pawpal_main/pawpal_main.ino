/*
 * ============================================================================
 * PawPal — AI Smart Pet Feeder (Main Controller Firmware)
 * Board: NodeMCU ESP-32S (38-Pin, P-Labeled)
 * ============================================================================
 *
 * Features:
 *   - Listens to ESP32-CAM on UART2 (P16 RX2) for "CAT", "DOG", or "UNKNOWN"
 *   - Different portion sizes & feeding cooldowns per pet (Cat = 50g, Dog = 100g)
 *   - Controls SG90 Servo (P18) + weighs bowl with HX711 Load Cell (P32/P33)
 *   - Monitors kibble level via HC-SR04 (P25/P26) and water via Water Sensor (P34)
 *   - Drives Display (0.96" OLED or 16x2 I2C LCD — auto-skips if not connected)
 *   - Green LED (P19), Red LED (P23), Active Buzzer (P27)
 *   - Telegram Bot alerts & remote commands (/status, /feed_cat, /feed_dog, /tare)
 *   - Built-in SERIAL MOCK TEST MODE (type: cat, dog, unknown, status, selftest)
 *
 * Pinout (NodeMCU ESP-32S 38-Pin):
 *   P16 -> ESP32-CAM U0T (TX)    P25 -> HC-SR04 TRIG
 *   P17 -> ESP32-CAM U0R (opt)   P26 -> HC-SR04 ECHO
 *   P18 -> SG90 Servo Signal     P27 -> Active Buzzer (+)
 *   P19 -> Green LED (+ 220ohm)  P32 -> HX711 DT
 *   P21 -> I2C SDA (OLED/LCD)    P33 -> HX711 SCK
 *   P22 -> I2C SCL (OLED/LCD)    P34 -> Water Level Sensor S (ADC1)
 *   P23 -> Red LED (+ 220ohm)
 */

#include <Wire.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <UniversalTelegramBot.h>
#include <ArduinoJson.h>
#include <ESP32Servo.h>
#include <HX711.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <LiquidCrystal_I2C.h>
#include "secrets.h"

// ============================================================================
// 1. USER CONFIGURATION — FILL THESE IN BEFORE FULL DEPLOYMENT
// ============================================================================
#define ENABLE_WIFI_TELEGRAM  true    // Set to true once you configure secrets.h
#define ENABLE_LOADCELL       false   // Set to true once HX711 + Load Cell is wired & calibrated
#define ENABLE_DISPLAY        false   // Set to true once OLED or 16x2 I2C LCD is wired
#define MOCK_DEMO_MODE        true    // true = short 10s cooldown for fast demo/mock testing

// Display choice (used when ENABLE_DISPLAY is true): true = 0.96" OLED, false = 16x2 I2C LCD
#define USE_OLED              true

// ============================================================================
// 2. CALIBRATION & FEEDING SETTINGS (Update after Phase 1 calibration)
// ============================================================================
const int   SERVO_CLOSED_ANGLE = 0;     // Angle where chute gate is CLOSED
const int   SERVO_OPEN_ANGLE   = 90;    // Angle where chute gate is OPEN

const float HX711_CAL_FACTOR   = 420.0; // Replace with your value from 03_loadcell_calibrate.ino

const float CAT_PORTION_GRAMS  = 50.0;  // Target grams for a Cat (when ENABLE_LOADCELL = true)
const float DOG_PORTION_GRAMS  = 100.0; // Target grams for a Dog (when ENABLE_LOADCELL = true)

// Timed dispensing durations (used when ENABLE_LOADCELL = false)
const unsigned long CAT_OPEN_MS = 1200UL; // 1.2s open for Cat (smaller portion)
const unsigned long DOG_OPEN_MS = 2500UL; // 2.5s open for Dog (larger portion)

// Cooldown between feedings for the same pet
const unsigned long FEED_COOLDOWN_MS = MOCK_DEMO_MODE ? 10000UL : (30UL * 60UL * 1000UL);

// Safety max time servo stays open when using load cell
const unsigned long SERVO_MAX_OPEN_MS = 8000UL;

// Sensor alert thresholds (adjust to your actual containers)
const float KIBBLE_LOW_CM      = 15.0;  // Distance > 15cm means container is running low
const int   WATER_LOW_RAW      = 800;   // Analog reading < 800 (out of 4095) means water bowl is low
const unsigned long ALERT_COOLDOWN_MS = 60000UL; // Min time between repeat low-level alerts

// ============================================================================
// 3. PIN DEFINITIONS (NodeMCU ESP-32S 38-Pin)
// ============================================================================
const int PIN_CAM_RX    = 16; // P16 (UART2 RX <- ESP32-CAM U0T)
const int PIN_CAM_TX    = 17; // P17 (UART2 TX -> ESP32-CAM U0R)
const int PIN_SERVO     = 18; // P18
const int PIN_GREEN_LED = 19; // P19
const int PIN_I2C_SDA   = 21; // P21
const int PIN_I2C_SCL   = 22; // P22
const int PIN_RED_LED   = 23; // P23
const int PIN_TRIG      = 25; // P25
const int PIN_ECHO      = 26; // P26
const int PIN_BUZZER    = 27; // P27
const int PIN_HX_DT     = 32; // P32
const int PIN_HX_SCK    = 33; // P33
const int PIN_WATER     = 34; // P34 (ADC1 — Wi-Fi safe!)

// ============================================================================
// 4. HARDWARE OBJECTS & STATE
// ============================================================================
Servo chuteServo;
HX711 scale;
bool scaleConnected = false;

Adafruit_SSD1306 oled(128, 64, &Wire, -1);
LiquidCrystal_I2C* lcd = nullptr;
bool displayReady = false;

WiFiClientSecure securedClient;
UniversalTelegramBot* bot = nullptr;
bool wifiConnected = false;

unsigned long lastCatFeedMs     = 0;
unsigned long lastDogFeedMs     = 0;
unsigned long lastSensorCheckMs = 0;
unsigned long lastBotCheckMs    = 0;
unsigned long lastKibbleAlertMs = 0;
unsigned long lastWaterAlertMs  = 0;

float currentBowlGrams = 0.0;
float currentKibbleCm  = -1.0;
int   currentWaterRaw  = 0;
bool  kibbleLow        = false;
bool  waterLow         = false;
String lastPetFed      = "None";
String statusLine      = "READY";

// ============================================================================
// 5. HELPER FUNCTIONS: BUZZER, LEDS, DISPLAY, TELEGRAM
// ============================================================================
void beep(int times, int durationMs = 120) {
  for (int i = 0; i < times; i++) {
    digitalWrite(PIN_BUZZER, HIGH);
    delay(durationMs);
    digitalWrite(PIN_BUZZER, LOW);
    if (i < times - 1) delay(100);
  }
}

void sendTelegram(const String& msg) {
  Serial.println("[ALERT] " + msg);
  if (wifiConnected && bot != nullptr) {
    bot->sendMessage(CHAT_ID, msg, "");
  }
}

void updateDisplay() {
  if (!displayReady) return;

#if USE_OLED
  oled.clearDisplay();
  oled.setTextColor(SSD1306_WHITE);
  oled.setTextSize(1);
  oled.setCursor(0, 0);
  oled.println("== PawPal Smart AI ==");
  oled.setCursor(0, 14);
  oled.println("State: " + statusLine);
  oled.setCursor(0, 26);
  oled.print("Bowl : ");
  oled.print(currentBowlGrams, 0);
  oled.println(" g");
  oled.setCursor(0, 38);
  oled.print("Food : ");
  oled.println(kibbleLow ? "LOW! Refill" : "OK");
  oled.setCursor(0, 50);
  oled.print("Water: ");
  oled.print(waterLow ? "LOW" : "OK");
  oled.print(" | Last:");
  oled.println(lastPetFed);
  oled.display();
#else
  if (lcd != nullptr) {
    lcd->clear();
    lcd->setCursor(0, 0);
    lcd->print("PawPal: " + statusLine.substring(0, 8));
    lcd->setCursor(0, 1);
    lcd->print("B:");
    lcd->print((int)currentBowlGrams);
    lcd->print("g F:");
    lcd->print(kibbleLow ? "LO" : "OK");
    lcd->print(" W:");
    lcd->print(waterLow ? "LO" : "OK");
  }
#endif
}

void initDisplay() {
  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);
  uint8_t foundAddr = 0;
  for (uint8_t addr = 1; addr < 127; addr++) {
    Wire.beginTransmission(addr);
    if (Wire.endTransmission() == 0) {
      foundAddr = addr;
      break;
    }
  }

  if (foundAddr == 0) {
    Serial.println("[DISPLAY] No I2C display detected (continuing without display).");
    displayReady = false;
    return;
  }

  Serial.print("[DISPLAY] Found I2C device at 0x");
  Serial.println(foundAddr, HEX);

#if USE_OLED
  if (oled.begin(SSD1306_SWITCHCAPVCC, foundAddr)) {
    displayReady = true;
    Serial.println("[DISPLAY] 0.96\" OLED initialized.");
  }
#else
  lcd = new LiquidCrystal_I2C(foundAddr, 16, 2);
  lcd->init();
  lcd->backlight();
  displayReady = true;
  Serial.println("[DISPLAY] 16x2 I2C LCD initialized.");
#endif
  updateDisplay();
}

// ============================================================================
// 6. SENSOR READING FUNCTIONS
// ============================================================================
float readKibbleDistanceCm() {
  digitalWrite(PIN_TRIG, LOW);
  delayMicroseconds(2);
  digitalWrite(PIN_TRIG, HIGH);
  delayMicroseconds(10);
  digitalWrite(PIN_TRIG, LOW);

  long duration = pulseIn(PIN_ECHO, HIGH, 25000);
  if (duration == 0) return -1.0;
  return (duration * 0.0343f) / 2.0f;
}

float readBowlGrams() {
  if (!scaleConnected || !scale.is_ready()) return currentBowlGrams;
  float g = scale.get_units(3);
  if (g < 0) g = 0;
  return g;
}

void checkSensors() {
  currentKibbleCm  = readKibbleDistanceCm();
  currentWaterRaw  = analogRead(PIN_WATER);
  currentBowlGrams = readBowlGrams();

  // Only flag low kibble if HC-SR04 returned a valid echo
  kibbleLow = (currentKibbleCm > 0 && currentKibbleCm > KIBBLE_LOW_CM);
  waterLow  = (currentWaterRaw < WATER_LOW_RAW);

  // Red LED ON if either kibble or water is low
  digitalWrite(PIN_RED_LED, (kibbleLow || waterLow) ? HIGH : LOW);

  unsigned long now = millis();
  if (kibbleLow && (now - lastKibbleAlertMs > ALERT_COOLDOWN_MS)) {
    lastKibbleAlertMs = now;
    beep(2, 100);
    sendTelegram("PawPal Alert: Kibble container is LOW (" + String(currentKibbleCm, 1) + " cm)! Please refill.");
  }
  if (waterLow && (now - lastWaterAlertMs > ALERT_COOLDOWN_MS)) {
    lastWaterAlertMs = now;
    sendTelegram("PawPal Alert: Water bowl is LOW (raw=" + String(currentWaterRaw) + ")! Please refill.");
  }

  updateDisplay();
}

// ============================================================================
// 7. FEEDING LOGIC (CAT / DOG)
// ============================================================================
void feedPet(const String& petType, bool bypassCooldown = false) {
  bool isCat = petType.equalsIgnoreCase("CAT");
  bool isDog = petType.equalsIgnoreCase("DOG");
  if (!isCat && !isDog) {
    Serial.println("[FEED] Unknown pet class ignored: " + petType);
    beep(1, 60);
    return;
  }

  unsigned long now = millis();
  unsigned long& lastFeedMs = isCat ? lastCatFeedMs : lastDogFeedMs;
  float targetGrams = isCat ? CAT_PORTION_GRAMS : DOG_PORTION_GRAMS;
  String label = isCat ? "CAT" : "DOG";

  if (!bypassCooldown && lastFeedMs > 0 && (now - lastFeedMs < FEED_COOLDOWN_MS)) {
    unsigned long remainSec = (FEED_COOLDOWN_MS - (now - lastFeedMs)) / 1000UL;
    Serial.println("[FEED] " + label + " on cooldown (" + String(remainSec) + "s remaining). Skipping.");
    statusLine = label + " WAIT";
    updateDisplay();
    return;
  }

  Serial.println("\n>>> [FEED] Dispensing for " + label + " (Target: " + String(targetGrams, 0) + "g) <<<");
  statusLine = "FEED " + label;
  digitalWrite(PIN_GREEN_LED, HIGH);
  updateDisplay();
  beep(1, 150);

  float startGrams = readBowlGrams();
  float dispensed  = 0.0;
  unsigned long openDurationMs = scaleConnected ? SERVO_MAX_OPEN_MS : (isCat ? CAT_OPEN_MS : DOG_OPEN_MS);

  // Open food chute
  chuteServo.write(SERVO_OPEN_ANGLE);
  unsigned long openStart = millis();

  while (millis() - openStart < openDurationMs) {
    if (scaleConnected && scale.is_ready()) {
      currentBowlGrams = readBowlGrams();
      dispensed = currentBowlGrams - startGrams;
      if (dispensed >= targetGrams) {
        Serial.println("[FEED] Target weight reached!");
        break;
      }
    }
    delay(100);
  }

  // Close food chute
  chuteServo.write(SERVO_CLOSED_ANGLE);
  delay(400);

  lastFeedMs = millis();
  lastPetFed = label;
  statusLine = "READY";
  digitalWrite(PIN_GREEN_LED, LOW);
  beep(2, 80);
  updateDisplay();

  String msg = "PawPal Fed " + label + "!";
  if (scaleConnected) {
    msg += " Dispensed: " + String(dispensed, 1) + "g (Bowl total: " + String(currentBowlGrams, 1) + "g)";
  } else {
    msg += " (Timed dispense: " + String(openDurationMs / 1000.0, 1) + "s)";
  }
  sendTelegram(msg);
}

// ============================================================================
// 8. SELF-TEST & STATUS PRINT
// ============================================================================
void printStatus() {
  Serial.println("\n========== PAWPAL STATUS ==========");
  Serial.println("State:       " + statusLine);
  Serial.println("Last Fed:    " + lastPetFed);
  Serial.print  ("Bowl Weight: ");
  if (scaleConnected) { Serial.print(currentBowlGrams, 1); Serial.println(" g"); }
  else                { Serial.println("HX711 not connected"); }
  Serial.print  ("Kibble Dist: ");
  if (currentKibbleCm > 0) { Serial.print(currentKibbleCm, 1); Serial.println(kibbleLow ? " cm [LOW!]" : " cm [OK]"); }
  else                     { Serial.println("No echo / HC-SR04 not wired"); }
  Serial.print  ("Water Raw:   "); Serial.print(currentWaterRaw);
  Serial.println(waterLow ? " [LOW]" : " [OK]");
  Serial.println("Wi-Fi:       " + String(wifiConnected ? "Connected" : "Disabled/Offline"));
  Serial.println("===================================");
}

void runSelfTest() {
  Serial.println("\n=== Running Hardware Self-Test ===");
  Serial.println("1. Green LED ON...");
  digitalWrite(PIN_GREEN_LED, HIGH); delay(400); digitalWrite(PIN_GREEN_LED, LOW);
  Serial.println("2. Red LED ON...");
  digitalWrite(PIN_RED_LED, HIGH);   delay(400); digitalWrite(PIN_RED_LED, LOW);
  Serial.println("3. Active Buzzer Beep...");
  beep(2, 120);
  Serial.println("4. SG90 Servo Sweep (0 -> 90 -> 0)...");
  chuteServo.write(SERVO_OPEN_ANGLE);   delay(700);
  chuteServo.write(SERVO_CLOSED_ANGLE); delay(400);
  checkSensors();
  printStatus();
  Serial.println("=== Self-Test Complete! ===\n");
}

// ============================================================================
// 9. TELEGRAM BOT COMMAND HANDLER
// ============================================================================
void handleTelegramMessages() {
  if (!wifiConnected || bot == nullptr) return;

  int numNew = bot->getUpdates(bot->last_message_received + 1);
  while (numNew) {
    for (int i = 0; i < numNew; i++) {
      String chatId = String(bot->messages[i].chat_id);
      String text   = bot->messages[i].text;
      if (chatId != CHAT_ID) continue;

      if (text == "/status") {
        String s = "PawPal Status:\n";
        s += "Bowl: " + String(currentBowlGrams, 1) + " g\n";
        s += "Kibble: " + (currentKibbleCm > 0 ? String(currentKibbleCm, 1) + " cm" : String("N/A")) + (kibbleLow ? " (LOW!)" : " (OK)") + "\n";
        s += "Water: " + String(currentWaterRaw) + (waterLow ? " (LOW!)" : " (OK)") + "\n";
        s += "Last Fed: " + lastPetFed;
        bot->sendMessage(chatId, s, "");
      } else if (text == "/feed_cat") {
        feedPet("CAT", true);
      } else if (text == "/feed_dog") {
        feedPet("DOG", true);
      } else if (text == "/tare") {
        if (scaleConnected) { scale.tare(); bot->sendMessage(chatId, "Scale tared to 0g!", ""); }
        else                { bot->sendMessage(chatId, "HX711 scale not connected.", ""); }
      } else {
        bot->sendMessage(chatId, "Commands:\n/status\n/feed_cat\n/feed_dog\n/tare", "");
      }
    }
    numNew = bot->getUpdates(bot->last_message_received + 1);
  }
}

// ============================================================================
// 10. SETUP & MAIN LOOP
// ============================================================================
void setup() {
  Serial.begin(115200);
  Serial2.begin(9600, SERIAL_8N1, PIN_CAM_RX, PIN_CAM_TX); // UART2 for ESP32-CAM
  delay(500);

  Serial.println("\n========================================");
  Serial.println("   PawPal AI Smart Pet Feeder Booting   ");
  Serial.println("========================================");

  pinMode(PIN_GREEN_LED, OUTPUT);
  pinMode(PIN_RED_LED,   OUTPUT);
  pinMode(PIN_BUZZER,    OUTPUT);
  pinMode(PIN_TRIG,      OUTPUT);
  pinMode(PIN_ECHO,      INPUT);
  pinMode(PIN_WATER,     INPUT);

  // Servo init
  chuteServo.setPeriodHertz(50);
  chuteServo.attach(PIN_SERVO, 500, 2400);
  chuteServo.write(SERVO_CLOSED_ANGLE);

  // HX711 Load Cell init
#if ENABLE_LOADCELL
  scale.begin(PIN_HX_DT, PIN_HX_SCK);
  unsigned long hxWait = millis();
  while (!scale.is_ready() && millis() - hxWait < 1000) delay(50);
  if (scale.is_ready()) {
    scale.set_scale(HX711_CAL_FACTOR);
    scale.tare();
    scaleConnected = true;
    Serial.println("[HX711] Load cell ready and tared.");
  } else {
    Serial.println("[HX711] Not detected (using timed dispensing).");
  }
#else
  Serial.println("[HX711] Disabled (using timed dispensing: Cat=1.2s, Dog=2.5s).");
#endif

  // Display init
#if ENABLE_DISPLAY
  initDisplay();
#else
  Serial.println("[DISPLAY] Disabled for mock testing.");
#endif

  // Optional Wi-Fi + Telegram init
#if ENABLE_WIFI_TELEGRAM
  Serial.print("[WIFI] Connecting to "); Serial.println(WIFI_SSID);
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  unsigned long wifiStart = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - wifiStart < 10000) {
    delay(400);
    Serial.print(".");
  }
  if (WiFi.status() == WL_CONNECTED) {
    wifiConnected = true;
    Serial.println("\n[WIFI] Connected! IP: " + WiFi.localIP().toString());
    securedClient.setCACert(TELEGRAM_CERTIFICATE_ROOT);
    bot = new UniversalTelegramBot(BOT_TOKEN, securedClient);
    sendTelegram("PawPal is online! Send /status, /feed_cat, or /feed_dog.");
  } else {
    Serial.println("\n[WIFI] Timed out — continuing offline.");
  }
#else
  Serial.println("[WIFI] Disabled for mock testing (set ENABLE_WIFI_TELEGRAM true when ready).");
#endif

  // Startup chime
  digitalWrite(PIN_GREEN_LED, HIGH);
  beep(1, 100);
  digitalWrite(PIN_GREEN_LED, LOW);

  Serial.println("\n--- MOCK TEST COMMANDS (type in Serial Monitor) ---");
  Serial.println("  cat      -> Simulate ESP32-CAM detecting a CAT (50g)");
  Serial.println("  dog      -> Simulate ESP32-CAM detecting a DOG (100g)");
  Serial.println("  unknown  -> Simulate UNKNOWN object (ignored)");
  Serial.println("  selftest -> Test LEDs, Buzzer, Servo, and Sensors");
  Serial.println("  status   -> Print live sensor readings");
  Serial.println("  open     -> Open servo chute manually");
  Serial.println("  close    -> Close servo chute manually");
  Serial.println("  tare     -> Zero the load cell");
  Serial.println("---------------------------------------------------\n");
}

void loop() {
  // 1. Check for real detections from ESP32-CAM over UART2 (P16)
  if (Serial2.available()) {
    String camMsg = Serial2.readStringUntil('\n');
    camMsg.trim();
    if (camMsg.length() > 0) {
      Serial.println("[ESP32-CAM] Received: " + camMsg);
      feedPet(camMsg, false);
    }
  }

  // 2. Check for Mock Test commands typed in PC Serial Monitor
  if (Serial.available()) {
    String cmd = Serial.readStringUntil('\n');
    cmd.trim();
    cmd.toLowerCase();

    if (cmd == "cat")           feedPet("CAT", false);
    else if (cmd == "dog")      feedPet("DOG", false);
    else if (cmd == "unknown")  feedPet("UNKNOWN", false);
    else if (cmd == "selftest") runSelfTest();
    else if (cmd == "status")   { checkSensors(); printStatus(); }
    else if (cmd == "open")     { chuteServo.write(SERVO_OPEN_ANGLE);   Serial.println("Servo OPEN"); }
    else if (cmd == "close")    { chuteServo.write(SERVO_CLOSED_ANGLE); Serial.println("Servo CLOSED"); }
    else if (cmd == "tare")     { if (scaleConnected) { scale.tare(); Serial.println("Tared!"); } else Serial.println("No HX711."); }
  }

  // 3. Periodic sensor monitoring (every 5 seconds)
  if (millis() - lastSensorCheckMs > 5000) {
    lastSensorCheckMs = millis();
    checkSensors();
  }

  // 4. Periodic Telegram check (every 2 seconds when Wi-Fi is enabled)
  if (wifiConnected && (millis() - lastBotCheckMs > 2000)) {
    lastBotCheckMs = millis();
    handleTelegramMessages();
  }
}
