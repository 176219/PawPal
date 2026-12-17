# Phase 8 · Cat-only controller and camera bench check

The local simulation uses one cat hopper and reserves main GPIO18 for a single
SG90. Leave main GPIO14 unused. Camera IO14 is still required for serial data.
The installed firmware remains the older dual-hopper simulation until an approved upload.

This is a proposed integration test. The previous device's Phase 8 checklist was unavailable.
Use **pawpal_v3** only. The old pawpal_main sketch can move both servos during self-test.

## What survived

The controller image identified itself as PawPal v3 [SIM]. It reported no motor movement, a
30-minute per-species cooldown after restart for previously used species, refusal on empty
inventory or storage faults, a departure requirement and a camera scan handshake. Its
messages name the commands below. These strings establish intent but do not recover
the source or prove the behavior of the flashed board.

The reconstructed controller uses a new Preferences namespace, pawpal_lab. Its initial
cat count is zero. An explicit simulated refill sets it to 10. The old dog slot is
retained only for storage compatibility. It never imports or overwrites pawpal_sim.
The status, history and timing are for simulation only. The eight-entry history records
accepted requests with uptime, not wall time. No sensor confirms a physical serving.

GPIO assignments, 30 cm approach, water threshold 800, low inventory at two, 0°/90° and
the 1200 ms cat hold come from the GitHub sketch. These are uncalibrated
starting values. The original firmware reported 400 ms opening and closing.
Three readings above 35 cm count as departure. Invalid readings
never count as departure. A single missed scan requires a clear approach before retry.

## Local verification

From the repository root, compile without uploading.

```
arduino-cli compile --fqbn esp32:esp32:esp32 pawpal_v3
zig c++ -std=c++11 -nostdlib++ tests/v3.cpp -o v3test.exe
.\v3test.exe
```

Without local settings the build is offline. Run tools/Set-Wifi.ps1 in PowerShell 7
to save Wi-Fi settings for a future local build. The ignored wifi_local.h contains
recoverable credentials. Keep this file and compiled binaries private. It overrides
the network name and password in secrets.h. For Telegram, copy pawpal_main/secrets.h.example
to pawpal_v3/secrets.h locally and supply fresh settings. Dependencies are ArduinoJson
6.21.5 and UniversalTelegramBot 1.3.0. The worker requires Wi-Fi, synchronized time,
a trusted Telegram TLS chain and a matching chat ID. Requests older than 30 seconds
are discarded. Network availability does not gate local simulation.
Never commit a flash backup or a secrets file.

## Bench sequence for later approval

1. Leave motors disconnected. Establish which firmware is running from the USB boot
   banner at 115200. Opening a serial monitor may reset the board. Do not run selftest
   on the old GitHub firmware. No firmware upload is part of these checks.
2. Start with status, faults, history and calibration. The first three should be read-only.
   Compare the actual output with the reconstruction before changing stored counters.
3. With power removed, check the ultrasonic wiring. TRIG goes to GPIO25. ECHO goes
   through 10 kΩ to GPIO26, with two 10 kΩ in series from that junction to common GND.
   No direct 5 V input. Water is GPIO34 with a 3.3 V-compatible signal. Check known
   distances and wet/dry readings before trusting thresholds.
4. Green GPIO19 and red GPIO23 each need their own current limiter. Leave bare LEDs
   disconnected. The reconstruction defaults ledsWired and buzzerWired to false.
   The optional buzzer signal is GPIO27. Self-test never drives GPIO18 or GPIO14.
5. The original camera printed [CAM] Waiting for SCAN over COM11 at 115200.
   The USB debug port does not carry scans. Both firmware images configure a second
   UART at 9600 8N1. With power off connect main GPIO17 to CAM IO13, CAM IO14 to
   main GPIO16 and GND to GND. Leave the microSD slot empty. Do not connect
   the two boards' 5V rails together. If the MB covers these pins, use a breakout
   or separate jumper leads from verified MB 5V and ground sockets to the camera's
   matching supply pins. Use a second camera ground pin for the main board.
   Do not use an unlabeled socket. With only power jumpers, COM11 has no debug link.
   P5 uses a nonzero eight-digit uppercase hex ID and CRC-8 polynomial 0x07
   over the first 14 ASCII bytes including the final colon. The example scan is
   P5:00000001:S:6B. Confirm ACK and results live. The old GitHub camera firmware
   instead sends CAT/DOG and requires legacyCamera=true.
6. Keep the cat counter empty for the first camera test. Start with a clear sensor
   above 35 cm. Present a clear cat image to the lens, then hold a target 15–25 cm
   from the ultrasonic sensor. Monitor the main controller at 115200 for the scan,
   classification or timeout. A CAT result should report an empty hopper.
   Move the target away before testing a dog and an empty scene. Confirm the
   classifier does not return CAT for either scene before enabling real motion.
   On the cat-only simulation, use refill_cat, then cat. After idle, repeat cat
   or /feed_cat and expect cooldown. Verify dog, unknown, /feed_dog and /refill_dog
   leave history and inventory unchanged. /refill_cat resets only the cat count
   without clearing cooldown. Telegram also accepts /status, /faults and /history.
7. Observe one automatic request per approach, none after a missing echo or unknown
   class, and no second request until departure. Reboot with motors disconnected
   and confirm inventory and cooldown. Test offline before any physical gate trial.

## Servo hold point

The default build cannot move a servo. Before using a motor build,
confirm the supply voltage, current under load and power path for the actual SG90 units.
Do not assume the ESP32 USB passthrough can supply them. Verify common ground and
polarity with power off. Start with one unlinked servo, empty hopper and a verified
safe travel range. The only servo signal is main GPIO18. Verify closed
position before fitting a flap. No gate travel or portion size has been measured.

### Single-servo bench build

Use ESP32 Arduino core 3.0.7. This command compiles only. Do not upload until the
board, supply path and mechanical setup have been confirmed.

```
arduino-cli compile --fqbn esp32:esp32:esp32 --build-property "compiler.cpp.extra_flags=-MMD -c -DPAWPAL_SERVO=1" pawpal_v3
```

The motor variant uses its own pawpal_cat inventory. It boots disarmed and sends
no PWM at startup. It has no position feedback. Confirm mechanically that a loss
of power or PWM cannot leave the chute open. Keep the hopper empty during calibration.
Use the local serial console at 115200, one line at a time.

1. Check status and calibration. Confirm the CAT banner and DISARMED state.
2. With the horn unlinked, check_closed requests the closed endpoint for 400 ms.
   check_open requests the open endpoint for 1600 ms and closed for 400 ms,
   then releases PWM. Both commands cause real movement even while disarmed.
   Endpoints are nominal values mapped to 1000–2000 microseconds in CatServo.h.
   Adjust catGate in Feeder.h only after measuring actual travel. Verify that
   the gate stays closed after PWM is released. No counters change in this test.
3. Keep automatic operation disabled until classification and travel are verified.
   After a physical refill, refill_cat sets the estimate to 10. With the sensor
   clear, arm enables camera, serial and configured Telegram cat requests.
   disarm blocks new requests and asks an active gate to close. Only local serial
   can arm, disarm or calibrate. A reset requires another explicit arm.
4. Requests are recorded before PWM starts. A failed or interrupted cycle may
   lower the estimate without dispensing. Check the hardware before reconciling.

Host tests use mock PWM calls only. Compile tests/cat_servo.cpp like tests/v3.cpp
with -DPAWPAL_SERVO=0 and again with -DPAWPAL_SERVO=1. These checks cannot
verify the power path, gate motion or the amount of food released.
