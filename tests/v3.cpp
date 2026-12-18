#include "../pawpal_v3/Camera.h"
#include <assert.h>
bool saveOK(const Record&){return true;}
bool fail(const Record&){return false;}
void fill(Feeder &f) {
  f.request(CAT,SERIAL_CMD,0,saveOK,true);

}
int main(){
  Feeder f;
  f.request(CAT,SERIAL_CMD,0,saveOK);
  assert(f.active==UNKNOWN && f.record.count==0 && f.record.left[0]==0);
  fill(f);
  // A legacy full dog hopper must never enable the old gate or a cat refill.
  f.record.left[DOG]=10;
  f.sample(15,1);
  for(int source=SERIAL_CMD;source<=TELEGRAM;source++) {
    f.request(DOG,Origin(source),2,fail);
    f.request(DOG,Origin(source),2,fail,true);
    f.request(UNKNOWN,Origin(source),2,fail);
    assert(!f.locked && f.active==UNKNOWN && !f.waiting && !f.cooling);
    assert(f.record.left[CAT]==10 && f.record.left[DOG]==10 && !f.record.count);
  }
  assert(catGate.pin==18);
  Camera c;
  c.id=1;
  char vector[20];
  c.frame('S',vector);
  assert(!strcmp(vector,"P5:00000001:S:6B"));
  Camera link;
  link.id=1;
  link.scanning=true;
  assert(link.receive("P5:00000001:A:16",1)==UNKNOWN && link.ack);
  assert(link.receive("P5:00000001:D:56",2)==UNKNOWN && link.scanning);
  assert(link.receive("P5:00000001:D:57",3)==DOG);
  for(int i=0;i<3;i++) f.sample(-1,i);
  assert(f.misses==3);
  f.request(CAT,CAMERA,5,saveOK);
  assert(f.record.left[0]==10);
  f.sample(20,10);
  c.poll(f,10,123);
  assert(c.scanning && strlen(c.out)==16);
  char line[20];
  c.frame('C',line);
  assert(c.receive(line,12)==UNKNOWN);
  c.frame('A',line);
  c.receive(line,13);
  c.frame('C',line);
  line[4]='F';
  assert(c.receive(line,14)==UNKNOWN);
  c.frame('C',line);
  assert(c.receive(line,15)==CAT && c.receive(line,15)==UNKNOWN);
  f.request(CAT,CAMERA,16,saveOK);
  assert(f.record.left[0]==9 && f.active==CAT);
  f.request(DOG,TELEGRAM,17,saveOK);
  assert(f.record.left[CAT]==9 && f.record.count==1);
  f.request(CAT,TELEGRAM,4000,saveOK);
  assert(f.record.left[0]==9);
  f.sample(-1,4001);
  f.sample(18,4002);
  assert(!strcmp(f.request(CAT,CAMERA,4003,saveOK),"30-minute cooldown active"));
  assert(f.record.left[CAT]==9 && f.record.count==1);
  for(int i=0;i<clearNeeded;i++) f.sample(60,4010+i);
  assert(!f.waiting);
  f.request(CAT,SERIAL_CMD,4050,saveOK,true);
  f.request(CAT,SERIAL_CMD,4100,saveOK);
  assert(f.record.left[0]==10);
  Feeder reboot;
  reboot.restore(f.record,0);
  reboot.request(CAT,TELEGRAM,1,saveOK);
  assert(reboot.record.left[0]==10);
  for(unsigned i=1;i<=11;i++) reboot.request(CAT,SERIAL_CMD,i*cooldown,saveOK);
  assert(reboot.record.left[0]==0 && reboot.record.count==8 && reboot.active==UNKNOWN);
  reboot.request(CAT,SERIAL_CMD,12*cooldown,fail,true);
  assert(reboot.locked && reboot.record.left[CAT]==0);
  Feeder wrap;
  fill(wrap);
  wrap.request(CAT,SERIAL_CMD,UINT32_MAX-50,saveOK);
  wrap.tick(3000);
  assert(wrap.active==UNKNOWN && wrap.cooling);
  Camera legacy;
  legacy.legacy=true;
  f.sample(15,5000);
  legacy.poll(f,5000,3);
  assert(legacy.receive("debug CAT",5001)==UNKNOWN);
  assert(legacy.receive("DOG",5002)==DOG);
  Camera timeout;
  timeout.poll(f,5000,4);
  timeout.poll(f,18000,5);
  assert(timeout.fault && !timeout.scanning);
  Feeder stale;
  fill(stale);
  stale.sample(10,100);
  stale.request(CAT,CAMERA,900,saveOK);
  assert(stale.record.left[CAT]==10);
  Record damaged;
  damaged.count=255;
  stale.restore(damaged,0);
  assert(stale.locked);
  Feeder visit;
  fill(visit);
  Camera scan;
  visit.sample(15,10);
  scan.poll(visit,10,99);
  visit.sample(-1,100);
  scan.poll(visit,100,100);
  assert(scan.scanning && !scan.out[0]);
  visit.request(CAT,CAMERA,101,saveOK);
  assert(visit.record.left[CAT]==10);
  visit.sample(15,200);
  scan.poll(visit,200,101);
  assert(scan.scanning && scan.id==99);
  for(int i=0;i<clearNeeded;i++) {
    visit.sample(50,270+i*pingMs);
    scan.poll(visit,270+i*pingMs,102);
    if(i==5) assert(!scan.scanning && scan.out[12]=='X');
  }
  visit.sample(15,1000);
  scan.poll(visit,1000,103);
  assert(scan.scanning && scan.id==103);
  visit.request(CAT,CAMERA,1001,saveOK);
  assert(!strcmp(visit.phase(1002),"OPENING"));
  assert(!strcmp(visit.phase(1400),"OPENING"));
  assert(!strcmp(visit.phase(1401),"HOLDING"));
  assert(!strcmp(visit.phase(2601),"CLOSING"));
  visit.tick(3600);
  assert(!strcmp(visit.phase(3600),"CLOSING"));
  visit.tick(3601);
  assert(!strcmp(visit.phase(3601),"IDLE"));
  visit.sample(14,1001+cooldown);
  assert(!strcmp(visit.request(CAT,CAMERA,1001+cooldown,saveOK),"waiting for departure"));
  puts("V3 cat-only simulation tests passed");
}
