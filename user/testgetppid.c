#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"

int main(void){
  int parent_pid=getpid();

  int myppid=getppid();
  if(myppid <-1){
    printf("getppid: FAIL \n");
    exit(1);
  }

  int pid=fork();
  if(pid==0){
    int p=getppid();

    if(p!=parent_pid){
      printf("getppid: FAIL wrong parent\n");
      exit(1);
    }
    exit(0);
  }

  int status;
  wait(&status);
  if(status!=0){
    printf("getppid: FAIL\n");
    exit(1);
  }

  printf("getppid: PASS\n");
  exit(0);
}
