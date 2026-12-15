/*
 * ============================================================================
 * PawPal v2 — Dual-Hopper AI Smart Pet Feeder (Final Main Controller Firmware)
 * Board: NodeMCU ESP-32S (38-Pin, P-Labeled)
 * ============================================================================
 *
 * Final Hardware Architecture:
 *   - ESP32-CAM on UART2 (P16 RX2) -> Sends "CAT" or "DOG" (9600 baud)
 *   - Cat Food Hopper  -> SG90 Servo #1 on P18 (Bot #11) + serving counter
 *   - Dog Food Hopper  -> SG90 Servo #2 on P14 (Top #8)  + serving counter
 *   - HC-SR04 (P25/P26)-> Front pet-approach sensor (< 30 cm = Pet Nearby!)
 *   - Water Sensor(P34)-> Monitors water bowl level (ADC1, Wi-Fi safe)
 *   - Status Feedback  -> Green LED (P19), Red LED (P23), Active Buzzer (P27)
 *   - Telegram Bot     -> Alerts + /status, /feed_cat, /feed_dog, /refill_cat, /refill_dog
 *
 * Pinout (NodeMCU ESP-32S 38-Pin):
 *   P14 (Top #8)  -> Dog Food SG90 Servo     P25 (Top #11) -> HC-SR04 TRIG
 *   P16 (Bot #8)  -> ESP32-CAM U0T (TX)      P26 (Top #10) -> HC-SR04 ECHO
 *   P18 (Bot #11) -> Cat Food SG90 Servo     P27 (Top #9)  -> Active Buzzer (+)
 *   P19 (Bot #12) -> Green LED (+ 220ohm)    P34 (Top #15) -> Water Level Sensor S
 *   P23 (Bot #18) -> Red LED (+ 220ohm)
 */

#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <UniversalTelegramBot.h>
#include <ArduinoJson.h>
#include <ESP32Servo.h>
#include "secrets.h"

// ============================================================================
// 1. USER CONFIGURATION
// ============================================================================
#define ENABLE_WIFI_TELEGRAM  true    // Uses credentials in secrets.h
#define MOCK_DEMO_MODE        true    // true = short 10s cooldown for fast demo testing

// ============================================================================
// 2. CALIBRATION & FEEDING SETTINGS
// ============================================================================
const int SERVO_CLOSED_ANGLE = 0;     // Gate CLOSED angle (0-180)
const int SERVO_OPEN_ANGLE   = 90;    // Gate OPEN angle   (0-180)

// Calibrated timed metering (adjust after testing with real kibble!)
const unsigned long CAT_OPEN_MS = 1200UL; // 1.2s open for Cat Food (~1 cat serving)
const unsigned long DOG_OPEN_MS = 2500UL; // 2.5s open for Dog Food (~1 dog serving)

// Software serving counters (tracks remaining kibble in both hoppers)
const int MAX_CAT_SERVINGS   = 10;
const int MAX_DOG_SERVINGS   = 10;
const int LOW_SERVING_THRESH = 2;     // Alert when <= 2 servings left

// Cooldown between feedings for the same pet
const unsigned long FEED_COOLDOWN_MS = MOCK_DEMO_MODE ? 10000UL : (30UL * 60UL * 1000UL);

// Front HC-SR04 Pet-Approach Sensor threshold
const float PET_APPROACH_CM  = 30.0;  // Object < 30cm in front = Pet Nearby!

// Water Level Sensor threshold (ADC 0..4095)
const int   WATER_LOW_RAW    = 800;   // < 800 means water bowl needs refill
const unsigned long ALERT_COOLDOWN_MS = 60000UL;

// ============================================================================
// 3. PIN DEFINITIONS (NodeMCU ESP-32S 38-Pin)
// ============================================================================
const int PIN_DOG_SERVO = 14; // P14 (Top #8)  — Dog Food SG90 Servo
const int PIN_CAM_RX    = 16; // P16 (Bot #8)  — UART2 RX <- ESP32-CAM U0T
const int PIN_CAM_TX    = 17; // P17 (Bot #9)  — UART2 TX (unused)
const int PIN_CAT_SERVO = 18; // P18 (Bot #11) — Cat Food SG90 Servo
const int PIN_GREEN_LED = 19; // P19 (Bot #12)
const int PIN_RED_LED   = 23; // P23 (Bot #18)
const int PIN_TRIG      = 25; // P25 (Top #11)
const int PIN_ECHO      = 26; // P26 (Top #10)
const int PIN_BUZZER    = 27; // P27 (Top #9)
const int PIN_WATER     = 34; // P34 (Top #15) — ADC1 (Wi-Fi safe!)

