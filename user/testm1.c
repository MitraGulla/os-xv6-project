// Scheduler tests

#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"

void cpu_bound() {
    volatile int i=0;
    while(1){
        i=i+1;
    }
}

int main(int argc, char *argv[]) {
    int pid1=fork();
    if(pid1==0) {
        cpu_bound();
    }
    int pid2=fork();
    if (pid2==0) cpu_bound();

    struct mlfqinfo info1;
    struct mlfqinfo info2;
    for (int i=1;i<=15;i++) {
        pause(10); 
        printf("time %d\n",i);
        if(getmlfqinfo(pid1,&info1)==0) {
            printf("PID %d: L=%d | Ticks=[%d %d %d %d] | Syscalls=%d | Sched=%d\n", 
            pid1, info1.level,info1.ticks[0],info1.ticks[1],info1.ticks[2],info1.ticks[3],
            info1.total_syscalls,info1.times_scheduled);
        }
        if(getmlfqinfo(pid2,&info2)==0) {
            printf("PID %d: L=%d | Ticks=[%d %d %d %d] | Syscalls=%d | Sched=%d\n", 
            pid2, info2.level,info2.ticks[0],info2.ticks[1],info2.ticks[2],info2.ticks[3],
            info2.total_syscalls,info2.times_scheduled);
        }
    }

    printf("Test complete.\n");
    kill(pid1);
    kill(pid2);
    
    wait(0);
    wait(0);

    exit(0);
}
