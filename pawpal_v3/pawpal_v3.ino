#include <Arduino.h>
#include <Preferences.h>
#include "Camera.h"
#include "CatServo.h"
#include "PawBot.h"

constexpr int green=19, red=23, buzzer=27, trig=25, echoPin=26, waterPin=34;
constexpr bool ledsWired=true; // one series resistor per LED
constexpr bool buzzerWired=true; // GPIO27, 10 kOhm in series for self-test
constexpr bool legacyCamera=false;
constexpr int cameraBaud=9600;
Preferences prefs;
Feeder feeder;
CatServo motor;
Camera camera;
int water=0, distanceCm=-1;
bool testing=false;
uint32_t testStart=0;
const char* labels[]={"CAT","DOG","UNKNOWN"};
const char* sources[]={"serial","camera","Telegram"};

bool persist(const Record &r) {
  return prefs.putBytes("state",&r,sizeof r)==sizeof r;
}

String warnings() {
  String s;
  if(motor.fault) s+="Servo fault. Check gate and inventory. ";
  if(feeder.locked) s+="Storage fault. ";
  if(feeder.misses>=3) s+="No echo. ";
  if(camera.fault) s+="Camera error or timeout. ";
  if(water<800) s+="Low water or missing probe. ";
  if(!feeder.locked && feeder.record.left[CAT]<=2) s+="Cat inventory low. ";
  return s.length()?s:"No active warnings";
}

