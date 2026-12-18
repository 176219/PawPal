#pragma once
#include "Feeder.h"
String command(String cmd, Origin src, int64_t sent=0);

#if __has_include("wifi_local.h")
#include "wifi_local.h"
#include <WiFi.h>
#endif

#if __has_include("secrets.h")
#include "secrets.h"
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <UniversalTelegramBot.h>
#include <time.h>

// Only the loop touches feeder state. Only the worker uses the TLS connection.
struct Message { char text[512]; time_t sent; };
static QueueHandle_t incoming, outgoing;
static bool running=false;
static volatile bool botOnline=false;

inline const char *networkStatus() {
  if(!running) return "Bot unavailable";
  if(WiFi.status()!=WL_CONNECTED) return "Wi-Fi disconnected";
  return botOnline?"Telegram online":"Telegram waiting";
}

inline void notifyBot(const String &s) {
  if(!running || WiFi.status()!=WL_CONNECTED) return;
  Message m={};
  s.toCharArray(m.text,sizeof m.text);
  if(!xQueueSend(outgoing,&m,0)) Serial.println("Bot output queue full");
}
inline void serviceNetwork() {
  Message m;
  if(!running || !xQueueReceive(incoming,&m,0)) return;
  double age=difftime(time(nullptr),m.sent);
  if(age<0 || age>30) {Serial.println("Stale command discarded");return;}
  String reply=command(m.text,TELEGRAM,m.sent);
  Serial.println(reply);
  notifyBot(reply);
}

inline void botWorker(void *) {
  WiFiClientSecure client;
  client.setCACert(TELEGRAM_CERTIFICATE_ROOT);
  UniversalTelegramBot bot(BOT_TOKEN,client);
  WiFi.setAutoReconnect(true);
#if __has_include("wifi_local.h")
  WiFi.begin(LOCAL_SSID,LOCAL_PASS);
#else
  WiFi.begin(WIFI_SSID,WIFI_PASSWORD);
#endif
  configTime(0,0,"pool.ntp.org","time.google.com");
  uint32_t retry=millis();
  for(;;) {
    delay(500);
    if(WiFi.status()!=WL_CONNECTED) {
      botOnline=false;
      if(millis()-retry>=30000) {retry=millis(); WiFi.reconnect();}
      continue;
    }
    if(time(nullptr)<1700000000) continue;
    Message m={};
    if(xQueueReceive(outgoing,&m,0)) botOnline=bot.sendMessage(CHAT_ID,m.text,"");
    int n=bot.getUpdates(bot.last_message_received+1);
    if(n<0) botOnline=false;
    for(int i=0;i<n;i++) {
      const auto &msg=bot.messages[i];
      if(msg.chat_id!=CHAT_ID || msg.from_id!=CHAT_ID || msg.type!="message" ||
         msg.text.length()>40 || !msg.text.startsWith("/")) continue;
      botOnline=true;
      msg.text.toCharArray(m.text,sizeof m.text);
      m.sent=msg.date.toInt();
      if(!xQueueSend(incoming,&m,0)) Serial.println("Bot input queue full");
    }
  }
}
inline void startNetwork() {
  incoming=xQueueCreate(4,sizeof(Message));
  outgoing=xQueueCreate(4,sizeof(Message));
  running=incoming && outgoing && xTaskCreate(botWorker,"pawpalBot",12288,nullptr,1,nullptr)==pdPASS;
}
#elif __has_include("wifi_local.h")
inline const char *networkStatus() {
  return WiFi.status()==WL_CONNECTED?"Wi-Fi connected, bot disabled":"Wi-Fi disconnected";
}
inline void startNetwork(){
  WiFi.setAutoReconnect(true);
  WiFi.begin(LOCAL_SSID,LOCAL_PASS);
}
inline void serviceNetwork(){
  static uint32_t lastTry=0;
  if(WiFi.status()!=WL_CONNECTED && millis()-lastTry>=30000) {
    lastTry=millis();
    WiFi.reconnect();
  }
}
inline void notifyBot(const String &){}
#else
inline const char *networkStatus(){return "Offline build";}
inline void startNetwork(){}
inline void serviceNetwork(){}
inline void notifyBot(const String &){}
#endif
