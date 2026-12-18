# PawPal v3 camera

Open `pawpal_cam_v3.ino` in Arduino IDE. Select AI Thinker ESP32-CAM
(ESP32 Arduino core 3.0.7, PSRAM, 3 MB app). Install the project-specific
PawPal-project-1_inferencing 1.0.5 Arduino library from Edge Impulse.
The library and flash backups are local to the development PC.

To build the dual-core version with the library installed, run from
the repository root:

```powershell
arduino-cli compile --fqbn esp32:esp32:esp32cam --build-property "build.extra_libs=-Wl,--wrap=esp_nn_conv_s8_opt" pawpal_cam_v3
```

Without the linker flag the original single-core ESP-NN kernel is used.
The dual-core path shares read-only weights and splits eligible 1×1
convolutions into disjoint rows. No input, model or threshold changes
are needed. The helper runs on core 0. Only one caller may run inference.

## Standalone timing

Seat the isolated camera on the MB with power off, then connect USB.
Open Serial Monitor at 115200 and send lowercase `b`. Three frames run
locally without sending a classification to the feeder. Each line reports
capture plus resizing, classifier time, total time and the top score.
Measure the sum of two consecutive confident frames for a first estimate
of scan time. Confirm the actual delay with the controller's [SCAN] logs.
Send `v` instead to also run the original kernel on each identical input
and compare all class scores. Check for a nonzero split count and
`exact=1` on each frame. Keep the main controller disconnected during
these USB tests.

## Feeder link

Use the wiring in ../docs/PHASE8.md. The main board uses P5 requests
at 9600 baud, with the camera receiving on IO13 and sending on IO14.
Leave the microSD slot empty. Keep legacyCamera false. A new request
resets the confirmation count. Two consecutive matching frames at 75%
or higher are required. Low confidence and unknown labels never yield a cat
result. The main controller still checks proximity, arming and cooldown.

## Camera-only measurements, 18 December 2026

On the isolated AI Thinker camera, three comparisons using a cat photo
gave identical scores across all three labels on each input. The dual-core
kernel split 34 operations per frame. Times are in milliseconds.

| Frame | Capture and resize | Original inference | Dual-core inference | Dual-core total |
| --- | ---: | ---: | ---: | ---: |
| 1 | 141 | 3346 | 2623 | 2764 |
| 2 | 110 | 3346 | 2624 | 2734 |
| 3 | 111 | 3316 | 2618 | 2729 |

A separate three-frame run without reference comparisons took 2742,
2744 and 2742 ms. All six optimized frames returned cat at 99.6%.
This measures one photo only. Allow about 5.5 s for two matching frames
and verify the P5 scan end to end after reconnecting. The 12 s controller
deadline still applies. A fourth frame may exceed it on a slow scan.

The tested application is saved locally as `CameraBackup/v3-dual.bin`
at offset 0x10000. SHA-256:
`7833AF7C889C1DF19CF540EB12876EDC9A1A66C8DC7CE948F48349FFD9025828`.
The test build used a local subset of the exported library, retaining the
model's six operators, and linked the wrap flag alongside ESP32 core
3.0.7 defaults. The full-library CLI command above is for rebuilding and
has not been independently timed.
