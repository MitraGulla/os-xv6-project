// Disk based swapping

#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"
#include "kernel/fcntl.h"

#define PAGE_SIZE 4096
#define NUM_PAGES 50 

int main() {
    printf("Starting Swap Correctness Test (using sbrklazy)...\n");
    
    char *pages[NUM_PAGES];
    
    // Phase 1: Allocation and Writing
    printf("Allocating %d pages via sbrklazy and writing patterns...\n", NUM_PAGES);
    for (int i = 0; i < NUM_PAGES; i++) {
        pages[i] = sbrklazy(PAGE_SIZE);
        if ((uint64)pages[i] == (uint64)-1) {
            printf("sbrklazy failed at page %d\n", i);
            exit(1);
        }
        
        // Write a recognizable pattern to trigger lazy allocation and page faults
        for (int j = 0; j < PAGE_SIZE; j++) {
            pages[i][j] = (char)((i + j) % 256);
        }
    }
    
    printf("Memory populated. Forcing swap-out by allocating more...\n");
    
    // Force more allocations to ensure initial pages are evicted to disk
    char *force_evict[10];
    for(int i = 0; i < 10; i++) {
        force_evict[i] = sbrklazy(PAGE_SIZE);
        if ((uint64)force_evict[i] != (uint64)-1) {
            memset(force_evict[i], 0xAA, PAGE_SIZE);
        }
    }

    // Phase 2: Swap-in and Verification
    printf("Verifying original data (triggering swap-in)...\n");
    int errors = 0;
    for (int i = 0; i < NUM_PAGES; i++) {
        for (int j = 0; j < PAGE_SIZE; j++) {
            if (pages[i][j] != (char)((i + j) % 256)) {
                errors++;
                printf("Data corruption at page %d, offset %d!\n", i, j);
                break; // Stop checking this page on first error
            }
        }
    }
    
    if (errors == 0) {
        printf("Swap Correctness Test PASSED: All swapped-in data matches perfectly.\n");
    } else {
        printf("Swap Correctness Test FAILED: %d pages corrupted.\n", errors);
    }
    
    exit(0);
}
