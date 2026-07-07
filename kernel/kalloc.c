// Physical memory allocator, for user processes,
// kernel stacks, page-table pages,
// and pipe buffers. Allocates whole 4096-byte pages.

#include "types.h"
#include "param.h"
#include "memlayout.h"
#include "spinlock.h"
#include "riscv.h"
#include "defs.h"
#include "proc.h"
#include "frame.h"

struct frame frame_table[MAX_PAGES];
struct spinlock frame_lock;
int clock_hand = 0;


void freerange(void *pa_start, void *pa_end);

extern char end[]; // first address after kernel.
                   // defined by kernel.ld.

struct run {
  struct run *next;
};

struct {
  struct spinlock lock;
  struct run *freelist;
} kmem;

void
kinit()
{
  initlock(&kmem.lock, "kmem");
  initlock(&frame_lock, "frame");
  freerange(end, (void*)PHYSTOP);
}

void
freerange(void *pa_start, void *pa_end)
{
  char *p;
  p = (char*)PGROUNDUP((uint64)pa_start);
  for(; p + PGSIZE <= (char*)pa_end; p += PGSIZE)
    kfree(p);
}

// Free the page of physical memory pointed at by pa,
// which normally should have been returned by a
// call to kalloc().  (The exception is when
// initializing the allocator; see kinit above.)
void
kfree(void *pa)
{
  struct run *r;

  if(((uint64)pa % PGSIZE) != 0 || (char*)pa < end || (uint64)pa >= PHYSTOP)
    panic("kfree");

  // Fill with junk to catch dangling refs.
  memset(pa, 1, PGSIZE);

  r = (struct run*)pa;

  acquire(&kmem.lock);
  r->next = kmem.freelist;
  kmem.freelist = r;
  release(&kmem.lock);
}

// Allocate one 4096-byte page of physical memory.
// Returns a pointer that the kernel can use.
// Returns 0 if the memory cannot be allocated.
void *
kalloc(void)
{
  struct run *r;

  acquire(&kmem.lock);
  r = kmem.freelist;
  if(r)
    kmem.freelist = r->next;
  release(&kmem.lock);

  if(r)
    memset((char*)r, 5, PGSIZE); // fill with junk
  return (void*)r;
}


// void kfree_user(uint64 pa) {
//   acquire(&frame_lock);

//   for(int i = 0; i < MAX_PAGES; i++) {
//     if(frame_table[i].used==1 && frame_table[i].pa == pa) {
//       frame_table[i].used = 0;

//       if(frame_table[i].p) {
//         frame_table[i].p->resident_pages--;
//       }
//       break;
//     }
//   }
//   release(&frame_lock);
//   kfree((void*)pa); 
// }

void kfree_user(uint64 pa){
  acquire(&frame_lock);
  int is_pinned = 0;
  
  for(int i=0;i<MAX_PAGES;i++){
    // CHANGE: Check if the frame is pinned
    if(frame_table[i].used == 2 && frame_table[i].pa == pa) {
      is_pinned = 1; // The frame is undergoing I/O, do not touch!
      break;
    }
    
    // CHANGE: Only clear the frame if it's actively used (1)
    if(frame_table[i].used == 1 && frame_table[i].pa == pa){
      frame_table[i].used=0;
      if(frame_table[i].p){
        frame_table[i].p->resident_pages--;
      }
      frame_table[i].p=0;
      frame_table[i].va=0;
      frame_table[i].pa=0;
      frame_table[i].ref_bit=0;
      break;
    }
  }
  release(&frame_lock);
  
  // CHANGE: Only free the physical memory if it wasn't pinned
  if(!is_pinned){
    kfree((void*)pa);
  }
}

