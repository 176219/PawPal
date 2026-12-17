// Desktop demonstration. No serial port or hardware access.
#include "../pawpal_v3/Camera.h"
#include <assert.h>
#include <stdlib.h>

static bool save(const Record&) {return true;}
static void advance(bool automatic) {
  if (!automatic) {
    printf("\n  Press Enter to continue... ");
    fflush(stdout);
    getchar();
  }
  puts("");
}
int main(int argc, char **argv) {
  bool automatic=argc>1 && !strcmp(argv[1],"--test");
  puts("\n  PAWPAL  /  CAT FEEDER                   SOFTWARE SIMULATION");
  puts("  ----------------------------------------------------------");
  puts("  Example inputs only. No camera, servo or food is used.");
  Feeder f;
  Camera cam;
  f.request(CAT,SERIAL_CMD,0,save,true);
  printf("\n  1  READY       Estimated servings: %u\n",unsigned(f.record.left[CAT]));
  f.sample(60,100);
  cam.poll(f,100,1);
  assert(!cam.scanning);
  puts("     60 cm       Camera idle");
  advance(automatic);
  f.sample(18,500);
  cam.poll(f,500,1);
  assert(cam.scanning);
  puts("  2  APPROACH    18 cm within the 30 cm threshold");
  printf("     Scan sent   %s\n",cam.out);
  cam.receive("P5:00000001:A:16",510);
  assert(cam.ack);
  f.sample(18,8200);
  Pet p=cam.receive("P5:00000001:C:3C",8300);
  assert(p==CAT);
  printf("     CAT         %s\n",f.request(p,CAMERA,8300,save));
  assert(f.active==CAT);
  advance(automatic);
  puts("  3  GATE        Simulated GPIO18 cycle");
  const uint32_t times[]={0,travelMs,travelMs+catGate.hold,2*travelMs+catGate.hold};
  for(uint32_t ms: times) {
    f.tick(8300+ms);
    printf("     %4u ms     %s\n",unsigned(ms),f.phase(8300+ms));
  }
  printf("     Estimate    %u servings left\n",unsigned(f.record.left[CAT]));
  advance(automatic);
  puts("  4  SAFEGUARDS");
  printf("     Repeat cat  %s\n",f.request(CAT,TELEGRAM,12000,save));
  printf("     Dog         %s\n",f.request(DOG,CAMERA,13000,save));
  printf("     Unknown     %s\n",f.request(UNKNOWN,CAMERA,14000,save));
  assert(f.record.count==1 && f.record.left[CAT]==9);
  puts("\n  One request recorded. No physical delivery verified.");
  if(!automatic) {puts("  Press Enter to close."); getchar();}
}
