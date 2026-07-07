// Disk based swapping

#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"
#include "kernel/fcntl.h"

int main() {
    printf("Starting RAID 5 Reconstruction Test...\n");
    
    int fd = open("raid_test.dat", O_CREATE | O_RDWR);
    char write_buf[512];
    char read_buf[512];
    
    // Ensure array is healthy to start (-1 means no failure)
    setdiskfail(-1);
    
    // 1. Write structured data across multiple stripes
    printf("Writing baseline data to RAID array...\n");
    for(int i = 0; i < 20; i++) {
        memset(write_buf, i + 100, 512); // Fill with recognizable repeating byte
        write(fd, write_buf, 512);
    }
    close(fd);
    
    // 2. Loop through and simulate a failure for EVERY disk (0 to 3)
    for(int disk_to_fail = 0; disk_to_fail < 4; disk_to_fail++) {
        printf("\n--- Simulating failure of Disk %d ---\n", disk_to_fail);
        setdiskfail(disk_to_fail);
        
        // Read data back and verify reconstruction
        printf("Reading data back to trigger XOR reconstruction...\n");
        fd = open("raid_test.dat", O_RDONLY);
        
        int errors = 0;
        for(int i = 0; i < 20; i++) {
            read(fd, read_buf, 512);
            for(int j = 0; j < 512; j++) {
                if(read_buf[j] != (char)(i + 100)) {
                    errors++;
                }
            }
        }
        close(fd);
        
        if(errors == 0) {
            printf("RAID 5 Reconstruction PASSED for Disk %d failure.\n", disk_to_fail);
        } else {
            printf("RAID 5 Reconstruction FAILED for Disk %d: %d byte mismatch errors detected.\n", disk_to_fail, errors);
        }
        
        // Reset array to healthy state before testing the next disk
        printf("Resetting array health...\n");
        setdiskfail(-1);
    }
    
    printf("\nRAID 5 Comprehensive Failure Test Complete.\n");
    exit(0);
}
