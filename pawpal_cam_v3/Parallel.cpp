// Optional linker flag -Wl,--wrap=esp_nn_conv_s8_opt. The stock IDE build
// runs the original kernel on one core. Only one classifier runs at a time.
#include <Arduino.h>
#include <edge-impulse-sdk/porting/espressif/ESP-NN/include/esp_nn_defs.h>

extern "C" void __real_esp_nn_conv_s8_opt(const data_dims_t*,const int8_t*,const data_dims_t*,
  const int8_t*,const int32_t*,const data_dims_t*,int8_t*,const conv_params_t*,const quant_data_t*);

struct Rows {
  data_dims_t in, out;
  const int8_t *src;
  const data_dims_t *filter;
  const int8_t *weights;
  const int32_t *bias;
  int8_t *dst;
  const conv_params_t *params;
  const quant_data_t *quant;

  void compute() const {
    __real_esp_nn_conv_s8_opt(&in,src,filter,weights,bias,&out,dst,params,quant);
  }
};

static SemaphoreHandle_t done=nullptr;
static TaskHandle_t helper=nullptr;
static Rows other;
bool parallelEnabled=true;
unsigned splits=0;

static void worker(void*) {
  for(;;) {
    ulTaskNotifyTake(pdTRUE,portMAX_DELAY);
    other.compute();
    xSemaphoreGive(done);
  }
}

extern "C" void __wrap_esp_nn_conv_s8_opt(const data_dims_t *in,const int8_t *src,
    const data_dims_t *filter,const int8_t *weights,const int32_t *bias,
    const data_dims_t *out,int8_t *dst,const conv_params_t *params,const quant_data_t *quant) {
  Rows first={*in,*out,src,filter,weights,bias,dst,params,quant};
  // A 1x1 pointwise convolution needs no overlap across the split.
  if(!parallelEnabled || filter->width!=1 || filter->height!=1 ||
     in->height!=out->height || in->width!=out->width || out->height<2 ||
     params->stride.width!=1 || params->stride.height!=1 ||
     params->padding.width || params->padding.height ||
     out->height*out->width*in->channels*out->channels<32000) {
    first.compute();
    return;
  }
  if(!helper) {
    if(!done) done=xSemaphoreCreateBinary();
    if(!done || xTaskCreatePinnedToCore(worker,"pointwise",4096,nullptr,1,&helper,0)!=pdPASS) {
      first.compute();
      return;
    }
  }
  const int n=(out->height+1)/2;
  other=first;
  first.in.height=first.out.height=n;
  other.in.height=other.out.height=out->height-n;
  other.src+=n*in->width*in->channels;
  other.dst+=n*out->width*out->channels;
  ++splits;
  xTaskNotifyGive(helper);
  first.compute();
  xSemaphoreTake(done,portMAX_DELAY);
}
