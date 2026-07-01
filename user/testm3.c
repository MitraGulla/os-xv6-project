// Scheduler tests

#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"

void cpu_work(){
  volatile long i;
  while(1){
    for(i=0;i<70000000;i++);
  }
}
void syscall_work() {
  while(1) { 
    getpid(); 
  }
}

int main() {
  int pid;
  int sys_procs[3];
  struct mlfqinfo info;
  int timer=1;

  printf("Boost test\n");
  pid=fork();
  if(pid==0) {
    cpu_work();
    exit(0);
  }

  while(1) {
    pause(10); 
    getmlfqinfo(pid,&info);
    printf("Time %d - Target L=%d | Ticks[%d %d %d %d] | Sched=%d\n", 
      timer++, info.level, info.ticks[0], info.ticks[1], info.ticks[2], info.ticks[3], info.times_scheduled);
    
    if(info.level==3) {
      break;
    }
  }

  printf("3 Syscall-heavy processes created.\n");
  for(int i=0;i<3;i++){
    sys_procs[i]=fork();
    if(sys_procs[i]==0) {
      syscall_work();
      exit(0);
    }
  }

  printf("Process in level 3, Waiting for boost\n");
  for(int i=0;i<15;i++){
    pause(10);
    getmlfqinfo(pid,&info);
    printf("Time %d - Target L=%d | Ticks[%d %d %d %d] | Sched=%d\n", 
      timer++, info.level, info.ticks[0], info.ticks[1], info.ticks[2], info.ticks[3], info.times_scheduled);
  }
  int boosted=0;
  getmlfqinfo(pid,&info);
  if(info.level<3) {
      boosted=1;
  }

  printf("Killing 3 syscall-heavy processes\n");
  for(int i=0;i<3;i++){
    kill(sys_procs[i]);
  }

  for(int i=0;i<10;i++){
    pause(10);
    getmlfqinfo(pid,&info);
    printf("Time %d - Target L=%d | Ticks[%d %d %d %d] | Sched=%d\n", 
      timer++, info.level, info.ticks[0], info.ticks[1], info.ticks[2], info.ticks[3], info.times_scheduled);

    if(info.level==3 && info.ticks[3]>10) {
        break;
    }
  }

  if(boosted) {
    printf("\nPASSED: Priority Boost detected\n");
} else {
    printf("\nFAILURE: No boost detected within the time window.\n");
}
  kill(pid);
  for (int i=0;i<4;i++){
    wait(0); 
  }
  exit(0);
}
