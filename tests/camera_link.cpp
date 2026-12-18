#include "../pawpal_cam_v3/Protocol.h"
#include "../pawpal_v3/Camera.h"
#include <assert.h>

int main() {
  Camera controller;
  char packet[17];
  const uint32_t ids[]={1u, 0xABCDEF01u, 0xFFFFFFFFu}; for(uint32_t id : ids) {
    controller.id=id;
    uint32_t received=0;
    const char cmds[]={'S','X'}; for(char cmd : cmds) {
      controller.frame(cmd,packet);
      assert(requestFrame(packet,received) && received==id);
      packet[15]^=1;
      assert(!requestFrame(packet,received));
    }
    const char codes[]={'C','D','U','E'}; for(char code : codes) {
      controller.scanning=true;
      controller.ack=false;
      makeFrame(packet,id,'A');
      controller.receive(packet,1);
      assert(controller.ack);
      makeFrame(packet,id,code);
      assert(controller.receive(packet,2)==(code=='C'?CAT:code=='D'?DOG:UNKNOWN));
      assert(!controller.scanning);
      assert(controller.receive(packet,3)==UNKNOWN);
    }
  }
  puts("Camera UART compatibility passed");
}
