// In memory swap space

#include "kernel/types.h"
#include "user/user.h"

#define PAGES 300


void print_stats(char *msg) {
    struct vmstats s;
    getvmstats(getpid(), &s);
    printf("\n[%s]\n", msg);
    printf("faults=%d evicted=%d swapout=%d resident=%d\n",
        s.page_faults, s.pages_evicted,
        s.pages_swapped_out, s.resident_pages);
}

int main() {
    printf("Workload3: Heavy replacement\n");

    print_stats("BEFORE");

    char *ptr = sbrklazy(PAGES * 4096);

    for(int round = 0; round < 2; round++) {
        for(int i = 0; i < PAGES; i++) {
            ptr[i * 4096] = i + round; 
        }
    }

    print_stats("AFTER");

    exit(0);
}
