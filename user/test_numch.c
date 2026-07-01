#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"

int main(void){
  printf("Initial number of childs: %d\n", getnumchild());

  int child1=fork();
  if(child1==0){
    pause(20);
    exit(0);
  }

  int child2=fork();
  if(child2==0){
    pause(20);
    exit(0);
  }

  pause(10);

  int num_childs=getnumchild();
  printf("Number of childs: %d - ",num_childs);
  if(num_childs==2)
    printf("PASS\n");
  else
    printf("FAIL\n");

  wait(0);
  wait(0);

  int child3=fork();
  if(child3==0)
    exit(0);

  int child4=fork();
  if(child4==0)
    exit(0);

  pause(10);

  int zombie_childs=getnumchild();
  printf("Number of zombies childs: %d - ", zombie_childs);
  if(zombie_childs==0)
    printf("PASS\n");
  else
    printf("FAIL\n");

  wait(0);
  wait(0);

  int final_childs=getnumchild();
  printf("Number of final childs: %d \n", final_childs);
  if(final_childs==0)
    printf("getnumchild: PASS\n");
  else
    printf("getnumchild: FAIL\n");

  exit(0);
}
