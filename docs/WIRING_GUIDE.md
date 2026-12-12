# PawPal — Wiring & Pinout Guide

This guide covers the complete hardware wiring for **PawPal** using:
- **ESP32 (38-pin, `P`-labeled)** — Main controller (sensors, servo, LCD, LEDs, buzzer, Telegram)
- **ESP32-CAM (OV2640 + MB programmer)** — On-device pet recognition (`cat`, `dog`, `unknown`)
- **5V 3A Power Adapter + 1000µF 16V Capacitor** — Shared stable power rail

---

## 1. Power Distribution (Read First!)

> **Important:** Do **NOT** power the MG996R servo from the ESP32's USB or `3V3` pin. The servo draws high current spikes that will brown-out and reset the ESP32.

```
[5V 3A Power Adapter]
   ├── (+5V) ──┬── [1000µF Capacitor (+ long leg)]
   │           ├── MG996R Servo (Red / VCC)
   │           ├── ESP32 DevKit V1 (VIN / 5V)
   │           ├── ESP32-CAM (5V)
   │           ├── I2C 16x2 LCD (VCC)
   │           └── HC-SR04 Ultrasonic (VCC)
   │
   └── (GND) ──┬── [1000µF Capacitor (- striped/short leg)]
               ├── MG996R Servo (Brown / GND)
               ├── ESP32 DevKit V1 (GND)
               ├── ESP32-CAM (GND)
               ├── I2C 16x2 LCD (GND)
               ├── HC-SR04 Ultrasonic (GND)
               ├── HX711 (GND)
               ├── Water Level Sensor (GND)
               ├── Active Buzzer (-)
               └── Red & Green LEDs (Cathode / short leg)
```

### Power Safety Rules
1. **Common Ground:** Every component and both ESP32 boards **must share the same GND rail**.
2. **Capacitor Polarity:** Connect the **1000µF 16V capacitor** across the breadboard `+5V` and `GND` rails close to the servo. The **white/gray stripe (shorter leg)** goes to **GND**.
3. **Flashing Safely:** When uploading code to either ESP32 over USB, **unplug the external 5V 3A adapter first** so you don't back-power your laptop USB port.

---

## 2. ESP32 (38-Pin, `P`-Labeled) Pinout Table

On 38-pin boards, **`P##` = `GPIO ##`** (for example, `P21` is `GPIO 21`, `P18` is `GPIO 18`). All chosen pins avoid strapping pins (`P0, P2, P5, P12, P15`), flash pins (`P6–P11`), and `ADC2` conflicts with Wi-Fi.

| Component | Component Pin | ESP32 38-Pin Label | Power | Notes |
|---|---|---|---|---|
| **ESP32-CAM (UART)** | `U0T` (TX / GPIO 1) | `P16` (RX2) | 5V (shared) | Sends `CAT`, `DOG`, etc. to main ESP32 |
| **ESP32-CAM (UART)** | `U0R` (RX / GPIO 3) | `P17` (TX2) | — | Optional (for main → CAM commands) |
| **SG90 Servo** | Signal (Orange/Yellow) | `P18` | **External 5V** | Must use 5V 3A rail + shared GND |
| **I2C 16x2 LCD** | `SDA` | `P21` | `5V` | Default ESP32 I2C SDA |
| **I2C 16x2 LCD** | `SCL` | `P22` | `5V` | Default ESP32 I2C SCL |
| **HX711 Load Cell** | `DT` (DOUT) | `P32` | `3.3V` | Power HX711 with **3.3V** for safe ESP32 logic |
| **HX711 Load Cell** | `SCK` | `P33` | `3.3V` | — |
| **HC-SR04 Ultrasonic** | `TRIG` | `P25` | `5V` | Output trigger pulse |
| **HC-SR04 Ultrasonic** | `ECHO` | `P26` | `5V` | **Tip:** Use a 1kΩ + 2kΩ voltage divider to step 5V ECHO down to 3.3V |
| **Water Level Sensor** | `S` (Signal) | `P34` | `3.3V` | **ADC1** pin — works while Wi-Fi is active |
| **Active Buzzer (5V)** | `+` (Long leg) | `P27` | — | `-` goes to `GND` |
| **Green LED** | Anode (`+` long leg) | `P19` | — | Put a **220Ω resistor** in series; short leg to `GND` |
| **Red LED** | Anode (`+` long leg) | `P23` | — | Put a **220Ω resistor** in series; short leg to `GND` |

---

## 3. Load Cell → HX711 Wiring

Solder the 4 load cell wires to the HX711 board:

| Load Cell Wire Color | HX711 Pin |
|---|---|
| **Red** | `E+` |
| **Black** | `E-` |
| **White** | `A-` |
| **Green** | `A+` |

*(If your scale readings go negative when pressing down, simply swap `A+` and `A-`, or negate the calibration factor in code.)*

---

## 4. ESP32-CAM Wiring Notes

- **During Programming:** Keep the ESP32-CAM plugged into its **MB programmer board** and connect via Micro-USB to your laptop. Do not connect `U0T`/`U0R` to the DevKit V1 while flashing.
- **During Operation:** You can either keep it on the MB board (powered via USB or 5V pin) or remove the MB board and power `5V` + `GND` from the 5V 3A rail, then connect:
  - `ESP32-CAM U0T (TX)` → `ESP32 DevKit V1 GPIO 16 (RX2)`
  - `ESP32-CAM GND` → `Common GND`
