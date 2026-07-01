// Scheduler tests

#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"

void syscall_work()
{
  while(1){
    getpid();
    getpid2();

    int current_level=getlevel(); 

    if(current_level>0){
      printf("\nERROR-Child demoted! level=%d", current_level);
    }
  }
}
int main()
{
  int pid=fork();
  if(pid==0){
    syscall_work();
    exit(0);
  }

  struct mlfqinfo info;
  int passed=1;

  printf("Checking syscall heavy process pid=%d\n\n",pid);
  for(int i=1;i<=15;i++){
    pause(10);

    if(getmlfqinfo(pid,&info)==0){
      printf("Time %d - level=%d ticks[%d %d %d %d] syscalls=%d , scheduled=%d\n",
        i,info.level,info.ticks[0],info.ticks[1],info.ticks[2],info.ticks[3],
        info.total_syscalls,info.times_scheduled);
      if(info.level>0){
        passed=0; 
      }
    }
  }

  kill(pid);
  wait(0);
  if(passed){
    printf("\nTEST PASSED\n");
  } else {
    printf("\nTEST FAILED\n");
  }
  exit(0);
}
