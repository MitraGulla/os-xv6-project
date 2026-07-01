#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"

int main(void){
  for(int i=0;i<20;i++){
    if(hello()!=0){
      printf("hello: FAIL\n");
      exit(1);
    }
  }

  int pid=fork();
  if(pid==0){
    for(int i=0;i<20;i++){
      if(hello()!=0)
        exit(1);
    }
    exit(0);
  }

  int status;
  wait(&status);

  if(status==0)
    printf("hello: PASS\n");
  else
    printf("hello: FAIL\n");

  exit(0);
}
