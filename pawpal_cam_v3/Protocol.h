#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>

// P5: the checksum includes the last colon. A result belongs to one scan ID.
inline void makeFrame(char *out,uint32_t id,char code) {
  snprintf(out,17,"P5:%08lX:%c:",(unsigned long)id,code);
  uint8_t crc=0;
  for(int i=0;i<14;i++) {
    crc^=out[i];
    for(int j=0;j<8;j++) crc=uint8_t((crc<<1)^((crc&128)?7:0));
  }
  snprintf(out+14,3,"%02X",crc);
}
inline bool requestFrame(const char *s,uint32_t &id) {
  if(strlen(s)!=16 || (s[12]!='S' && s[12]!='X')) return false;
  uint32_t n=0;
  for(int i=3;i<11;i++) {
    char c=s[i];
    if(c>='0' && c<='9') n=n*16+c-'0';
    else if(c>='A' && c<='F') n=n*16+c-'A'+10;
    else return false;
  }
  char verified[17];
  makeFrame(verified,n,s[12]);
  if(!n || strcmp(verified,s)) return false;
  id=n;
  return true;
}
