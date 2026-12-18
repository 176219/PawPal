#include <PawPal-project-1_inferencing.h>
#include "edge-impulse-sdk/dsp/image/image.hpp"
#include "esp_camera.h"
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

#define EI_CAMERA_RAW_FRAME_BUFFER_COLS  240
#define EI_CAMERA_RAW_FRAME_BUFFER_ROWS  240
#define EI_CAMERA_FRAME_BYTE_SIZE        3

static bool is_initialised = false;
uint8_t *snapshot_buf = nullptr;

static camera_config_t camera_config = {
    .pin_pwdn       = PWDN_GPIO_NUM,
    .pin_reset      = RESET_GPIO_NUM,
    .pin_xclk       = XCLK_GPIO_NUM,
    .pin_sccb_sda   = SIOD_GPIO_NUM,
    .pin_sccb_scl   = SIOC_GPIO_NUM,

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
    .frame_size     = FRAMESIZE_240X240,
    .jpeg_quality   = 12,
    .fb_count       = 2,
    .fb_location    = CAMERA_FB_IN_PSRAM,
    .grab_mode      = CAMERA_GRAB_LATEST,
};

bool ei_camera_init(void) {
    if (is_initialised) return true;

    esp_err_t err = esp_camera_init(&camera_config);
    if (err != ESP_OK) {
        Serial.printf("[CAM] Init failed (0x%x)\n", err);
        return false;
    }

    is_initialised = true;
    return true;
}

bool ei_camera_capture(uint32_t img_width, uint32_t img_height, uint8_t *out_buf) {
    if (!is_initialised) return false;

    camera_fb_t *fb = esp_camera_fb_get();
    if (!fb) return false;
    if (fb->width != 240 || fb->height != 240 || fb->format != PIXFORMAT_JPEG) {
        esp_camera_fb_return(fb);
        return false;
    }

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

#include "Protocol.h"
static_assert(EI_CLASSIFIER_INPUT_WIDTH==160 && EI_CLASSIFIER_INPUT_HEIGHT==160,"Check camera preprocessing");
static uint32_t scanId=0, started=0;
static char previous='U';
static bool fresh=false;
static unsigned frames=0;
static const char *lastError="";
extern bool parallelEnabled;
extern unsigned splits;
static bool compareFrames=false;

void reply(char code) {
  char packet[17];
  makeFrame(packet,scanId,code);
  Serial2.println(packet);
}

void serviceLink() {
  static char line[17];
  static unsigned len=0;
  for(int budget=96;budget && Serial2.available();budget--) {
    int c=Serial2.read();
    if(c=='\r') continue;
    if(c!='\n') {
      if(len<16) line[len++]=char(c);
      else len=17;
      continue;
    }
    uint32_t id;
    if(len==16 && requestFrame(line,id)) {
      if(line[12]=='X') {
        if(id==scanId) scanId=0;
      } else if(id!=scanId) {
        scanId=id;
        started=millis();
        previous='U';
        frames=0;
        fresh=true;
        if(!snapshot_buf) {reply('E'); scanId=0;}
        else reply('A');
      }
    }
    len=0;
  }
}

// Only a fresh captured frame is classified. Never reuse predictions between scans.
char classifyFrame(bool discard) {
  uint32_t t=millis();
  if(discard) {
    camera_fb_t *old=esp_camera_fb_get();
    if(old) esp_camera_fb_return(old);
  }
  if(!ei_camera_capture(160,160,snapshot_buf)) {lastError="capture";return 'E';}
  uint32_t captured=millis();
  ei::signal_t signal;
  signal.total_length=160*160;
  signal.get_data=ei_camera_get_data;
  ei_impulse_result_t r={};
  if(run_classifier(&signal,&r,false)!=EI_IMPULSE_OK) {lastError="classifier";return 'E';}
  uint32_t finished=millis();
  if(compareFrames) {
    ei_impulse_result_t reference={};
    parallelEnabled=false;
    int err=run_classifier(&signal,&reference,false);
    parallelEnabled=true;
    bool same=err==EI_IMPULSE_OK;
    for(int i=0;i<EI_CLASSIFIER_LABEL_COUNT;i++)
      same &= reference.classification[i].value==r.classification[i].value;
    Serial.printf("[CAM] reference=%lu ms splits=%u exact=%d\n",(unsigned long)(millis()-finished),splits,same);
  }
  float best=0;
  const char *label="";
  for(int i=0;i<EI_CLASSIFIER_LABEL_COUNT;i++) {
    if(r.classification[i].value>best) {
      best=r.classification[i].value;
      label=r.classification[i].label;
    }
  }
  Serial.printf("[CAM] capture=%lu ms inference=%lu ms total=%lu ms %s %.1f%%\n",
    (unsigned long)(captured-t),(unsigned long)(finished-captured),(unsigned long)(finished-t),label,best*100);
  if(best<0.75f) return 'U';
  if(!strcmp(label,"cat")) return 'C';
  if(!strcmp(label,"dog")) return 'D';
  return 'U';
}

void setup() {
  Serial.begin(115200);
  Serial2.begin(9600,SERIAL_8N1,13,14);
  if(!psramFound() || !ei_camera_init()) {Serial.println("[CAM] Check PSRAM/camera");return;}
  snapshot_buf=(uint8_t*)ps_malloc(240*240*3);
  if(!snapshot_buf) {Serial.println("[CAM] Image allocation failed");return;}
  Serial.println("[CAM] PawPal v3 ready. USB b benchmarks three frames without UART results.");
}

void loop() {
  serviceLink();
  if(!scanId) {
    int input=Serial.available()?Serial.read():-1;
    if((input=='b' || input=='v') && snapshot_buf) {
      compareFrames=input=='v';
      for(int i=0;i<3 && !Serial2.available();i++) {
        if(classifyFrame(i==0)=='E') {Serial.println(lastError);break;}
        delay(1);
      }
      compareFrames=false;
      Serial.println("[CAM] benchmark done");
    }
    delay(1);
    return;
  }
  const uint32_t current=scanId;
  char result=classifyFrame(fresh);
  fresh=false;
  serviceLink();
  if(current!=scanId) return;
  frames++;
  if(millis()-started>=11800) {scanId=0;return;}
  // Preserve two matching confident frames. No delay or separate feeding cooldown here.
  if(result=='E' || (result!='U' && result==previous) || frames>=4) {
    if(result!=previous && result!='E') result='U';
    reply(result);
    Serial.printf("[CAM] result=%c scan=%lu ms\n",result,(unsigned long)(millis()-started));
    scanId=0;
  }
  previous=result;
  delay(1);
}
