/*
 * PawPal — Test 04: Ultrasonic (HC-SR04), Water Sensor, LEDs & Active Buzzer
 * Board: ESP32 DevKit V1
 * Wiring:
 *   HC-SR04 TRIG -> GPIO 25
 *   HC-SR04 ECHO -> GPIO 26 (recommended: 1k/2k voltage divider from 5V to 3.3V)
 *   Water Signal -> GPIO 34 (ADC1 - Wi-Fi safe)
 *   Green LED    -> GPIO 19 (via 220 ohm resistor to GND)
 *   Red LED      -> GPIO 23 (via 220 ohm resistor to GND)
 *   Buzzer (+)   -> GPIO 27 (active 5V buzzer; - to GND)
 */

const int TRIG_PIN   = 25;
const int ECHO_PIN   = 26;
const int WATER_PIN  = 34;
const int GREEN_LED  = 19;
const int RED_LED    = 23;
const int BUZZER_PIN = 27;

float readDistanceCm() {
  digitalWrite(TRIG_PIN, LOW);
  delayMicroseconds(2);
  digitalWrite(TRIG_PIN, HIGH);
  delayMicroseconds(10);
  digitalWrite(TRIG_PIN, LOW);

  long duration = pulseIn(ECHO_PIN, HIGH, 30000); // 30ms timeout (~5m max)
  if (duration == 0) return -1.0;
  return (duration * 0.0343f) / 2.0f;
}

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println("\n=== PawPal Test 04: Sensors, LEDs & Buzzer ===");

  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);
  pinMode(WATER_PIN, INPUT);
  pinMode(GREEN_LED, OUTPUT);
  pinMode(RED_LED, OUTPUT);
  pinMode(BUZZER_PIN, OUTPUT);

  // Quick LED + Buzzer startup check
  Serial.println("Testing Green LED...");
  digitalWrite(GREEN_LED, HIGH); delay(400); digitalWrite(GREEN_LED, LOW);

  Serial.println("Testing Red LED...");
  digitalWrite(RED_LED, HIGH);   delay(400); digitalWrite(RED_LED, LOW);

  Serial.println("Testing Buzzer (short beep)...");
  digitalWrite(BUZZER_PIN, HIGH); delay(150); digitalWrite(BUZZER_PIN, LOW);

  Serial.println("Reading sensors every second (note FULL vs EMPTY values):");
}

void loop() {
  float distanceCm = readDistanceCm();
  int waterRaw = analogRead(WATER_PIN); // 0 to 4095 on ESP32

  Serial.print("Kibble Distance: ");
  if (distanceCm < 0) {
    Serial.print("No echo");
  } else {
    Serial.print(distanceCm, 1);
    Serial.print(" cm");
  }

  Serial.print("  |  Water Sensor Raw: ");
  Serial.println(waterRaw);

  // Blink green LED softly on each reading
  digitalWrite(GREEN_LED, HIGH);
  delay(100);
  digitalWrite(GREEN_LED, LOW);

  delay(900);
}