// ============================================================================
// 4. HARDWARE OBJECTS & STATE
// ============================================================================
Servo catServo;
Servo dogServo;

WiFiClientSecure securedClient;
UniversalTelegramBot* bot = nullptr;
bool wifiConnected = false;

int catServingsLeft = MAX_CAT_SERVINGS;
int dogServingsLeft = MAX_DOG_SERVINGS;

unsigned long lastCatFeedMs      = 0;
unsigned long lastDogFeedMs      = 0;
unsigned long lastSensorCheckMs  = 0;
unsigned long lastBotCheckMs     = 0;
unsigned long lastWaterAlertMs   = 0;
unsigned long lastApproachNoteMs = 0;

float currentFrontCm  = -1.0;
bool  petNearby       = false;
int   currentWaterRaw = 0;
bool  waterLow        = false;
String lastPetFed     = "None";
String statusLine     = "READY";

// ============================================================================
// 5. HELPERS: BUZZER & TELEGRAM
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

// ============================================================================
// 6. SENSORS: FRONT PET-APPROACH (HC-SR04) & WATER LEVEL (P34)
// ============================================================================
float readFrontDistanceCm() {
  digitalWrite(PIN_TRIG, LOW);
  delayMicroseconds(2);
  digitalWrite(PIN_TRIG, HIGH);
  delayMicroseconds(10);
  digitalWrite(PIN_TRIG, LOW);

  long duration = pulseIn(PIN_ECHO, HIGH, 25000);
  if (duration == 0) return -1.0;
  return (duration * 0.0343f) / 2.0f;
}

void checkSensors() {
  currentFrontCm  = readFrontDistanceCm();
  currentWaterRaw = analogRead(PIN_WATER);

  bool wasNearby = petNearby;
  petNearby = (currentFrontCm > 0 && currentFrontCm <= PET_APPROACH_CM);
  waterLow  = (currentWaterRaw < WATER_LOW_RAW);

  bool anyFoodLow = (catServingsLeft <= LOW_SERVING_THRESH) || (dogServingsLeft <= LOW_SERVING_THRESH);

  // Red LED ON if water is low OR either food hopper is low
  digitalWrite(PIN_RED_LED, (waterLow || anyFoodLow) ? HIGH : LOW);

  unsigned long now = millis();

  if (petNearby && !wasNearby && (now - lastApproachNoteMs > 10000UL)) {
    lastApproachNoteMs = now;
    Serial.println("[ULTRASONIC] Pet approached feeder (" + String(currentFrontCm, 1) + " cm) — waiting for AI...");
    statusLine = "PET NEAR";
  } else if (!petNearby && statusLine == "PET NEAR") {
    statusLine = "READY";
  }

  if (waterLow && (now - lastWaterAlertMs > ALERT_COOLDOWN_MS)) {
    lastWaterAlertMs = now;
    sendTelegram("PawPal Alert: Water bowl is LOW (raw=" + String(currentWaterRaw) + ")! Please refill.");
  }
}

