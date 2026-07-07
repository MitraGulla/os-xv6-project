// In memory swap space

#include "kernel/types.h"
#include "user/user.h"

#define PAGES 200


void print_stats(char *msg) {
    struct vmstats s;
    getvmstats(getpid(), &s);
    printf("\n[%s]\n", msg);
    printf("faults=%d resident=%d\n",
        s.page_faults, s.resident_pages);
}

int main() {
    printf("Workload1: Lazy allocation + faults\n");

    print_stats("BEFORE");

    char *ptr = sbrklazy(PAGES * 4096);   // no allocation yet

    for(int i = 0; i < PAGES; i++) {
        ptr[i * 4096] = i;   // each access → page fault
        if(i % 40 == 0)
            printf("Touched %d pages\n", i);
    }

    print_stats("AFTER");

    exit(0);
}
