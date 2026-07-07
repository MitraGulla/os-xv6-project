#ifndef VMFRAME_H
#define VMFRAME_H

#include "types.h"
#include "param.h"

struct proc;

#define MAX_PAGES 64
#define MAX_SWAP_PAGES 1024

struct frame {
  int used;
  struct proc *p;
  uint64 va;
  uint64 pa;
  int ref_bit;
};

extern struct frame frame_table[MAX_PAGES];
extern struct spinlock frame_lock;
extern int clock_hand;


struct swap_entry {
    int used;
    struct proc *p;
};
  
extern struct swap_entry swap_table[MAX_SWAP_PAGES];
extern struct spinlock swap_lock;

#endif
