#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"

int main(void){

    int pid1=getpid();
    int pid2=getpid2();
    if(pid1!=pid2){
      printf("getpid2 system call FAIL\n");
        exit(1);
    }
    else printf("PASS\n");

  int pid=fork();
  if(pid==0){

    int pid3=getpid();
    int pid4=getpid2();
    if(pid3!=pid4) exit(1);
    exit(0);
  }

  int status;
  wait(&status);

  if(status==0)
    printf("getpid2: PASS\n");
  else
    printf("getpid2 system call FAIL\n");

  exit(0);
}
