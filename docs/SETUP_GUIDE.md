# PawPal — Arduino IDE & Telegram Setup Guide

Follow these steps once Arduino IDE finishes installing.

---

## 0. Save C: Drive Space (Important!)

Since your `C:` drive is full and `D:` has 80+ GB free:
1. In **Arduino IDE → File → Preferences**, set **Sketchbook location** to:
   ```
   D:\Arduino
   ```
2. If installing the ESP32 board package fails due to low `C:` space, you can also relocate Arduino's `Arduino15` data folder to `D:\Arduino15` by editing `C:\Users\KLENT\.arduinoIDE\arduino-cli.yaml` (let me know if you want me to set that up for you!).

---

## 1. Install ESP32 Board Support in Arduino IDE

1. Open **Arduino IDE**.
2. Go to **File → Preferences**.
3. In **Additional boards manager URLs**, paste:
   ```
   https://espressif.github.io/arduino-esp32/package_esp32_index.json
   ```
4. Click **OK**.
5. Open **Boards Manager** (left sidebar icon) → search **`esp32`** → install **`esp32` by Espressif Systems**.

### Selecting the Right Board When Uploading
- For **ESP32 DevKit V1**: Select **Tools → Board → esp32 → DOIT ESP32 DEVKIT V1** (or `ESP32 Dev Module`).
- For **ESP32-CAM**: Select **Tools → Board → esp32 → AI Thinker ESP32-CAM**.

*(If your laptop doesn't detect a COM port when plugging in an ESP32, install the **CP210x** or **CH340** USB-to-Serial driver depending on the chip on your board.)*

---

## 2. Install Required Libraries

Open **Library Manager** (left sidebar book icon) and install each of these:

| Library Name | Author | Used For |
|---|---|---|
| **HX711 Arduino Library** | Bogdan Necula (`bogde`) | Load cell weight reading |
| **ESP32Servo** | Kevin Harrington / John K. Bennett | MG996R servo control |
| **LiquidCrystal I2C** | Frank de Brabander | 16x2 I2C LCD display |
| **UniversalTelegramBot** | Brian Lough | Sending & receiving Telegram messages |
| **ArduinoJson** | Benoit Blanchon | Required by UniversalTelegramBot |

---

## 3. Create Your Telegram Bot (Takes 2 Minutes)

1. Open **Telegram** on your phone or PC.
2. Search for **`@BotFather`** (verified blue checkmark) and tap **Start**.
3. Send `/newbot`.
4. Choose a **display name** (e.g., `PawPal Feeder`).
5. Choose a **username** ending in `bot` (e.g., `klent_pawpal_bot`).
6. `@BotFather` will reply with your **HTTP API Token** (looks like `123456789:ABCdefGHIjklMNO...`). **Copy and save this token.**
7. **Important:** Open your new bot's chat and press **Start** (a bot cannot message you until you message it first!).

### Get Your Chat ID
1. Search for **`@userinfobot`** or **`@RawDataBot`** in Telegram and press **Start**.
2. Copy the numeric **`Id`** (e.g., `1234567890`). That is your `TELEGRAM_CHAT_ID`.

---

## 4. Recommended Testing Order (Phase 1)

Run the sketches inside `D:\PawPal\tests\` one by one on your **ESP32 DevKit V1** (Serial Monitor baud rate: **115200**):

1. `tests/01_lcd_scanner/01_lcd_scanner.ino` — Finds your LCD I2C address (`0x27` or `0x3F`) and displays a welcome message.
2. `tests/02_servo_test/02_servo_test.ino` — Lets you type angles in Serial Monitor to find your chute's `CLOSED` and `OPEN` angles.
3. `tests/03_loadcell_calibrate/03_loadcell_calibrate.ino` — Tares the bowl and calculates your exact HX711 `CALIBRATION_FACTOR`.
4. `tests/04_sensors_leds_buzzer/04_sensors_leds_buzzer.ino` — Prints live HC-SR04 kibble distance and Water sensor values while cycling LEDs and buzzer.
5. `tests/05_telegram_test/05_telegram_test.ino` — Connects to Wi-Fi and verifies Telegram alerts + `/status` command.

Write down your calibration values from these tests—we'll plug them straight into the final `pawpal_main` firmware!
