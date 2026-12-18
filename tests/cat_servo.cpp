#include <stdint.h>
#include <assert.h>
#include <stdio.h>

static int calls=0, releases=0;
static uint32_t duty=0;
static bool writable=true;
bool ledcAttach(int pin,int freq,int bits) {
  assert(pin==18 && freq==50 && bits==14);
  calls++;
  return true;
}
bool ledcWrite(int pin,uint32_t value) {
  assert(pin==18 && value>=819 && value<=1638);
  duty=value;
  return writable;
}
bool ledcDetach(int pin) {
  assert(pin==18);
  releases++;
  return true;
}
#include "../pawpal_v3/CatServo.h"

int main() {
  CatServo servo;
  servo.update(5000);
  assert(!servo.armed && !servo.attached && calls==0);
  if(!motorBuild) {
    assert(!servo.move(false,0) && !servo.move(true,0) && calls==0);
    puts("Simulation blocks PWM");
    return 0;
  }
  uint32_t start=UINT32_MAX-100;
  assert(servo.move(false,start));
  assert(!servo.move(false,start+1));
  assert(duty==819 && calls==1);
  servo.update(start+1599);
  assert(!servo.closing);
  servo.update(start+1600);
  assert(servo.closing && duty==1228 && releases==0);
  servo.update(start+2599);
  assert(servo.attached && releases==0);
  servo.update(start+2600);
  assert(!servo.attached && releases==1);
  assert(servo.move(true,5000));
  servo.update(6000);
  assert(!servo.attached && releases==2);
  servo.armed=true;
  writable=false;
  assert(!servo.move(false,6000));
  assert(servo.fault && !servo.armed && !servo.move(false,7000));
  puts("Mock GPIO18 timing and output fault tests passed");
}
