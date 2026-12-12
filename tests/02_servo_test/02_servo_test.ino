/*
 * PawPal — Test 02: MG996R Servo Angle Finder
 * Board: ESP32 DevKit V1
 * Wiring:
 *   Servo Signal (Orange/Yellow) -> GPIO 18
 *   Servo VCC (Red)              -> External 5V 3A Adapter (+5V)
 *   Servo GND (Brown)            -> Common GND (shared with ESP32 GND)
 *   1000uF Capacitor             -> Across +5V and GND rails
 *
 * How to use:
 *   Open Serial Monitor at 115200 baud (Newline).
 *   Type an angle (0 to 180) and press Enter to move the chute gate.
 *   Note down your exact CLOSED and OPEN angles!
 */

#include <ESP32Servo.h>

const int SERVO_PIN = 18;
Servo chuteServo;
int currentAngle = 0;

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println("\n=== PawPal Test 02: MG996R Servo Test ===");

  chuteServo.setPeriodHertz(50);
  chuteServo.attach(SERVO_PIN, 500, 2400);

  // Quick visual test sweep on startup: 0 -> 90 -> 0 deg
  Serial.println("Running startup sweep: 0 -> 90 -> 0 deg...");
  chuteServo.write(0);
  delay(600);
  chuteServo.write(90);
  delay(800);
  chuteServo.write(0);
  delay(500);

  Serial.println("Servo ready at 0 deg!");
  Serial.println("Type an angle (0-180) and press Enter:");
}

void loop() {
  if (Serial.available()) {
    String input = Serial.readStringUntil('\n');
    input.trim();
    if (input.length() == 0) return;

    int angle = input.toInt();
    if (angle >= 0 && angle <= 180) {
      currentAngle = angle;
      chuteServo.write(currentAngle);
      Serial.print("Moved servo to: ");
      Serial.print(currentAngle);
      Serial.println(" deg");
    } else {
      Serial.println("Invalid angle. Enter a number between 0 and 180.");
    }
  }
}
