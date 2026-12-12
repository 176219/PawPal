/*
 * ============================================================================
 * PawPal — ESP32-CAM Pet Recognition Firmware (Edge Impulse AI)
 * Board: AI Thinker ESP32-CAM (OV2640 + MB Programmer Board)
 * ============================================================================
 *
 * Arduino IDE Settings when uploading:
 *   - Board: AI Thinker ESP32-CAM
 *   - Partition Scheme: Huge APP (3MB No OTA/1MB SPIFFS)
 *   - PSRAM: Enabled (default on AI Thinker ESP32-CAM)
 *
 * Wiring to Main NodeMCU ESP-32S (after uploading):
 *   - ESP32-CAM 5V       -> Top +5V rail (5V 3A adapter)
 *   - ESP32-CAM GND      -> Common GND rail
 *   - ESP32-CAM U0T (TX) -> NodeMCU P16 (RX2, Left side col 35)
 *
 * Protocol:
 *   - Sends "CAT\n" or "DOG\n" at 9600 baud when detected with >= 75% confidence
 *     for 2 consecutive frames.
 */

#include <PawPal-project-1_inferencing.h>
#include "edge-impulse-sdk/dsp/image/image.hpp"
#include "esp_camera.h"

// Set to true while testing ESP32-CAM alone on your PC (prints live % scores).
// Set to false when wired to the main NodeMCU ESP-32S (sends ONLY "CAT" or "DOG").
#define DEBUG_SERIAL          true

// AI Detection Tuning
const float CONFIDENCE_THRESHOLD = 0.75f;  // Require >= 75% confidence
const int   REQUIRED_STREAK      = 2;      // Require 2 consecutive matching frames
const unsigned long SEND_COOLDOWN_MS = 5000UL; // Wait 5s between UART triggers

// AI Thinker ESP32-CAM Pinout
#define PWDN_GPIO_NUM     32
#define RESET_GPIO_NUM    -1
#define XCLK_GPIO_NUM      0
#define SIOD_GPIO_NUM     26
#define SIOC_GPIO_NUM     27

#define Y9_GPIO_NUM       35
#define Y8_GPIO_NUM       34
#define Y7_GPIO_NUM       39
#define Y6_GPIO_NUM       36
#define Y5_GPIO_NUM       21
#define Y4_GPIO_NUM       19
#define Y3_GPIO_NUM       18
#define Y2_GPIO_NUM        5
#define VSYNC_GPIO_NUM    25
#define HREF_GPIO_NUM     23
#define PCLK_GPIO_NUM     22

#define EI_CAMERA_RAW_FRAME_BUFFER_COLS  320
#define EI_CAMERA_RAW_FRAME_BUFFER_ROWS  240
#define EI_CAMERA_FRAME_BYTE_SIZE        3

static bool is_initialised = false;
uint8_t *snapshot_buf = nullptr;

String lastDetectedLabel = "";
int    matchStreak       = 0;
unsigned long lastSendMs = 0;

static camera_config_t camera_config = {
    .pin_pwdn       = PWDN_GPIO_NUM,
    .pin_reset      = RESET_GPIO_NUM,
    .pin_xclk       = XCLK_GPIO_NUM,
    .pin_sscb_sda   = SIOD_GPIO_NUM,
    .pin_sscb_scl   = SIOC_GPIO_NUM,

    .pin_d7         = Y9_GPIO_NUM,
    .pin_d6         = Y8_GPIO_NUM,
    .pin_d5         = Y7_GPIO_NUM,
    .pin_d4         = Y6_GPIO_NUM,
    .pin_d3         = Y5_GPIO_NUM,
    .pin_d2         = Y4_GPIO_NUM,
    .pin_d1         = Y3_GPIO_NUM,
    .pin_d0         = Y2_GPIO_NUM,
    .pin_vsync      = VSYNC_GPIO_NUM,
    .pin_href       = HREF_GPIO_NUM,
    .pin_pclk       = PCLK_GPIO_NUM,

    .xclk_freq_hz   = 20000000,
    .ledc_timer     = LEDC_TIMER_0,
    .ledc_channel   = LEDC_CHANNEL_0,

    .pixel_format   = PIXFORMAT_JPEG,
    .frame_size     = FRAMESIZE_QVGA,
    .jpeg_quality   = 12,
    .fb_count       = 1,
    .fb_location    = CAMERA_FB_IN_PSRAM,
    .grab_mode      = CAMERA_GRAB_WHEN_EMPTY,
};

bool ei_camera_init(void) {
    if (is_initialised) return true;

    esp_err_t err = esp_camera_init(&camera_config);
    if (err != ESP_OK) {
        if (DEBUG_SERIAL) Serial.printf("[CAM] Init failed (0x%x)\n", err);
        return false;
    }

    is_initialised = true;
    return true;
}

