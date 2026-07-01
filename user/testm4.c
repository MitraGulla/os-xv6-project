// Scheduler tests

#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"

void cpu_work(){
  volatile long i;
  while(1){
    for(i=0;i<60000000;i++);
  }
}

void interactive_work(){
  while(1){
    getpid();
    pause(1);
  }
}

void mixed_work(){
  volatile long i;
  while(1){
    for(i=0;i<10000000;i++);
    getpid();
  }
}

int main() {
  int cpu_proc=fork();
  if(cpu_proc==0){
    cpu_work();
    exit(0);
  }

  int int_proc=fork();
  if(int_proc==0){
    interactive_work();
    exit(0);
  }

  int mixed_proc=fork();
  if(mixed_proc==0){
    mixed_work();
    exit(0);
  }

  struct mlfqinfo info;

  printf("Checking Mixed Workload\n\n");

  for(int i=1;i<=15;i++){
    pause(10); 
    
    printf("Time %d\n", i);

    if(getmlfqinfo(cpu_proc,&info)==0) {
      printf("  [CPU bound]   PID %d: L=%d | Ticks[%d %d %d %d] | Sytemcalls=%d\n", 
        cpu_proc, info.level,info.ticks[0], info.ticks[1], info.ticks[2], info.ticks[3], info.total_syscalls);
    }

    if(getmlfqinfo(int_proc,&info)==0) {
      printf("  [Interactive] PID %d: L=%d | Ticks[%d %d %d %d] | Systemcalls=%d\n", 
        int_proc, info.level, info.ticks[0], info.ticks[1], info.ticks[2], info.ticks[3], info.total_syscalls);
    }

    if(getmlfqinfo(mixed_proc,&info)==0) {
      printf("  [Mixed]       PID %d: L=%d | Ticks[%d %d %d %d] | Systemcalls=%d\n", 
        mixed_proc, info.level, info.ticks[0], info.ticks[1], info.ticks[2], info.ticks[3], info.total_syscalls);
    }
    printf("\n");
  }

  kill(cpu_proc);
  kill(int_proc);
  kill(mixed_proc);

  for(int i=0;i<3;i++){
    wait(0);
  }

  printf("Test complete.\n");
  exit(0);
}
