// Disk based swapping

#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"

#define PGSIZE 4096
#define NUM_PAGES 20

int main() {
    printf("--- Dynamic Mid-Execution RAID 5 Failure Test ---\n");
    
    setfaileddisk(-1); // Ensure healthy start
    char *mem = sbrk(NUM_PAGES * PGSIZE);

    printf("[*] Phase 1: Writing to healthy array...\n");
    for(int i = 0; i < NUM_PAGES / 2; i++) {
        mem[i * PGSIZE] = 'A'; // Write first half
    }

    printf("[*] Phase 2: Simulating Disk 1 failure MID-EXECUTION...\n");
    setfaileddisk(1); // Pull the plug on Disk 1!

    printf("[*] Phase 3: Continuing to write to degraded array...\n");
    for(int i = NUM_PAGES / 2; i < NUM_PAGES; i++) {
        mem[i * PGSIZE] = 'B'; // Write second half
    }

    printf("[*] Phase 4: Validating entire memory space...\n");
    int errors = 0;
    
    // Validate Phase 1 data (Requires On-The-Fly Read Reconstruction)
    for(int i = 0; i < NUM_PAGES / 2; i++) {
        if (mem[i * PGSIZE] != 'A') errors++;
    }
    
    // Validate Phase 3 data (Requires Reconstruct-Write verification)
    for(int i = NUM_PAGES / 2; i < NUM_PAGES; i++) {
        if (mem[i * PGSIZE] != 'B') errors++;
    }

    if (errors == 0) {
        printf("[SUCCESS] RAID 5 handled dynamic hardware failure perfectly!\n");
    } else {
        printf("[FAILED] Detected %d corruptions after dynamic failure.\n", errors);
    }
    
    setfaileddisk(-1); // Reset for other tests
    exit(0);
}
