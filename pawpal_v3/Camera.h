#pragma once
#include "Feeder.h"
#include <stdio.h>

// Camera UART: 9600 8N1. CRC-8 (poly 0x07) includes the colon after the code.
struct Camera {
  bool legacy=false, scanning=false, ack=false, attempted=false, fault=false;
  uint32_t id=0, start=0;
  char out[20]={};
  void frame(char code,char *dest) const {
    snprintf(dest,20,"P5:%08lX:%c:",(unsigned long)id,code);
    uint8_t check=0;
    for(int i=0;i<14;i++) {
      check^=dest[i];
      for(int bit=0;bit<8;bit++)
        check=uint8_t((check<<1)^((check&0x80)?0x07:0));
    }
    snprintf(dest+14,6,"%02X",unsigned(check));
  }
  void poll(const Feeder &f,uint32_t now,uint32_t nonce) {
    out[0]=0;
    if(f.clearSamples>=clearNeeded) attempted=false;
    // Keep inference alive across short echo gaps. Never feed on a stale echo.
    if(scanning && ((f.demo?f.clearSamples>=clearNeeded:now-f.lastNear>=6*pingMs) || f.waiting || now-start>=12000)) {
      fault=now-start>=12000;
      if(!fault) attempted=false;
      if(!legacy) frame('X',out);
      scanning=false;
      return;
    }
    if(!attempted && !f.locked && !f.waiting && (!f.demo || !f.remaining(now)) && f.present(now) && f.active==UNKNOWN) {
      attempted=scanning=true;
      fault=ack=false;
      id=nonce?nonce:1;
      start=now;
      if(!legacy) frame('S',out);
    }
  }
  Pet receive(const char *line,uint32_t now) {
    if(!scanning || now-start>=12000) return UNKNOWN;
    if(legacy) {
      if(strcmp(line,"CAT") && strcmp(line,"DOG")) return UNKNOWN;
      scanning=false;
      return line[0]=='C'?CAT:DOG;
    }
    if(strlen(line)!=16 || !strchr("ACDUE",line[12])) return UNKNOWN;
    char expected[20];
    frame(line[12],expected);
    if(strcmp(line,expected)) return UNKNOWN;
    if(line[12]=='A') {ack=true; return UNKNOWN;}
    if(!ack && line[12]!='E') return UNKNOWN;
    scanning=false;
    fault=line[12]=='E';
    return line[12]=='C'?CAT:line[12]=='D'?DOG:UNKNOWN;
  }
};
