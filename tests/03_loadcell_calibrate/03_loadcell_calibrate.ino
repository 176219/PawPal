/*
 * PawPal — Test 03: HX711 Load Cell Calibration
 * Board: ESP32 DevKit V1
 * Wiring:
 *   HX711 DT  -> GPIO 32
 *   HX711 SCK -> GPIO 33
 *   HX711 VCC -> 3.3V
 *   HX711 GND -> GND
 *
 * How to calibrate:
 *   1. Put your EMPTY food bowl on the load cell.
 *   2. Open Serial Monitor (115200 baud) and type 't' to TARE (zero) the scale.
 *   3. Place a KNOWN weight in the bowl (e.g., 100g, or a phone whose weight you know).
 *   4. Type the weight in grams (e.g., '100') and press Enter.
 *   5. The sketch will calculate and print your CALIBRATION_FACTOR. Save that number!
 */

#include <HX711.h>

const int HX711_DT_PIN  = 32;
const int HX711_SCK_PIN = 33;

HX711 scale;
float calibrationFactor = 1.0; // Will be updated after you enter a known weight
bool isCalibrated = false;

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println("\n=== PawPal Test 03: HX711 Load Cell Calibration ===");

  scale.begin(HX711_DT_PIN, HX711_SCK_PIN);

  Serial.println("Waiting for HX711...");
  while (!scale.is_ready()) {
    delay(100);
  }

  scale.set_scale();
  scale.tare();
  Serial.println("Scale tared with empty bowl.");
  Serial.println("Commands:");
  Serial.println("  't'       -> Tare (zero) the scale");
  Serial.println("  '<grams>' -> Place known weight and enter its grams (e.g., 100)");
}

void loop() {
  if (Serial.available()) {
    String input = Serial.readStringUntil('\n');
    input.trim();

    if (input.equalsIgnoreCase("t")) {
      scale.tare();
      Serial.println(">> Tared!");
    } else if (input.length() > 0) {
      float knownGrams = input.toFloat();
      if (knownGrams > 0.0) {
        double rawAvg = scale.get_value(15); // Reading minus tare offset
        calibrationFactor = rawAvg / knownGrams;
        scale.set_scale(calibrationFactor);
        isCalibrated = true;

        Serial.println("----------------------------------------");
        Serial.print("Known weight:       "); Serial.print(knownGrams); Serial.println(" g");
        Serial.print("Raw average:        "); Serial.println(rawAvg, 2);
        Serial.print("CALIBRATION_FACTOR: "); Serial.println(calibrationFactor, 4);
        Serial.println("Save this CALIBRATION_FACTOR for PawPal!");
        Serial.println("----------------------------------------");
      }
    }
  }

  if (scale.is_ready()) {
    if (isCalibrated) {
      float grams = scale.get_units(5);
      Serial.print("Weight: ");
      Serial.print(grams, 1);
      Serial.println(" g");
    } else {
      long raw = scale.get_value(5);
      Serial.print("Raw (tared): ");
      Serial.println(raw);
    }
  }
  delay(500);
}
