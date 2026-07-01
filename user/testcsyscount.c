#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"

void make_syscalls(int n) {
  for (int i=0;i<n;i++) {
    getpid();
  }
}

int main() {

  // Test 1: valid child
  int pid=fork();

  if (pid==0) {
    make_syscalls(30);
    pause(20); 
    exit(0);
  }

  pause(10); 

  int count=getchildsyscount(pid);
  if (count<30) {
    printf("FAIL\n");
    wait(0);
    exit(1);
  }

  wait(0);


  // Test 2: invalid PID
  int invalid_childsys=getchildsyscount(99999);
  if (invalid_childsys!=-1) {
    printf("FAIL\n");
    exit(1);
  }



  // Test 3: non-child PID
  int wrong=getchildsyscount(getpid());
  if (wrong!=-1) {
    printf("FAIL\n");
    exit(1);
  }


  // Test 4: multiple children
  for (int i=0;i<3;i++) {
    int childid=fork();

    if (childid==0) {
      make_syscalls(20);
      pause(20);
      exit(0);
    }

    pause(10);

    int child_sys=getchildsyscount(childid);
    if (child_sys<20) {
      printf("FAIL\n");
      wait(0);
      exit(1);
    }

    wait(0);
  }

  printf("getchildsyscount: PASS\n");
  exit(0);
}