// ============================================================================
// 7. DUAL-SERVO FEEDING LOGIC (CAT -> P18, DOG -> P14)
// ============================================================================
void feedPet(const String& petType, bool bypassCooldown = false) {
  bool isCat = petType.equalsIgnoreCase("CAT");
  bool isDog = petType.equalsIgnoreCase("DOG");
  if (!isCat && !isDog) {
    Serial.println("[FEED] Unknown class ignored: " + petType);
    beep(1, 60);
    return;
  }

  unsigned long now = millis();
  unsigned long& lastFeedMs = isCat ? lastCatFeedMs : lastDogFeedMs;
  int& servingsLeft         = isCat ? catServingsLeft : dogServingsLeft;
  unsigned long openMs      = isCat ? CAT_OPEN_MS : DOG_OPEN_MS;
  Servo& targetServo        = isCat ? catServo : dogServo;
  String label              = isCat ? "CAT" : "DOG";
  String foodName           = isCat ? "Cat Food" : "Dog Food";

  if (!bypassCooldown && lastFeedMs > 0 && (now - lastFeedMs < FEED_COOLDOWN_MS)) {
    unsigned long remainSec = (FEED_COOLDOWN_MS - (now - lastFeedMs)) / 1000UL;
    Serial.println("[FEED] " + label + " on cooldown (" + String(remainSec) + "s left). Skipping.");
    statusLine = label + " WAIT";
    return;
  }

  Serial.println("\n>>> [FEED] " + label + " detected! Opening " + foodName + " chute (" + String(openMs) + "ms) <<<");
  statusLine = "FEED " + label;
  digitalWrite(PIN_GREEN_LED, HIGH);
  beep(1, 150);

  // Open ONLY the matching servo (Cat = P18, Dog = P14)
  targetServo.write(SERVO_OPEN_ANGLE);
  delay(openMs);
  targetServo.write(SERVO_CLOSED_ANGLE);
  delay(400);

  lastFeedMs = millis();
  lastPetFed = label;
  if (servingsLeft > 0) servingsLeft--;

  statusLine = "READY";
  digitalWrite(PIN_GREEN_LED, LOW);
  beep(2, 80);

  String msg = "PawPal Fed " + label + " (" + foodName + ", " + String(openMs / 1000.0, 1) + "s).\n";
  msg += foodName + " servings left: " + String(servingsLeft);
  sendTelegram(msg);

  if (servingsLeft <= LOW_SERVING_THRESH) {
    beep(2, 100);
    sendTelegram("PawPal Alert: " + foodName + " hopper is LOW (" + String(servingsLeft) + " servings left)! Send /refill_" + (isCat ? String("cat") : String("dog")) + " after refilling.");
  }
}

// ============================================================================
// 8. STATUS & SELF-TEST
// ============================================================================
void printStatus() {
  Serial.println("\n========== PAWPAL v2 STATUS ==========");
  Serial.println("State:         " + statusLine);
  Serial.println("Last Fed:      " + lastPetFed);
  Serial.println("Cat Hopper:    " + String(catServingsLeft) + "/" + String(MAX_CAT_SERVINGS) + " servings");
  Serial.println("Dog Hopper:    " + String(dogServingsLeft) + "/" + String(MAX_DOG_SERVINGS) + " servings");
  Serial.print  ("Front Sensor:  ");
  if (currentFrontCm > 0) { Serial.print(currentFrontCm, 1); Serial.println(petNearby ? " cm [PET NEARBY!]" : " cm [Clear]"); }
  else                    { Serial.println("No echo / HC-SR04 not wired"); }
  Serial.print  ("Water Raw:     "); Serial.print(currentWaterRaw);
  Serial.println(waterLow ? " [LOW]" : " [OK]");
  Serial.println("Wi-Fi:         " + String(wifiConnected ? "Connected" : "Offline"));
  Serial.println("======================================");
}

