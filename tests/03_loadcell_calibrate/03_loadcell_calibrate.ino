/*
 * PawPal — ESP32-Safe HX711 Load Cell Tester & Calibrator
 * (Uses explicit 2us clock pulses + interrupt protection to fix the
 *  famous ESP32 240MHz HX711 shiftIn() timing/sleep bug!)
 *
 * Wiring (NodeMCU ESP-32S 38-Pin):
 *   HX711 VCC -> 3V3 (Top #19, Antenna corner)
 *   HX711 GND -> GND (Bot #19, Antenna corner)
 *   HX711 DT  -> P32 (Top #13, 7th pin from Antenna)
 *   HX711 SCK -> P33 (Top #12, 8th pin from Antenna)
 */

const int PIN_DT  = 32;
const int PIN_SCK = 33;

long  tareOffset        = 0;
float calibrationFactor = 420.0; // Default starting estimate for 5kg load cell

// Bulletproof ESP32-safe 24-bit HX711 read (gain 128, channel A)
long readHX711Raw() {
  // Wait until HX711 pulls DT LOW (max 500ms timeout)
  unsigned long start = millis();
  while (digitalRead(PIN_DT) == HIGH) {
    if (millis() - start > 500) return 0x7FFFFFFF; // Timeout sentinel
    yield();
  }

  uint32_t value = 0;
  // Critical section: prevent ESP32 FreeRTOS from pausing SCK HIGH (>60us = HX711 sleep!)
  noInterrupts();
  for (int i = 0; i < 24; i++) {
    digitalWrite(PIN_SCK, HIGH);
    delayMicroseconds(2);
    value = (value << 1) | digitalRead(PIN_DT);
    digitalWrite(PIN_SCK, LOW);
    delayMicroseconds(2);
  }
  // 25th pulse sets Channel A, Gain 128 for next conversion
  digitalWrite(PIN_SCK, HIGH);
  delayMicroseconds(2);
  digitalWrite(PIN_SCK, LOW);
  delayMicroseconds(2);
  interrupts();

  // Sign-extend 24-bit two's complement to 32-bit signed long
  if (value & 0x800000) {
    value |= 0xFF000000;
  }
  return (long)value;
}

long readHX711Average(int samples = 10) {
  long sum = 0;
  int valid = 0;
  for (int i = 0; i < samples; i++) {
    long v = readHX711Raw();
    if (v != 0x7FFFFFFF) {
      sum += v;
      valid++;
    }
    delay(5);
  }
  if (valid == 0) return 0x7FFFFFFF;
  return sum / valid;
}

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println("\n=== PawPal ESP32-Safe HX711 Tester ===");

  pinMode(PIN_DT, INPUT);
  pinMode(PIN_SCK, OUTPUT);

  // Power-cycle reset the HX711 chip cleanly (>60us HIGH then LOW)
  digitalWrite(PIN_SCK, HIGH);
  delayMicroseconds(100);
  digitalWrite(PIN_SCK, LOW);
  delay(200);

  Serial.print("Waiting for HX711...");
  long first = readHX711Raw();
  while (first == 0x7FFFFFFF) {
    Serial.print(".");
    delay(200);
    first = readHX711Raw();
  }
  Serial.println(" CONNECTED!");

  // Discard first 3 settling readings, then tare
  for (int i = 0; i < 3; i++) readHX711Raw();
  tareOffset = readHX711Average(15);

  Serial.print("Initial Tare Offset: ");
  Serial.println(tareOffset);
  Serial.println("Commands: 't' = zero | '<grams>' = calibrate (e.g. 190)\n");
}

void loop() {
  if (Serial.available()) {
    String input = Serial.readStringUntil('\n');
    input.trim();

    if (input.equalsIgnoreCase("t")) {
      tareOffset = readHX711Average(15);
      Serial.print("\n>>> ZEROED! New offset = ");
      Serial.println(tareOffset);
    } else if (input.length() > 0) {
      float knownGrams = input.toFloat();
      if (knownGrams > 0.0) {
        long avg = readHX711Average(20);
        if (avg != 0x7FFFFFFF) {
          long diff = avg - tareOffset;
          if (labs(diff) < 50) {
            Serial.println("\n[!] Bar didn't flex enough! Hang arrow end off edge & point DOWN.\n");
          } else {
            calibrationFactor = (float)diff / knownGrams;
            Serial.println("\n========================================");
            Serial.print("Calibrated with:    "); Serial.print(knownGrams, 1); Serial.println(" g");
            Serial.print("CALIBRATION_FACTOR: "); Serial.println(calibrationFactor, 4);
            Serial.println("========================================\n");
          }
        }
      }
    }
  }

  long adc = readHX711Average(5);
  if (adc == 0x7FFFFFFF) {
    Serial.println("[HX711] Timeout (DT stayed HIGH — check wiring)");
  } else {
    long tared = adc - tareOffset;
    float grams = tared / calibrationFactor;
    if (fabs(grams) < 0.8) grams = 0.0;

    Serial.print("ADC: ");
    Serial.print(adc);
    Serial.print("  |  Tared: ");
    Serial.print(tared);
    Serial.print("  |  Weight: ");
    Serial.print(grams, 1);
    Serial.println(" g");
  }
  delay(250);
}
