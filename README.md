# PawPal — AI Smart Pet Feeder with Pet Recognition

**v3 development** — Use [pawpal_v3](pawpal_v3/pawpal_v3.ino) and the
[Phase 8 bench guide](docs/PHASE8.md). This reconstruction simulates one cat gate
on main GPIO18. Dog and unknown detections cannot request a serving.
The older instructions below describe legacy hardware and firmware. The legacy
main sketch can physically move both servos, including during self-test.

An Embedded Systems & IoT smart pet feeder powered by a dual-ESP32 architecture:
- **ESP32-CAM (AI Thinker OV2640):** Runs an on-device **Edge Impulse** image classification model (`cat`, `dog`, `unknown`) and sends pet detections over UART (`9600` baud).
- **NodeMCU ESP-32S (38-Pin Main Controller):** Controls the food chute servo (`SG90`), reads bowl weight (`HX711` load cell), monitors kibble level (`HC-SR04` ultrasonic) and water level, drives status LEDs + buzzer + OLED/LCD display, and sends/receives **Telegram Bot** alerts & remote commands.

---

## Project Structure

```
PawPal/
├── pawpal_main/                  # Main ESP32 controller firmware
│   ├── pawpal_main.ino           # Full feeding state machine, sensors, Telegram & mock CLI
│   └── secrets.h.example         # Copy to secrets.h and add Wi-Fi & Telegram credentials
├── pawpal_cam/                   # ESP32-CAM AI inference firmware
│   └── pawpal_cam.ino            # Edge Impulse Cat/Dog/Unknown classifier + UART sender
├── tests/                        # Standalone Phase 1 hardware test sketches
│   ├── 01_lcd_scanner/
│   ├── 01b_oled_test/
│   ├── 02_servo_test/
│   ├── 03_loadcell_calibrate/
│   ├── 04_sensors_leds_buzzer/
│   └── 05_telegram_test/
├── docs/                         # Pinout diagrams & setup guides
│   ├── WIRING_GUIDE.md
│   ├── SETUP_GUIDE.md
│   ├── esp32_top_view_pinout.png
│   └── pawpal_wiring_diagram.png
└── PawPal_Materials_Checklist.docx
```

---

## Step-by-Step Build & Run Instructions

### 1. Software & Libraries Setup (Arduino IDE)
1. Install **Arduino IDE 2.x**.
2. Add the ESP32 Board Manager URL in **File → Preferences**:
   ```
   https://espressif.github.io/arduino-esp32/package_esp32_index.json
   ```
3. In **Boards Manager**, install **`esp32` by Espressif Systems**.
4. In **Library Manager**, install:
   - `HX711 Arduino Library` (by Bogdan Necula)
   - `ESP32Servo`
   - `LiquidCrystal I2C` (by Frank de Brabander)
   - `Adafruit SSD1306` & `Adafruit GFX Library`
   - `UniversalTelegramBot` (by Brian Lough)
   - `ArduinoJson` (by Benoit Blanchon)
5. Install the **Silicon Labs CP210x** USB-to-UART driver (for NodeMCU ESP-32S) and **CH340** driver (for ESP32-CAM-MB) if COM ports do not appear.

### 2. Hardware Wiring
- Follow [docs/WIRING_GUIDE.md](docs/WIRING_GUIDE.md), [docs/esp32_top_view_pinout.png](docs/esp32_top_view_pinout.png), and [docs/pawpal_wiring_diagram.png](docs/pawpal_wiring_diagram.png).
- **Important Safety Rules:**
  - Always **unplug the external 5V 3A adapter** (or disconnect the `+5V` rail wire when on USB) before uploading code over USB.
  - Bridge the top and bottom breadboard `GND` rails (**Common GND**).
  - Never connect anything to ESP32 flash pins (`SD2`, `SD3`, `CLK`, `SD0`, `SD1`) or pull `P12` HIGH at boot.

### 3. Configure Wi-Fi & Telegram Credentials
1. Open Telegram → message **`@BotFather`** → `/newbot` → copy your **HTTP API Token**, then press **Start** on your new bot.
2. Message **`@userinfobot`** → copy your numeric **`Id`** (`CHAT_ID`).
3. Copy `pawpal_main/secrets.h.example` to `pawpal_main/secrets.h` and fill in:
   - `WIFI_SSID` *(must be **2.4 GHz** Wi-Fi — ESP32 does not support 5 GHz)*
   - `WIFI_PASSWORD`
   - `BOT_TOKEN`
   - `CHAT_ID`

### 4. Upload Main Controller Firmware (`pawpal_main/pawpal_main.ino`)
1. Open `pawpal_main/pawpal_main.ino` in Arduino IDE.
2. Check **Tools** settings:
   - **Board:** `ESP32 Dev Module`
   - **Flash Mode:** `DIO`
   - **Flash Frequency:** `40MHz`
   - **Upload Speed:** `115200`
   - **Port:** your ESP32's COM port (e.g., `COM3`)
3. Temporarily unplug the `+5V` wire, click **Upload (→)**, and hold **`IO0` (BOOT)** when `Connecting...` appears until `Writing at 0x00001000...` begins.
4. Plug `+5V` back in and press **`EN`** (reset).

### 5. Mock Testing (Serial Monitor & Telegram)
Open **Serial Monitor** at **115200 baud** (`Newline`) and test with:
- `selftest` — Cycles Green LED, Red LED, Active Buzzer, SG90 Servo, and prints sensor readings
- `cat` — Simulates Cat detected (Green LED + beep + 1.2s timed dispense or 50g with load cell)
- `dog` — Simulates Dog detected (Green LED + beep + 2.5s timed dispense or 100g with load cell)
- `unknown` — Simulates unknown object (ignored, no food dispensed)
- `status` — Prints live HC-SR04 kibble distance, water level, and bowl weight

**Telegram Bot Commands:**
- `/status` — Live bowl weight, kibble level, water level, and last pet fed
- `/feed_cat` — Dispense a Cat portion remotely
- `/feed_dog` — Dispense a Dog portion remotely
- `/tare` — Zero the load cell scale

### 6. Train Edge Impulse AI & Flash ESP32-CAM (`pawpal_cam/pawpal_cam.ino`)
1. On **[edgeimpulse.com](https://edgeimpulse.com)**, create an Image Classification project (**Labeling method:** `One label per data item`).
2. Upload 50–100 photos each labeled **`cat`**, **`dog`**, and **`unknown`**.
3. **Impulse design:** `96×96` (`Fit shortest axis`) → `Image (RGB)` → `Transfer Learning (MobileNetV2 96x96 0.35)` with **Data augmentation** enabled.
4. **Deployment:** Select **Arduino library** with **Quantized (int8)** → click **Build** → download `.zip`.
5. In Arduino IDE: **Sketch → Include Library → Add .ZIP Library** and select the downloaded `.zip`.
6. Open `pawpal_cam/pawpal_cam.ino`:
   - **Board:** `AI Thinker ESP32-CAM`
   - **Partition Scheme:** `Huge APP (3MB No OTA/1MB SPIFFS)`
   - Upload via your **ESP32-CAM-MB** board using a **Micro-USB data cable**.
7. Test standalone at **9600 baud** (`DEBUG_SERIAL true`), then set `DEBUG_SERIAL false`, re-upload, and connect **`ESP32-CAM U0T (TX)` → `NodeMCU P16 (RX2)`** + shared `5V` & `GND`.