void runSelfTest() {
  Serial.println("\n=== Running Dual-Servo Self-Test ===");
  Serial.println("1. Green LED ON...");
  digitalWrite(PIN_GREEN_LED, HIGH); delay(350); digitalWrite(PIN_GREEN_LED, LOW);
  Serial.println("2. Red LED ON...");
  digitalWrite(PIN_RED_LED, HIGH);   delay(350); digitalWrite(PIN_RED_LED, LOW);
  Serial.println("3. Active Buzzer...");
  beep(2, 100);
  Serial.println("4. Cat Food Servo (P18) sweep...");
  catServo.write(SERVO_OPEN_ANGLE); delay(600); catServo.write(SERVO_CLOSED_ANGLE); delay(300);
  Serial.println("5. Dog Food Servo (P14) sweep...");
  dogServo.write(SERVO_OPEN_ANGLE); delay(600); dogServo.write(SERVO_CLOSED_ANGLE); delay(300);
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
        s += "Cat Food: " + String(catServingsLeft) + "/" + String(MAX_CAT_SERVINGS) + " servings\n";
        s += "Dog Food: " + String(dogServingsLeft) + "/" + String(MAX_DOG_SERVINGS) + " servings\n";
        s += "Pet Nearby: " + String(petNearby ? "YES (" + String(currentFrontCm, 0) + "cm)" : "No") + "\n";
        s += "Water: " + String(waterLow ? "LOW!" : "OK") + " (" + String(currentWaterRaw) + ")\n";
        s += "Last Fed: " + lastPetFed;
        bot->sendMessage(chatId, s, "");
      } else if (text == "/feed_cat") {
        feedPet("CAT", true);
      } else if (text == "/feed_dog") {
        feedPet("DOG", true);
      } else if (text == "/refill_cat") {
        catServingsLeft = MAX_CAT_SERVINGS;
        bot->sendMessage(chatId, "Cat Food hopper reset to " + String(MAX_CAT_SERVINGS) + " servings!", "");
      } else if (text == "/refill_dog") {
        dogServingsLeft = MAX_DOG_SERVINGS;
        bot->sendMessage(chatId, "Dog Food hopper reset to " + String(MAX_DOG_SERVINGS) + " servings!", "");
      } else {
        bot->sendMessage(chatId, "Commands:\n/status\n/feed_cat\n/feed_dog\n/refill_cat\n/refill_dog", "");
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
  Serial2.begin(9600, SERIAL_8N1, PIN_CAM_RX, PIN_CAM_TX); // UART2 <- ESP32-CAM
  delay(500);

  Serial.println("\n==========================================");
  Serial.println("  PawPal v2 Dual-Hopper Feeder Booting    ");
  Serial.println("==========================================");

  pinMode(PIN_GREEN_LED, OUTPUT);
  pinMode(PIN_RED_LED,   OUTPUT);
  pinMode(PIN_BUZZER,    OUTPUT);
  pinMode(PIN_TRIG,      OUTPUT);
  pinMode(PIN_ECHO,      INPUT);
  pinMode(PIN_WATER,     INPUT);

  // Allocate separate PWM timers for both SG90 servos
  ESP32PWM::allocateTimer(0);
  ESP32PWM::allocateTimer(1);

  catServo.setPeriodHertz(50);
  catServo.attach(PIN_CAT_SERVO, 500, 2400);
  catServo.write(SERVO_CLOSED_ANGLE);

  dogServo.setPeriodHertz(50);
  dogServo.attach(PIN_DOG_SERVO, 500, 2400);
  dogServo.write(SERVO_CLOSED_ANGLE);

  // Wi-Fi + Telegram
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
    sendTelegram("PawPal v2 (Dual-Hopper) is online! Send /status, /feed_cat, /feed_dog, /refill_cat, or /refill_dog.");
  } else {
    Serial.println("\n[WIFI] Timed out — continuing offline.");
  }
#endif

  digitalWrite(PIN_GREEN_LED, HIGH);
  beep(1, 100);
  digitalWrite(PIN_GREEN_LED, LOW);

  Serial.println("\n--- SERIAL TEST COMMANDS (115200 baud) ---");
  Serial.println("  cat        -> Dispense Cat Food (P18, 1.2s)");
  Serial.println("  dog        -> Dispense Dog Food (P14, 2.5s)");
  Serial.println("  unknown    -> Reject unknown object");
  Serial.println("  selftest   -> Test LEDs, Buzzer & BOTH Servos");
  Serial.println("  status     -> Print all live readings");
  Serial.println("  refill_cat -> Reset Cat hopper counter");
  Serial.println("  refill_dog -> Reset Dog hopper counter");
  Serial.println("------------------------------------------\n");
}

void loop() {
  // 1. Listen for AI detections from ESP32-CAM (P16 RX2)
  if (Serial2.available()) {
    String camMsg = Serial2.readStringUntil('\n');
    camMsg.trim();
    if (camMsg.length() > 0) {
      Serial.println("[ESP32-CAM] Received: " + camMsg);
      feedPet(camMsg, false);
    }
  }

  // 2. Listen for Serial Monitor test commands
  if (Serial.available()) {
    String cmd = Serial.readStringUntil('\n');
    cmd.trim();
    cmd.toLowerCase();

    if (cmd == "cat")             feedPet("CAT", false);
    else if (cmd == "dog")        feedPet("DOG", false);
    else if (cmd == "unknown")    feedPet("UNKNOWN", false);
    else if (cmd == "selftest")   runSelfTest();
    else if (cmd == "status")     { checkSensors(); printStatus(); }
    else if (cmd == "refill_cat") { catServingsLeft = MAX_CAT_SERVINGS; Serial.println("Cat hopper refilled!"); }
    else if (cmd == "refill_dog") { dogServingsLeft = MAX_DOG_SERVINGS; Serial.println("Dog hopper refilled!"); }
  }

  // 3. Check front presence sensor & water level every 2 seconds
  if (millis() - lastSensorCheckMs > 2000) {
    lastSensorCheckMs = millis();
    checkSensors();
  }

  // 4. Poll Telegram every 2 seconds
  if (wifiConnected && (millis() - lastBotCheckMs > 2000)) {
    lastBotCheckMs = millis();
    handleTelegramMessages();
  }
}