static int64_t benchSince=0;
static uint32_t benchStart=0;
static bool cameraOnce=false;
static bool rejected=false;
static uint32_t rejectedAt=0;
static int64_t demoSent=0;
void stopFeeding(uint32_t now) {
  cameraOnce=false;
  benchSince=0;
  motor.armed=false;
  if(camera.scanning && !camera.legacy) {
    camera.frame('X',camera.out);
    Serial2.println(camera.out);
  }
  camera.scanning=false;
  if(motor.attached && !motor.closing) motor.move(true,now);
}
void expireDemo(uint32_t now) {
  if(!feeder.expired(now)) return;
  feeder.demo=false;
  stopFeeding(now);
  notifyBot("Demo ended after 15 minutes. Disarmed.");
}
String command(String cmd,Origin src,int64_t sent) {
  cmd.trim();
  cmd.toLowerCase();
  if(cmd.startsWith("/")) cmd.remove(0,1);
  uint32_t now=millis();
  expireDemo(now);
  bool remote=src==TELEGRAM;
  if(cmd=="start" || cmd=="help")
    return "/demo_on /arm /feed_cat /disarm /demo_off\n/status /history /water /faults /calibration /selftest /refill_cat\nDemo lasts 15 min. Clear the sensor before /arm. /refill_cat sets the estimate to 10.";
  if(cmd=="water") return String(water<800?"Low or missing probe: ":"Water OK: ")+water;
  if(motorBuild && (remote || src==SERIAL_CMD) && (cmd=="disarm" || cmd=="demo_off")) {
    stopFeeding(now);
    if(cmd=="demo_off") feeder.demo=false;
    if(motor.fault) return "Disarmed. Check gate output fault.";
    return feeder.demo?"Disarmed. Demo still active.":"Disarmed. Normal mode.";
  }
  if(remote && (cmd=="arm" || cmd=="demo_on" || cmd=="feed_cat" || cmd=="cat" || cmd=="refill_cat")) {
    if(!sent || difftime(time(nullptr),sent)>10) return "Old command ignored. Send again.";
    if(cmd=="demo_on") {
      if(feeder.demo) return "Demo already active. Check /status.";
      if(motor.attached || feeder.active!=UNKNOWN || testing) return "Busy";
      stopFeeding(now);
      feeder.demo=true;
      feeder.demoStart=now;
      demoSent=sent;
      return "Demo on for 15 min. Disarmed. Clear sensor and send /arm for camera and /feed_cat. Cooldown 15 s.";
    }
    if(cmd=="arm" && !feeder.demo) return "Send /demo_on first.";
    if(feeder.demo && sent<=demoSent) return "Send a fresh command after /demo_on.";
  }
  if(feeder.demo && (cmd=="bench_once" || cmd=="camera_once")) return "Use /arm in demo mode.";
  if(cameraOnce && (now-benchStart>=90000 || cmd=="disarm" || cmd=="arm")) cameraOnce=false;
  if(benchSince && (now-benchStart>=150000 || cmd=="disarm" || cmd=="arm")) benchSince=0;
  if(motorBuild && src==SERIAL_CMD && cmd=="camera_once") {
    if(benchSince || cameraOnce || motor.armed || motor.attached || testing || camera.scanning ||
       feeder.active!=UNKNOWN || motor.fault || feeder.locked || !feeder.record.left[CAT]) return "Test unavailable";
    if(feeder.clearSamples<clearNeeded || now-feeder.sampleAt>=2*pingMs) return "Clear sensor first";
    benchStart=now;
    cameraOnce=true;
    return "One camera test ready for 90 seconds";
  }
  if(motorBuild && src==SERIAL_CMD && cmd=="bench_once") {
    if(cameraOnce) return "Test unavailable";
    if(motor.armed || motor.attached || testing || camera.scanning || feeder.active!=UNKNOWN ||
       motor.fault || feeder.locked || time(nullptr)<1700000000) return "Test unavailable";
    benchSince=time(nullptr);
    benchStart=now;
    return "Telegram test ready for 150 seconds";
  }
  if(cmd=="status") {
    String s=String(modeLabel)+(testing?"SELF-TEST":feeder.phase(now));
    if(motorBuild) s+=motor.fault?" OUTPUT FAULT":motor.armed?" ARMED":" DISARMED";
    if(benchSince) s+=" (one Telegram test enabled)";
    if(cameraOnce) s+=" (one camera test enabled)";
    if(!feeder.locked) s+=" CAT "+String(feeder.record.left[CAT]);
    s+=" | "+(distanceCm<0?String("No echo"):String(distanceCm)+" cm");
    s+=" | water "+String(water)+" | camera ";
    s+=camera.scanning?(camera.ack||camera.legacy?"scanning":"waiting for ACK"):(camera.fault?"error":"idle");
    if(feeder.demo) {
      s+=" | demo "+String((demoDuration-(now-feeder.demoStart)+999)/1000)+"s left";
      s+=" | cooldown "+String((feeder.remaining(now)+999)/1000)+"s";
      if(feeder.waiting) s+=" | waiting for departure";
    }
    return s+" | "+networkStatus();
  }
  if(cmd=="faults") return warnings()+" | "+networkStatus();
  if(cmd=="history") {
    if(feeder.locked) return "Storage fault";
    String s=String(modeLabel)+"Latest requests (uptime at event)";
    for(int i=0;i<feeder.record.count;i++) {
      const Event &e=feeder.record.history[i];
      s+="\n"+String(e.ms)+" ms "+labels[e.pet]+" "+sources[e.source];
    }
    return feeder.record.count?s:String("No requests");
  }
  if(cmd=="calibration") {
    String s=String(modeLabel)+"Gate settings (unverified)";
    const Gate &g=catGate;
    s+="\nCAT GPIO"+String(g.pin)+" closed "+g.closed+" open "+g.open+" opening "+openingMs+" hold "+g.hold+" closing "+closingMs+" ms";
    return s;
  }
  if(motorBuild && (src==SERIAL_CMD || (remote && feeder.demo && cmd=="arm"))) {
    if(cmd=="arm" || cmd=="check_closed" || cmd=="check_open") {
      if(motor.fault || feeder.locked) return "Fault. Check hardware";
      if(testing || camera.scanning || motor.attached || feeder.active!=UNKNOWN) return "Busy";
      if(cmd=="arm") {
        if(feeder.clearSamples<clearNeeded || now-feeder.sampleAt>=2*pingMs) return "Clear sensor first";
        motor.armed=true;
        return "Armed for cat requests";
      }
      if(motor.armed) return "Disarm first";
      if(!motor.move(cmd=="check_closed",now)) return "Output fault";
      return cmd=="check_closed"?"Close requested":"Open then close requested";
    }
  }
  if(cmd=="selftest" && (src==SERIAL_CMD || (remote && feeder.demo))) {
    if(testing || feeder.active!=UNKNOWN || camera.scanning || motor.attached || motor.armed) return "Busy";
    testing=true;
    testStart=now;
    return String(modeLabel)+"Self-test. LEDs "+(ledsWired?"enabled":"disabled")+", buzzer "+(buzzerWired?"enabled":"disabled");
  }
  bool refill=cmd.startsWith("refill_");
  Pet p=CAT;
  if(cmd=="dog" || cmd=="feed_dog" || cmd=="refill_dog") p=DOG;
  else if(cmd=="unknown") p=UNKNOWN;
  else if(cmd!="cat" && cmd!="feed_cat" && cmd!="refill_cat")
    return "Send /help for commands.";
  if(testing) return "Self-test busy";
  if(feeder.active!=UNKNOWN || motor.attached) return "Gate busy";
  bool bench=benchSince && src==TELEGRAM && cmd=="feed_cat" && sent>benchSince &&
             difftime(time(nullptr),sent)<=10 && !motor.armed;
  if(motorBuild && p==CAT) {
    if(motor.fault) return "Servo fault";
    if(feeder.demo && remote && !refill && feeder.waiting) return "Clear the sensor before another feed.";
    bool cameraTest=cameraOnce && src==CAMERA && cmd=="cat" && !motor.armed;
    if(!refill && !motor.armed && !bench && !cameraTest) return "Disarmed";
    if(bench) {
      if(camera.scanning || feeder.clearSamples<clearNeeded || now-feeder.sampleAt>=2*pingMs) return "Clear sensor first";
      benchSince=0;
    }
    if(cameraTest) {
      cameraOnce=false;
      bench=true;
    }
  }
  String result=feeder.request(p,src,now,persist,refill,bench);
  if(motorBuild && feeder.active==CAT) {
    if(!motor.move(false,millis())) return "Output fault. Check gate and inventory";
    result="cycle requested, delivery unverified";
  }
  return String(modeLabel)+labels[p]+" "+result;
}

