#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"

void make_syscalls(int n) {
  for (int i=0;i<n;i++) {
    getpid();
  }
}

int main() {

  // Test 1: increment checking
  int before1=getsyscount();
  make_syscalls(5);
  int after1=getsyscount();

  if (after1-before1<5) {
    printf("FAIL\n");
    exit(1);
  }

  // Test 2: fork independence
  int pid=fork();

  if (pid==0) {
    int before2 =getsyscount();
    make_syscalls(10);
    int after2=getsyscount();

    if (after2-before2<10) {
      printf("FAIL\n");
      exit(1);
    }
    exit(0);
  }

  wait(0);

  // Test 3: concurrent processes
  for (int i=0;i<3;i++) {
    int p=fork();
    if (p==0) {
      int before3= getsyscount();
      make_syscalls(20);
      int after3 =getsyscount();

      if (after3-before3<20) {
        printf("FAIL\n");
        exit(1);
      }
      exit(0);
    }
  }


    wait(0);
    wait(0);
    wait(0);

  // Test 4: more no.of sys calls
  int before4=getsyscount();
  make_syscalls(200);
  int after4=getsyscount();

  if (after4-before4<200) {
    printf("FAIL\n");
    exit(1);
  }

  printf("getsyscount: PASS\n");
  exit(0);
}