int select_victim() {
  int best_index = -1;
  int best_level = -1; 
  int scanned = 0;

  // finding lowest priority level among all processes
  for(int i = 0; i < MAX_PAGES; i++) {
    struct frame *f = &frame_table[i];
    if(f->used==1 && f->p) {
      if(best_level < f->p->curr_qlevel) {
        best_level = f->p->curr_qlevel;
      }
    }
  }

  if(best_level == -1)
    panic("select victim: no valid frames");

  while(scanned < MAX_PAGES*2) {
    int curr = clock_hand;
    clock_hand = (clock_hand + 1) % MAX_PAGES;
    struct frame *f = &frame_table[curr];

    if(f->used==1 && f->p && f->p->pagetable) {

      if(f->p->curr_qlevel != best_level) {
        scanned++;
        continue;
      }

      pte_t *pte = walk(f->p->pagetable, f->va, 0);

      if(!pte || !(*pte & PTE_V)) {
        scanned++;
        continue; 
      }
      
      if(PTE2PA(*pte) != f->pa) {
        scanned++;
        continue;
      }

      if(*pte & PTE_A) {
        f->ref_bit = 1;
        *pte &= ~PTE_A;
        sfence_vma();
      } 
      
      // 2. Check the software bit instead of just the hardware bit
      if(f->ref_bit == 1) {
        f->ref_bit = 0; // Give it one more chance, consume the grace period
      } else {
        best_index = curr; // Evict!
        return best_index;
      }

      // if(*pte & PTE_A) {
      //   *pte &= ~PTE_A;
      //   sfence_vma();
      // } 
      // else {
      //   best_index = curr;
      //   return best_index;
      // }

    }

    scanned++;
  }

  scanned = 0;
  while(scanned < MAX_PAGES * 2) {
    int curr = clock_hand;
    clock_hand = (clock_hand + 1) % MAX_PAGES;
    struct frame *f = &frame_table[curr];

    if(f->used==1 && f->p && f->p->pagetable) {

      pte_t *pte = walk(f->p->pagetable, f->va, 0);

      if(!pte || !(*pte & PTE_V)) {
        scanned++;
        continue;
      }

      if(PTE2PA(*pte) != f->pa) {
        scanned++;
        continue;
      }

      if(*pte & PTE_A) {
        f->ref_bit = 1;
        *pte &= ~PTE_A;
        sfence_vma();
      } 
      
      // 2. Check the software bit instead of just the hardware bit
      if(f->ref_bit == 1) {
        f->ref_bit = 0; // Give it one more chance, consume the grace period
      } else {
        best_index = curr; // Evict!
        return best_index;
      }

      // if(*pte & PTE_A) {
      //   *pte &= ~PTE_A;
      //   sfence_vma();
      // } 
      // else {
      //   best_index = curr;
      //   return best_index;
      // }
    }

    scanned++;
  }
  panic("select_victim: no victim found");
}

/*int select_victim() {
  int best_index = -1;
  int best_level = -1; 
  int scanned = 0;

  while(scanned < MAX_PAGES*2){
    int curr = clock_hand;
    clock_hand = (clock_hand + 1) % MAX_PAGES;

    if(frame_table[curr].used && frame_table[curr].p) {

      if(frame_table[curr].p->pagetable == 0) {
        scanned++;
        continue;
      }

      pte_t *pte = walk(frame_table[curr].p->pagetable, frame_table[curr].va, 0);

      if(!pte || !(*pte & PTE_V)) {
        scanned++;
        continue; 
      }
      
      if(PTE2PA(*pte) != frame_table[curr].pa) {
        scanned++;
        continue;
      }

      if(*pte & PTE_A) {
        frame_table[curr].ref_bit = 1;
        *pte &= ~PTE_A;
        sfence_vma();
      }

      if(frame_table[curr].ref_bit == 0) {
        int level = frame_table[curr].p->curr_qlevel;

        if(level > best_level) {
          best_level = level;
          best_index = curr;

          if(best_level == 3){
            return best_index;
          }
        }
      } 
      else {
        frame_table[curr].ref_bit = 0;
      }
    }

    scanned++;
  }

  if(best_index == -1)
    panic("select_victim: no victim found");

  return best_index;
}*/


void* kalloc_user(uint64 va, struct proc *p) {
  acquire(&frame_lock);

  int slot= -1;
  uint64 pa=0;

  for(int i = 0; i < MAX_PAGES; i++) {
    if(frame_table[i].used == 0) {
      slot = i;
      break;
    }
  }

  if(slot != -1) {
    void *mem = kalloc();
    if(mem != 0) {
      pa = (uint64)mem;
    }
  }

  if(slot== -1 || pa==0) {

    slot = select_victim();
    struct frame *f = &frame_table[slot];


    struct proc *victim_p = f->p;
    uint64 victim_va = f->va;
    uint64 victim_pa = f->pa;

    f->used=2;

    release(&frame_lock);

    // 3. Now it is safe to sleep while waiting for the disk
    swap_out_page(victim_p, victim_va, victim_pa);

    // 4. Re-acquire the lock to safely update the frame table
    acquire(&frame_lock);

    pa = victim_pa;
  }

  frame_table[slot].pa = pa;
  frame_table[slot].va = PGROUNDDOWN(va);
  frame_table[slot].p  = p;
  frame_table[slot].used = 1;
  frame_table[slot].ref_bit = 1;

  p->resident_pages++;

  release(&frame_lock);
  return (void*)pa;
} 

