#pragma once
#include "Feeder.h"

#ifndef PAWPAL_SERVO
#define PAWPAL_SERVO 0
#endif
constexpr bool motorBuild = PAWPAL_SERVO == 1;
constexpr const char *modeLabel = motorBuild ? "[CAT] " : "[SIM] ";

struct CatServo {
  bool attached=false, armed=false, fault=false, closing=false;
  uint32_t since=0;
  bool move(bool shut,uint32_t now) {
    if(!motorBuild || fault || (!shut && attached)) return false;
    const int target=shut?catGate.closed:catGate.open;
    if(target<0 || target>180) return false;
    // 50 Hz, 14 bits. Limit pulses to 1–2 ms. Actual shaft angles vary.
    const uint32_t us=1000u+unsigned(target)*1000u/180u;
    if(!attached) attached=ledcAttach(catGate.pin,50,14);
    if(!attached || !ledcWrite(catGate.pin,us*16384u/20000u)) {
      fault=true;
      armed=false;
      return false;
    }
    since=now;
    closing=shut;
    return true;
  }
  void update(uint32_t now) {
    if(!attached || fault) return;
    if(!closing && now-since>=openingMs+catGate.hold) move(true,now);
    else if(closing && now-since>=closingMs) {
      if(!ledcDetach(catGate.pin)) {fault=true; armed=false; return;}
      attached=closing=false;
    }
  }
};
