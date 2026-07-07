// In memory swap space

#include "kernel/types.h"
#include "user/user.h"

#define PAGES 180


void print_stats(char *msg) {
    struct vmstats s;
    getvmstats(getpid(), &s);
    printf("\n[%s] PID=%d\n", msg, getpid());
    printf("faults=%d evicted=%d swapin=%d swapout=%d resident=%d\n",
        s.page_faults, s.pages_evicted,
        s.pages_swapped_in, s.pages_swapped_out,
        s.resident_pages);
}

void worker(char *name) {
    printf("\n--- %s ---\n", name);

    char *ptr = sbrklazy(PAGES * 4096);

    // Phase 1- allocate + fault
    for(int i = 0; i < PAGES; i++) {
        ptr[i * 4096] = i;
    }

    print_stats("AFTER ALLOCATION");

    // Phase 2- reverse access → swap-in
    for(int i = PAGES-1; i >= 0; i--) {
        ptr[i * 4096] += 1;
    }

    print_stats("AFTER REUSE");

    exit(0);
}

int main() {
    printf("Workload4: Swap reuse + priority\n");

    if(fork() == 0) {
        worker("Child (lower priority)");
    }

    if(fork() == 0) {
        worker("Competing process");
    }

    wait(0);
    wait(0);

    exit(0);
}

