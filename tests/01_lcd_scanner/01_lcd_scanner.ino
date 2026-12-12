/*
 * PawPal — Test 01: I2C 16x2 LCD Scanner & Display Test
 * Board: ESP32 DevKit V1
 * Wiring:
 *   LCD SDA -> GPIO 21
 *   LCD SCL -> GPIO 22
 *   LCD VCC -> 5V
 *   LCD GND -> GND
 */

#include <Wire.h>
#include <LiquidCrystal_I2C.h>

uint8_t foundAddress = 0;

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println("\n=== PawPal Test 01: I2C LCD Scanner ===");

  Wire.begin(21, 22); // SDA = 21, SCL = 22

  Serial.println("Scanning I2C bus...");
  for (uint8_t addr = 1; addr < 127; addr++) {
    Wire.beginTransmission(addr);
    if (Wire.endTransmission() == 0) {
      Serial.print("Found I2C device at address: 0x");
      if (addr < 16) Serial.print("0");
      Serial.println(addr, HEX);
      if (foundAddress == 0) foundAddress = addr;
    }
  }

  if (foundAddress == 0) {
    Serial.println("No I2C device found! Check SDA (GPIO 21), SCL (GPIO 22), 5V, and GND.");
    return;
  }

  Serial.print("Initializing 16x2 LCD at 0x");
  Serial.println(foundAddress, HEX);

  LiquidCrystal_I2C lcd(foundAddress, 16, 2);
  lcd.init();
  lcd.backlight();
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("PawPal Ready!");
  lcd.setCursor(0, 1);
  lcd.print("I2C Addr: 0x");
  lcd.print(foundAddress, HEX);

  Serial.println("LCD updated! If text is faint or invisible, turn the blue potentiometer on the back of the LCD.");
}

void loop() {
  delay(1000);
}
