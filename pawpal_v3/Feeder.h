#pragma once
#include <stdint.h>
#include <string.h>

enum Pet : uint8_t { CAT, DOG, UNKNOWN };
enum Origin : uint8_t { SERIAL_CMD, CAMERA, TELEGRAM };
struct Gate { int pin, closed, open; uint32_t hold; };
constexpr Gate catGate = {18,90,0,1200};
constexpr uint32_t cooldown = 1800000;
constexpr uint32_t demoCooldown=15000, demoDuration=15*60*1000UL;
constexpr uint32_t openingMs = 400, closingMs = 1000;
constexpr uint32_t pingMs=70;
constexpr uint8_t clearNeeded=10; // retain about 700 ms of clear readings
struct Event { uint32_t ms; Pet pet; Origin source; };
// Preserve the original saved layout. Slot 1 is historical only.
struct Record {
  uint32_t version = 1;
  uint8_t left[2] = {0,0}; // No assumed food on first boot. Confirm each refill.
  uint8_t used = 0, count = 0;
  Event history[8] = {};
  bool valid() const {
    if (version != 1 || count > 8 || used > 3 || left[0]>10 || left[1]>10) return false;
    for (int i=0;i<count;i++)
      if (history[i].pet>DOG || history[i].source>TELEGRAM) return false;
    return true;
  }
};

struct Feeder {
  bool demo=false;
  uint32_t demoStart=0;
  bool expired(uint32_t now) const {return demo && now-demoStart>=demoDuration;}
  uint32_t remaining(uint32_t now) const {
    uint32_t limit=demo && !expired(now)?demoCooldown:cooldown;
    return cooling && now-last<limit?limit-(now-last):0;
  }
  Record record;
  bool locked=false, waiting=false, near=false, cooling=false;
  uint32_t last=0, sampleAt=0, started=0, lastNear=0;
  uint8_t misses=0, clearSamples=0;
  Pet active=UNKNOWN;
  void restore(const Record &saved,uint32_t now) {
    if (!saved.valid()) {locked=true; return;}
    record=saved;
    cooling=(saved.used & 1)!=0;
    last=now;
    waiting=cooling;
  }
  void sample(int cm,uint32_t now) {
    sampleAt=now;
    near=cm>=2 && cm<=30;
    if(near) lastNear=now;
    if(cm<2 || cm>400) {
      if(misses<3) misses++;
      clearSamples=0;
      return;
    }
    misses=0;
    if(cm<=35) clearSamples=0;
    else if(clearSamples<clearNeeded && ++clearSamples==clearNeeded) waiting=false;
  }
  bool present(uint32_t now) const {return near && now-sampleAt<2*pingMs;}
  const char *phase(uint32_t now) const {
    if(active==UNKNOWN) return "IDLE";
    uint32_t elapsed=now-started;
    if(elapsed<openingMs) return "OPENING";
    return elapsed<openingMs+catGate.hold ? "HOLDING" : "CLOSING";
  }
  void tick(uint32_t now) {
    if(now-sampleAt>=750) near=false;
    if(now-last>=cooldown) cooling=false;
    if(active!=UNKNOWN && now-started>=openingMs+catGate.hold+closingMs) active=UNKNOWN;
  }
  const char *request(Pet p,Origin src,uint32_t now,bool (*save)(const Record&),bool refill=false,bool bench=false) {
    tick(now);
    if(locked) return "storage fault, requests locked";
    if(p==DOG) return "cat food only, dog request ignored";
    if(p!=CAT) return "unknown class";
    if(active!=UNKNOWN) return "gate busy";
    Record next=record;
    if(refill) next.left[CAT]=10;
    else {
      const Gate &g=catGate;
      if(g.closed<0 || g.closed>180 || g.open<0 || g.open>180 ||
         g.closed==g.open || !g.hold || g.hold>10000) return "invalid gate settings";
      if(!record.left[CAT]) return "estimated hopper empty";
      if(remaining(now) && !(bench && !demo && (src==TELEGRAM || src==CAMERA)))
        return demo && !expired(now)?"15-second cooldown active":"30-minute cooldown active";
      if(src==CAMERA && !present(now)) return "no recent proximity reading";
      if(src==CAMERA && waiting) return "waiting for departure";
      next.left[CAT]--;
      next.used|=1;
      if(next.count<8) next.count++;
      memmove(next.history+1,next.history,(next.count-1)*sizeof(Event));
      next.history[0]={now,p,src};
    }
    if(!save(next)) {locked=true; return "save failed, requests locked";}
    record=next;
    if(refill) return "inventory estimate reset";
    active=p;
    started=last=now;
    cooling=waiting=true;
    clearSamples=0;
    return "request recorded";
  }
};