bool ei_camera_capture(uint32_t img_width, uint32_t img_height, uint8_t *out_buf) {
    if (!is_initialised) return false;

    camera_fb_t *fb = esp_camera_fb_get();
    if (!fb) return false;

    bool converted = fmt2rgb888(fb->buf, fb->len, PIXFORMAT_JPEG, snapshot_buf);
    esp_camera_fb_return(fb);
    if (!converted) return false;

    if ((img_width != EI_CAMERA_RAW_FRAME_BUFFER_COLS) ||
        (img_height != EI_CAMERA_RAW_FRAME_BUFFER_ROWS)) {
        ei::image::processing::crop_and_interpolate_rgb888(
            out_buf,
            EI_CAMERA_RAW_FRAME_BUFFER_COLS,
            EI_CAMERA_RAW_FRAME_BUFFER_ROWS,
            out_buf,
            img_width,
            img_height
        );
    }
    return true;
}

static int ei_camera_get_data(size_t offset, size_t length, float *out_ptr) {
    size_t pixel_ix = offset * 3;
    for (size_t i = 0; i < length; i++) {
        // Swap BGR -> RGB
        out_ptr[i] = (snapshot_buf[pixel_ix + 2] << 16) +
                     (snapshot_buf[pixel_ix + 1] << 8) +
                     snapshot_buf[pixel_ix];
        pixel_ix += 3;
    }
    return 0;
}

void setup() {
    // 9600 baud matches Serial2 (P16 RX2) on pawpal_main.ino
    Serial.begin(9600);
    delay(1000);

    if (DEBUG_SERIAL) {
        Serial.println("\n=== PawPal ESP32-CAM AI Starting ===");
    }

    if (!ei_camera_init()) {
        if (DEBUG_SERIAL) Serial.println("[CAM] Camera init FAILED! Check ribbon cable.");
        return;
    }

    size_t bufSize = EI_CAMERA_RAW_FRAME_BUFFER_COLS * EI_CAMERA_RAW_FRAME_BUFFER_ROWS * EI_CAMERA_FRAME_BYTE_SIZE;
    snapshot_buf = (uint8_t*)ps_malloc(bufSize);
    if (!snapshot_buf) {
        snapshot_buf = (uint8_t*)malloc(bufSize);
    }

    if (!snapshot_buf) {
        if (DEBUG_SERIAL) Serial.println("[CAM] Failed to allocate snapshot buffer!");
        return;
    }

    if (DEBUG_SERIAL) {
        Serial.println("[CAM] Ready! Running Cat / Dog / Unknown inference...");
    }
}

void loop() {
    if (!is_initialised || !snapshot_buf) {
        delay(1000);
        return;
    }

    ei::signal_t signal;
    signal.total_length = EI_CLASSIFIER_INPUT_WIDTH * EI_CLASSIFIER_INPUT_HEIGHT;
    signal.get_data = &ei_camera_get_data;

    if (!ei_camera_capture(EI_CLASSIFIER_INPUT_WIDTH, EI_CLASSIFIER_INPUT_HEIGHT, snapshot_buf)) {
        delay(200);
        return;
    }

    ei_impulse_result_t result = { 0 };
    EI_IMPULSE_ERROR err = run_classifier(&signal, &result, false);
    if (err != EI_IMPULSE_OK) {
        if (DEBUG_SERIAL) Serial.printf("[AI] Classifier error (%d)\n", err);
        delay(200);
        return;
    }

    // Find top class
    String topLabel = "";
    float  topScore = 0.0f;
    for (uint16_t i = 0; i < EI_CLASSIFIER_LABEL_COUNT; i++) {
        float val = result.classification[i].value;
        if (DEBUG_SERIAL) {
            Serial.printf("  %s: %.1f%%", ei_classifier_inferencing_categories[i], val * 100.0f);
        }
        if (val > topScore) {
            topScore = val;
            topLabel = String(ei_classifier_inferencing_categories[i]);
        }
    }
    if (DEBUG_SERIAL) Serial.println();

    // Check if it's a confident CAT or DOG
    bool isValidPet = (topLabel.equalsIgnoreCase("cat") || topLabel.equalsIgnoreCase("dog"))
                      && (topScore >= CONFIDENCE_THRESHOLD);

    if (isValidPet) {
        if (topLabel.equalsIgnoreCase(lastDetectedLabel)) {
            matchStreak++;
        } else {
            lastDetectedLabel = topLabel;
            matchStreak = 1;
        }

        if (matchStreak >= REQUIRED_STREAK && (millis() - lastSendMs > SEND_COOLDOWN_MS)) {
            lastSendMs = millis();
            matchStreak = 0;
            if (topLabel.equalsIgnoreCase("cat")) {
                Serial.println("CAT");
            } else if (topLabel.equalsIgnoreCase("dog")) {
                Serial.println("DOG");
            }
        }
    } else {
        lastDetectedLabel = "";
        matchStreak = 0;
    }

    delay(150);
}
