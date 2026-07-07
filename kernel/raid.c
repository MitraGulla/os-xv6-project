#include "types.h"
#include "param.h"
#include "memlayout.h"
#include "riscv.h"
#include "spinlock.h"
#include "sleeplock.h"
#include "proc.h"
#include "fs.h"     
#include "defs.h"
#include "buf.h"
#include "raid.h"

int current_raid_mode = RAID_0;
int disk_fail = -1; 

uint get_physical_block(uint logical_block, int *target_disk, int is_secondary) {
  uint disk_offset = 0;

  if (current_raid_mode == RAID_0) {
    *target_disk = logical_block % NUM_DISKS;   
    disk_offset = logical_block / NUM_DISKS;    
  } 
  else if (current_raid_mode == RAID_1) {
    int num_pairs = NUM_DISKS / 2; 
    int pair_index = logical_block % num_pairs; 
    int primary_disk = pair_index * 2;
    *target_disk = is_secondary ? (primary_disk + 1) : primary_disk;
    disk_offset = logical_block / num_pairs;
  } 
  else if (current_raid_mode == RAID_5) {
    uint stripe = logical_block / (NUM_DISKS - 1);
    int parity_disk = stripe % NUM_DISKS; 
    if (is_secondary) {
      *target_disk = parity_disk;
      disk_offset = stripe;
    } else {
      int pos = logical_block % (NUM_DISKS - 1);
      *target_disk = pos;
      if (*target_disk >= parity_disk) (*target_disk)++; 
      disk_offset = stripe;
    }
  }
  return FSSIZE + (*target_disk * RAID_DISK_SIZE) + disk_offset;
}

void raid_write(uint logical_block, char *data) {
  int target_disk;
  
  if (current_raid_mode == RAID_0) {
    uint phys_blk = get_physical_block(logical_block, &target_disk, 0);
    struct buf *b = bget(1, phys_blk); 
    memmove(b->data, data, BSIZE);
    bwrite(b);
    brelse(b);
  } 
  else if (current_raid_mode == RAID_1) {
    for(int mirror = 0; mirror < 2; mirror++) {
      uint phys_blk = get_physical_block(logical_block, &target_disk, mirror);
      struct buf *b = bget(1, phys_blk);
      memmove(b->data, data, BSIZE);
      bwrite(b);
      brelse(b);
    }
  }
  else if (current_raid_mode == RAID_5) {
    uint data_phys = get_physical_block(logical_block, &target_disk, 0);
    uint parity_phys = get_physical_block(logical_block, &target_disk, 1);
    
    struct buf *old_d_buf = bread(1, data_phys);
    struct buf *p_buf = bread(1, parity_phys);
    
    for(int i = 0; i < BSIZE; i++) {
        p_buf->data[i] ^= old_d_buf->data[i] ^ data[i]; 
    }
    
    memmove(old_d_buf->data, data, BSIZE);
    
    bwrite(old_d_buf);
    bwrite(p_buf);
    
    brelse(old_d_buf);
    brelse(p_buf);
  }
}


void raid_read(uint logical_block, char *data_out) {
  int target_disk;
  uint phys_blk=0;

  if (current_raid_mode == RAID_0) {
    phys_blk = get_physical_block(logical_block, &target_disk, 0);
  } 
  else if (current_raid_mode == RAID_1) {
    phys_blk = get_physical_block(logical_block, &target_disk, 0);
    if (target_disk == disk_fail) {
      phys_blk = get_physical_block(logical_block, &target_disk, 1);
    }
  }
  else if (current_raid_mode == RAID_5) {
    phys_blk = get_physical_block(logical_block, &target_disk, 0);
    if (target_disk == disk_fail) {
      int disk_fail = target_disk;
      uint stripe = logical_block / (NUM_DISKS - 1);
      int parity_disk = stripe % NUM_DISKS;

      memset(data_out, 0, BSIZE);
      for(int i = 0; i < NUM_DISKS; i++) {
          if (i == disk_fail) continue; 

          uint peer_blk;
          int peer_disk;
          if (i == parity_disk) {
              peer_blk = get_physical_block(logical_block, &peer_disk, 1); 
          } else {
              int pos = i;
              if (i > parity_disk) pos--;
              uint peer_logical = (stripe * (NUM_DISKS - 1)) + pos;
              peer_blk = get_physical_block(peer_logical, &peer_disk, 0); 
          }
          struct buf *peer_buf = bread(1, peer_blk);
          for(int j = 0; j < BSIZE; j++) data_out[j] ^= peer_buf->data[j]; 
          brelse(peer_buf);
      }
      return; 
    }
  }

  struct buf *b = bread(1, phys_blk);
  memmove(data_out, b->data, BSIZE);
  brelse(b);
}
