#include <Arduino.h>
#include <Preferences.h>
#include "Camera.h"
#include "CatServo.h"
#include "PawBot.h"

constexpr int green=19, red=23, buzzer=27, trig=25, echoPin=26, waterPin=34;
constexpr bool ledsWired=false; // enable only with current limiting on both LEDs
constexpr bool buzzerWired=false;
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

String command(String cmd,Origin src) {
  cmd.trim();
  cmd.toLowerCase();
  if(cmd.startsWith("/")) cmd.remove(0,1);
  uint32_t now=millis();
  if(cmd=="status") {
    String s=String(modeLabel)+(testing?"SELF-TEST":feeder.phase(now));
    if(motorBuild) s+=motor.fault?" OUTPUT FAULT":motor.armed?" ARMED":" DISARMED";
    if(!feeder.locked) s+=" CAT "+String(feeder.record.left[CAT]);
    s+=" | "+(distanceCm<0?String("No echo"):String(distanceCm)+" cm");
    s+=" | water "+String(water)+" | camera ";
    s+=camera.scanning?(camera.ack||camera.legacy?"scanning":"waiting for ACK"):(camera.fault?"error":"idle");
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
    s+="\nCAT GPIO"+String(g.pin)+" closed "+g.closed+" open "+g.open+" opening "+travelMs+" hold "+g.hold+" closing "+travelMs+" ms";
    return s;
  }
  if(motorBuild && src==SERIAL_CMD) {
    if(cmd=="disarm") {
      motor.armed=false;
      if(motor.attached && !motor.closing) motor.move(true,now);
      return motor.fault?"Output fault. Check gate":"Disarmed. Check gate";
    }
    if(cmd=="arm" || cmd=="check_closed" || cmd=="check_open") {
      if(motor.fault || feeder.locked) return "Fault. Check hardware";
      if(testing || camera.scanning || motor.attached || feeder.active!=UNKNOWN) return "Busy";
      if(cmd=="arm") {
        if(feeder.clearSamples<3 || now-feeder.sampleAt>=750) return "Clear sensor first";
        motor.armed=true;
        return "Armed for cat requests";
      }
      if(motor.armed) return "Disarm first";
      if(!motor.move(cmd=="check_closed",now)) return "Output fault";
      return cmd=="check_closed"?"Close requested":"Open then close requested";
    }
  }
  if(cmd=="selftest" && src==SERIAL_CMD) {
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
    return String(modeLabel)+"/status /history /faults /feed_cat /refill_cat /calibration";
  if(testing) return "Self-test busy";
  if(feeder.active!=UNKNOWN || motor.attached) return "Gate busy";
  if(motorBuild && p==CAT) {
    if(motor.fault) return "Servo fault";
    if(!refill && !motor.armed) return "Disarmed";
  }
  String result=feeder.request(p,src,now,persist,refill);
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
        Pet p=camera.receive(line,millis());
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
  if(now-measured>=250) {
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
  if(testing && elapsed>=900) {testing=false; Serial.println("Self-test ended");}
  if(!testing) {
    camera.poll(feeder,now,esp_random());
    if(camera.out[0]) Serial2.println(camera.out);
  }
  readLine(Serial2,true);
  readLine(Serial,false);
  serviceNetwork();
  if(ledsWired) {
    digitalWrite(green,testing?elapsed<350:feeder.active!=UNKNOWN);
    digitalWrite(red,testing?(elapsed>=350 && elapsed<700):
      (water<800 || feeder.locked || feeder.misses>=3 || camera.fault ||
       feeder.record.left[CAT]<=2));
  }
  if(buzzerWired) digitalWrite(buzzer,testing && elapsed>=700 && elapsed<820);
  if(now-warned>=5000) {
    warned=now;
    String s=warnings();
    if(s!=previous) {Serial.println(s); notifyBot(s); previous=s;}
  }
  delay(1);
}