void readLine(Stream &port,bool fromCamera) {
  static char lines[2][65];
  static uint8_t lengths[2]={};
  char *line=lines[fromCamera];
  uint8_t &n=lengths[fromCamera];
  for(int budget=64;budget && port.available();budget--) {
    int ch=port.read();
    if(ch!='\n' && ch!='\r') {
      if(ch<32 || ch>126 || n>=64) n=65;
      else line[n++]=ch;
      continue;
    }
    if(n && n<=64) {
      line[n]=0;
      if(fromCamera) {
        const bool pending=camera.scanning, acknowledged=camera.ack;
        const uint32_t received=millis();
        Pet p=camera.receive(line,received);
        if(pending && !camera.scanning && p!=CAT && !camera.fault) {
          rejected=true;
          rejectedAt=received;
          if(feeder.demo && p==UNKNOWN) notifyBot("Unknown. No feed. Move away and try again.");
        }
        if(pending && (!camera.scanning || (!acknowledged && camera.ack)))
          Serial.printf("[SCAN] %s %lu ms\n",camera.scanning?"ACK":camera.fault?"error":labels[p],(unsigned long)(received-camera.start));
        if(p!=UNKNOWN) {
          String message=command(labels[p],CAMERA);
          Serial.println(message);
          notifyBot(message);
        }
      } else Serial.println(command(line,SERIAL_CMD));
    }
    n=0;
  }
}

void setup() {
  Serial.begin(115200);
  Serial.println(motorBuild?"PawPal v3 [CAT] Disarmed":"PawPal v3 [SIM] Cat only. Motor disabled");
  if(ledsWired) {pinMode(green,OUTPUT); pinMode(red,OUTPUT);}
  if(buzzerWired) pinMode(buzzer,OUTPUT);
  pinMode(trig,OUTPUT);
  digitalWrite(trig,LOW);
  pinMode(echoPin,INPUT_PULLDOWN);
  camera.legacy=legacyCamera;
  Serial2.begin(cameraBaud,SERIAL_8N1,16,17);
  Record saved;
  if(!prefs.begin(motorBuild?"pawpal_cat":"pawpal_lab",false)) feeder.locked=true;
  else if(prefs.isKey("state")) {
    if(prefs.getBytesLength("state")!=sizeof saved ||
       prefs.getBytes("state",&saved,sizeof saved)!=sizeof saved) feeder.locked=true;
    else feeder.restore(saved,millis());
  } else feeder.locked=!persist(saved);
  startNetwork();
}

void loop() {
  static uint32_t measured=0, warned=0;
  static String previous;
  uint32_t now=millis();
  motor.update(now);
  feeder.tick(now);
  expireDemo(now);
  if(now-measured>=pingMs) {
    measured=now;
    digitalWrite(trig,HIGH);
    delayMicroseconds(10);
    digitalWrite(trig,LOW);
    unsigned long us=pulseIn(echoPin,HIGH,25000);
    distanceCm=(us>=116 && us<=23200)?int(us/58):-1;
    water=analogRead(waterPin);
    feeder.sample(distanceCm,millis());
  }
  now=millis();
  uint32_t elapsed=now-testStart;
  if(testing && elapsed>=4500) {testing=false; Serial.println("Self-test ended");}
  if(!testing) {
    camera.poll(feeder,now,esp_random());
    if(camera.out[0]) {
      Serial2.println(camera.out);
      Serial.printf("[SCAN] %s %lu ms\n",camera.scanning?"start":camera.fault?"timeout":"cancel",(unsigned long)(now-camera.start));
    }
  }
  readLine(Serial2,true);
  readLine(Serial,false);
  serviceNetwork();
  if(ledsWired) {
    const uint32_t sinceReject=millis()-rejectedAt;
    if(sinceReject>=800) rejected=false;
    bool flash=rejected && (sinceReject<160 || (sinceReject>=320 && sinceReject<480));
    bool warning=water<800 || feeder.locked || feeder.misses>=3 || camera.fault ||
                 motor.fault || feeder.record.left[CAT]<=2;
    digitalWrite(green,testing?elapsed<2000:(feeder.active!=UNKNOWN ||
      (feeder.demo && camera.scanning && (now-camera.start)%900<450)));
    digitalWrite(red,testing?(elapsed>=2250 && elapsed<4250):
      (feeder.demo && rejected?flash:warning));
  }
  if(buzzerWired) digitalWrite(buzzer,testing && elapsed>=700 && elapsed<1100);
  if(now-warned>=5000) {
    warned=now;
    String s=warnings();
    if(s!=previous) {Serial.println(s); notifyBot(s); previous=s;}
  }
  delay(1);
}
