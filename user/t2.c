// In memory swap space

#include "kernel/types.h"
#include "user/user.h"

#define PAGES 45


void print_stats(char *msg) {
    struct vmstats s;
    getvmstats(getpid(), &s);
    printf("\n[%s] faults=%d\n", msg, s.page_faults);
}

int main() {
    printf("Workload2: Fault only once per page\n");

    char *ptr = sbrklazy(PAGES * 4096);

    print_stats("BEFORE");

    // First pass → faults
    for(int i = 0; i < PAGES; i++) {
        ptr[i * 4096] = 1;
    }

    print_stats("AFTER FIRST PASS");

    // Second pass → no new faults
    for(int i = 0; i < PAGES; i++) {
        ptr[i * 4096] += 1;
    }

    print_stats("AFTER SECOND PASS");

    exit(0);

}

