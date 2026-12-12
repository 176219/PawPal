/*
 * PawPal — Test 01b: 0.96" 128x64 I2C OLED (SSD1306) Scanner & Display Test
 * Board: NodeMCU ESP-32S (38-Pin)
 * Wiring (read the tiny labels printed on your OLED module!):
 *   OLED VCC -> 3V3 (Top Pin #19, col 24)
 *   OLED GND -> GND (Top Pin #2,  col 41)
 *   OLED SDA -> P21 (Bot Pin #14, col 29)
 *   OLED SCL -> P22 (Bot Pin #17, col 26)
 *
 * Libraries required:
 *   - Adafruit SSD1306
 *   - Adafruit GFX Library
 */

#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
#define OLED_RESET -1

Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println("\n=== PawPal Test 01b: 0.96\" OLED Test ===");

  Wire.begin(21, 22); // SDA = P21, SCL = P22

  // Scan I2C bus first (OLED is usually 0x3C or 0x3D)
  uint8_t oledAddr = 0;
  for (uint8_t addr = 1; addr < 127; addr++) {
    Wire.beginTransmission(addr);
    if (Wire.endTransmission() == 0) {
      Serial.print("Found I2C device at: 0x");
      if (addr < 16) Serial.print("0");
      Serial.println(addr, HEX);
      if (oledAddr == 0) oledAddr = addr;
    }
  }

  if (oledAddr == 0) {
    Serial.println("No OLED found! Check VCC (3V3), GND, SDA (P21), SCL (P22).");
    return;
  }

  if (!display.begin(SSD1306_SWITCHCAPVCC, oledAddr)) {
    Serial.println("SSD1306 allocation failed!");
    return;
  }

  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);

  display.setTextSize(2);
  display.setCursor(10, 4);
  display.println("PawPal AI");

  display.drawLine(0, 24, 128, 24, SSD1306_WHITE);

  display.setTextSize(1);
  display.setCursor(0, 32);
  display.println("Status: READY");
  display.setCursor(0, 44);
  display.println("Bowl: 0g | Water: OK");
  display.setCursor(0, 56);
  display.print("OLED Addr: 0x");
  display.println(oledAddr, HEX);

  display.display();
  Serial.println("OLED updated! You should see 'PawPal AI' on screen.");
}

void loop() {
  delay(1000);
}
