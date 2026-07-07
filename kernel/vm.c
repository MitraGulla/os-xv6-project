#include "param.h"
#include "types.h"
#include "memlayout.h"
#include "elf.h"
#include "riscv.h"
#include "defs.h"
#include "spinlock.h"
#include "proc.h"
#include "fs.h"
#include "frame.h"

/*
 * the kernel's page table.
 */
pagetable_t kernel_pagetable;

extern char etext[];  // kernel.ld sets this to end of kernel code.

extern char trampoline[]; // trampoline.S=


struct swap_entry swap_table[MAX_SWAP_PAGES];
// char swap_space[MAX_SWAP_PAGES][PGSIZE];
struct spinlock swap_lock;


#define BLKS_PER_PAGE (PGSIZE / BSIZE)
extern void raid_write(uint logical_block, char *data);
extern void raid_read(uint logical_block, char *data_out);

// Make a direct-map page table for the kernel.
pagetable_t
kvmmake(void)
{
  pagetable_t kpgtbl;

  kpgtbl = (pagetable_t) kalloc();
  memset(kpgtbl, 0, PGSIZE);

  // uart registers
  kvmmap(kpgtbl, UART0, UART0, PGSIZE, PTE_R | PTE_W);

  // virtio mmio disk interface
  kvmmap(kpgtbl, VIRTIO0, VIRTIO0, PGSIZE, PTE_R | PTE_W);

  // PLIC
  kvmmap(kpgtbl, PLIC, PLIC, 0x4000000, PTE_R | PTE_W);

  // map kernel text executable and read-only.
  kvmmap(kpgtbl, KERNBASE, KERNBASE, (uint64)etext-KERNBASE, PTE_R | PTE_X);

  // map kernel data and the physical RAM we'll make use of.
  kvmmap(kpgtbl, (uint64)etext, (uint64)etext, PHYSTOP-(uint64)etext, PTE_R | PTE_W);

  // map the trampoline for trap entry/exit to
  // the highest virtual address in the kernel.
  kvmmap(kpgtbl, TRAMPOLINE, (uint64)trampoline, PGSIZE, PTE_R | PTE_X);

  // allocate and map a kernel stack for each process.
  proc_mapstacks(kpgtbl);
  
  return kpgtbl;
}

// add a mapping to the kernel page table.
// only used when booting.
// does not flush TLB or enable paging.
void
kvmmap(pagetable_t kpgtbl, uint64 va, uint64 pa, uint64 sz, int perm)
{
  if(mappages(kpgtbl, va, sz, pa, perm) != 0)
    panic("kvmmap");
}

// Initialize the kernel_pagetable, shared by all CPUs.
void
kvminit(void)
{
  initlock(&swap_lock, "swap_space");
  for(int i = 0; i < MAX_SWAP_PAGES; i++){
    swap_table[i].used = 0;
  }
  kernel_pagetable = kvmmake();
}

// Switch the current CPU's h/w page table register to
// the kernel's page table, and enable paging.
void
kvminithart()
{
  // wait for any previous writes to the page table memory to finish.
  sfence_vma();

  w_satp(MAKE_SATP(kernel_pagetable));

  // flush stale entries from the TLB.
  sfence_vma();
}

// Return the address of the PTE in page table pagetable
// that corresponds to virtual address va.  If alloc!=0,
// create any required page-table pages.
//
// The risc-v Sv39 scheme has three levels of page-table
// pages. A page-table page contains 512 64-bit PTEs.
// A 64-bit virtual address is split into five fields:
//   39..63 -- must be zero.
//   30..38 -- 9 bits of level-2 index.
//   21..29 -- 9 bits of level-1 index.
//   12..20 -- 9 bits of level-0 index.
//    0..11 -- 12 bits of byte offset within the page.
pte_t *
walk(pagetable_t pagetable, uint64 va, int alloc)
{
  if(va >= MAXVA)
    panic("walk");

  for(int level = 2; level > 0; level--) {
    pte_t *pte = &pagetable[PX(level, va)];
    if(*pte & PTE_V) {
      pagetable = (pagetable_t)PTE2PA(*pte);
    } else {
      if(!alloc || (pagetable = (pde_t*)kalloc()) == 0)
        return 0;
      memset(pagetable, 0, PGSIZE);
      *pte = PA2PTE(pagetable) | PTE_V;
    }
  }
  return &pagetable[PX(0, va)];
}

// Look up a virtual address, return the physical address,
// or 0 if not mapped.
// Can only be used to look up user pages.
uint64
walkaddr(pagetable_t pagetable, uint64 va)
{
  pte_t *pte;
  uint64 pa;

  if(va >= MAXVA)
    return 0;

  pte = walk(pagetable, va, 0);
  if(pte == 0)
    return 0;
  if((*pte & PTE_V) == 0)
    return 0;
  if((*pte & PTE_U) == 0)
    return 0;
  pa = PTE2PA(*pte);
  return pa;
}

// Create PTEs for virtual addresses starting at va that refer to
// physical addresses starting at pa.
// va and size MUST be page-aligned.
// Returns 0 on success, -1 if walk() couldn't
// allocate a needed page-table page.
int
mappages(pagetable_t pagetable, uint64 va, uint64 size, uint64 pa, int perm)
{
  uint64 a, last;
  pte_t *pte;

  if((va % PGSIZE) != 0)
    panic("mappages: va not aligned");

  if((size % PGSIZE) != 0)
    panic("mappages: size not aligned");

  if(size == 0)
    panic("mappages: size");
  
  a = va;
  last = va + size - PGSIZE;
  for(;;){
    if((pte = walk(pagetable, a, 1)) == 0)
      return -1;
    if(*pte & PTE_V)
      panic("mappages: remap");
    *pte = PA2PTE(pa) | perm | PTE_V;
    if(a == last)
      break;
    a += PGSIZE;
    pa += PGSIZE;
  }
  return 0;
}

// create an empty user page table.
// returns 0 if out of memory.
pagetable_t
uvmcreate()
{
  pagetable_t pagetable;
  pagetable = (pagetable_t) kalloc();
  if(pagetable == 0)
    return 0;
  memset(pagetable, 0, PGSIZE);
  return pagetable;
}


// Remove npages of mappings starting from va. va must be
// page-aligned. It's OK if the mappings don't exist.
// Optionally free the physical memory.
void
uvmunmap(pagetable_t pagetable, uint64 va, uint64 npages, int do_free)
{
  uint64 a;
  pte_t *pte;

  if((va % PGSIZE) != 0)
    panic("uvmunmap: not aligned");

  for(a = va; a < va + npages*PGSIZE; a += PGSIZE){

    if((pte = walk(pagetable, a, 0)) == 0)
      continue;

    if ((*pte & PTE_V)==0 && (*pte & PTE_S)==0){
      continue;
    }
    if (do_free){
      if(*pte & PTE_V){
        uint64 pa = PTE2PA(*pte);
        kfree_user(pa); 
      }
      else if(*pte & PTE_S){
        int idx = (*pte >> 10);
        free_swapslot(idx);
      }
    }
    *pte = 0;
  }
}

// Allocate PTEs and physical memory to grow a process from oldsz to
// newsz, which need not be page aligned.  Returns new size or 0 on error.
uint64
uvmalloc(pagetable_t pagetable, uint64 oldsz, uint64 newsz, int xperm)
{
  char *mem;
  uint64 a;

  struct proc *p = myproc();

  if(newsz < oldsz)
    return oldsz;

  oldsz = PGROUNDUP(oldsz);
  for(a = oldsz; a < newsz; a += PGSIZE){
    // mem = kalloc();

    mem = (char *)kalloc_user(a, p);

    if(mem == 0){
      uvmdealloc(pagetable, a, oldsz);
      return 0;
    }
    memset(mem, 0, PGSIZE);
    if(mappages(pagetable, a, PGSIZE, (uint64)mem, PTE_R|PTE_U|xperm) != 0){
      // kfree(mem);

      kfree_user((uint64)mem);

      uvmdealloc(pagetable, a, oldsz);
      return 0;
    }
  }
  return newsz;
}

// Deallocate user pages to bring the process size from oldsz to
// newsz.  oldsz and newsz need not be page-aligned, nor does newsz
// need to be less than oldsz.  oldsz can be larger than the actual
// process size.  Returns the new process size.
uint64
uvmdealloc(pagetable_t pagetable, uint64 oldsz, uint64 newsz)
{
  if(newsz >= oldsz)
    return oldsz;

  if(PGROUNDUP(newsz) < PGROUNDUP(oldsz)){
    int npages = (PGROUNDUP(oldsz) - PGROUNDUP(newsz)) / PGSIZE;
    uvmunmap(pagetable, PGROUNDUP(newsz), npages, 1);
  }

  return newsz;
}

// Recursively free page-table pages.
// All leaf mappings must already have been removed.
void
freewalk(pagetable_t pagetable)
{
  // there are 2^9 = 512 PTEs in a page table.
  for(int i = 0; i < 512; i++){
    pte_t pte = pagetable[i];
    if((pte & PTE_V) && (pte & (PTE_R|PTE_W|PTE_X)) == 0){
      // this PTE points to a lower-level page table.
      uint64 child = PTE2PA(pte);
      freewalk((pagetable_t)child);
      pagetable[i] = 0;
    } else if(pte & PTE_V){
      panic("freewalk: leaf");
    }
  }
  kfree((void*)pagetable);
}

// Free user memory pages,
// then free page-table pages.
void
uvmfree(pagetable_t pagetable, uint64 sz)
{
  if(sz > 0)
    uvmunmap(pagetable, 0, PGROUNDUP(sz)/PGSIZE, 1);
  freewalk(pagetable);
}

static int
copy_swapped_mapping(pagetable_t new, uint64 va, pte_t src_pte, struct proc *np)
{
  pte_t *new_pte;
  int old_idx, new_idx;
  uint flags;
  uint old_base, new_base;
  char buf[BSIZE];
  

  old_idx = (int)(src_pte >> 10);
  if(old_idx < 0 || old_idx >= MAX_SWAP_PAGES)
    panic("uvmcopy: bad swap index");

  if((new_pte = walk(new, va, 1)) == 0)
    return -1;
  if(*new_pte & (PTE_V | PTE_S))
    panic("uvmcopy: remap swapped");

  
  if((new_idx = swap_alloc(np)) < 0)
    return -1;

  old_base = old_idx * BLKS_PER_PAGE;
  new_base = new_idx * BLKS_PER_PAGE;
  
  for(int j = 0; j < BLKS_PER_PAGE; j++) {
    raid_read(old_base + j, buf);
    raid_write(new_base + j, buf);
  }

  flags = PTE_FLAGS(src_pte);
  flags = (flags & ~PTE_V) | PTE_S;
  *new_pte = ((uint64)new_idx << 10) | flags;
  return 0;
}

int
uvmcopy(pagetable_t old, pagetable_t new, uint64 sz, struct proc *np)
{
  pte_t *pte;
  uint64 pa, i;
  uint flags;
  char *mem;

  for(i = 0; i < sz; i += PGSIZE){
    if((pte = walk(old, i, 0)) == 0)
      continue;   
    
    if(*pte & PTE_V){
      pa = PTE2PA(*pte);
      flags = PTE_FLAGS(*pte);
      
      if((mem = kalloc_user(i, np)) == 0)
        goto err;
        
      memmove(mem, (char*)pa, PGSIZE);
      
      if(mappages(new, i, PGSIZE, (uint64)mem, flags) != 0){
        kfree_user((uint64)mem);
        goto err;
      }
    }

    else if(*pte & PTE_S){
      if(copy_swapped_mapping(new, i, *pte, np) != 0)
        goto err;
    }
    
  }
  return 0;

 err:
  uvmunmap(new, 0, i / PGSIZE, 1);
  return -1;
}


// mark a PTE invalid for user access.
// used by exec for the user stack guard page.
void
uvmclear(pagetable_t pagetable, uint64 va)
{
  pte_t *pte;
  
  pte = walk(pagetable, va, 0);
  if(pte == 0)
    panic("uvmclear");
  *pte &= ~PTE_U;
}

// Copy from kernel to user.
// Copy len bytes from src to virtual address dstva in a given page table.
// Return 0 on success, -1 on error.
int
copyout(pagetable_t pagetable, uint64 dstva, char *src, uint64 len)
{
  uint64 n, va0, pa0;
  pte_t *pte;

  while(len > 0){
    va0 = PGROUNDDOWN(dstva);
    if(va0 >= MAXVA)
      return -1;
  
    pa0 = walkaddr(pagetable, va0);
    if(pa0 == 0) {
      if((pa0 = vmfault(pagetable, va0, 0)) == 0) {
        return -1;
      }
    }

    pte = walk(pagetable, va0, 0);
    // forbid copyout over read-only user text pages.
    if((*pte & PTE_W) == 0)
      return -1;
      
    n = PGSIZE - (dstva - va0);
    if(n > len)
      n = len;
    memmove((void *)(pa0 + (dstva - va0)), src, n);

    len -= n;
    src += n;
    dstva = va0 + PGSIZE;
  }
  return 0;
}

// Copy from user to kernel.
// Copy len bytes to dst from virtual address srcva in a given page table.
// Return 0 on success, -1 on error.
int
copyin(pagetable_t pagetable, char *dst, uint64 srcva, uint64 len)
{
  uint64 n, va0, pa0;

  while(len > 0){
    va0 = PGROUNDDOWN(srcva);
    pa0 = walkaddr(pagetable, va0);
    if(pa0 == 0) {
      if((pa0 = vmfault(pagetable, va0, 0)) == 0) {
        return -1;
      }
    }
    n = PGSIZE - (srcva - va0);
    if(n > len)
      n = len;
    memmove(dst, (void *)(pa0 + (srcva - va0)), n);

    len -= n;
    dst += n;
    srcva = va0 + PGSIZE;
  }
  return 0;
}

// Copy a null-terminated string from user to kernel.
// Copy bytes to dst from virtual address srcva in a given page table,
// until a '\0', or max.
// Return 0 on success, -1 on error.
int
copyinstr(pagetable_t pagetable, char *dst, uint64 srcva, uint64 max)
{
  uint64 n, va0, pa0;
  int got_null = 0;

  while(got_null == 0 && max > 0){
    va0 = PGROUNDDOWN(srcva);
    pa0 = walkaddr(pagetable, va0);
    if(pa0 == 0)
      return -1;
    n = PGSIZE - (srcva - va0);
    if(n > max)
      n = max;

    char *p = (char *) (pa0 + (srcva - va0));
    while(n > 0){
      if(*p == '\0'){
        *dst = '\0';
        got_null = 1;
        break;
      } else {
        *dst = *p;
      }
      --n;
      --max;
      p++;
      dst++;
    }

    srcva = va0 + PGSIZE;
  }
  if(got_null){
    return 0;
  } else {
    return -1;
  }
}

// allocate and map user memory if process is referencing a page
// that was lazily allocated in sys_sbrk().
// returns 0 if va is invalid or already mapped, or if
// out of physical memory, and physical address if successful.
/*uint64
vmfault(pagetable_t pagetable, uint64 va, int read)
{
  uint64 mem;
  struct proc *p = myproc();

  if (va >= p->sz)
    return 0;
  va = PGROUNDDOWN(va);
  if(ismapped(pagetable, va)) {
    return 0;
  }

  mem = (uint64) kalloc();
  if(mem == 0)
    return 0;
  memset((void *) mem, 0, PGSIZE);
  if (mappages(p->pagetable, va, PGSIZE, mem, PTE_W|PTE_U|PTE_R) != 0) {
    kfree((void *)mem);
    return 0;
  }
  return mem;
} */

int
ismapped(pagetable_t pagetable, uint64 va)
{
  pte_t *pte = walk(pagetable, va, 0);
  if (pte == 0) {
    return 0;
  }
  if (*pte & PTE_V){
    return 1;
  }
  return 0;
}


uint64
vmfault(pagetable_t pagetable, uint64 va, int read)
{

  uint64 mem;
  struct proc *p = myproc();

  if (va >= p->sz)
    return 0;
  va = PGROUNDDOWN(va);
  p->page_faults++;

  if(ismapped(pagetable, va)) {
    return 0;
  }
  pte_t *pte = walk(pagetable, va, 0);

  mem = (uint64) kalloc_user(va, p);
  if(mem == 0) return 0;


  if (pte && (*pte & PTE_S)) {
    swap_in_page(p, va, mem);
    return mem;
  } 
  else {
    memset((void *) mem, 0, PGSIZE);
    
    if (mappages(p->pagetable, va, PGSIZE, mem, PTE_W|PTE_U|PTE_R) != 0) {
      kfree_user(mem);
      return 0;
    }
    return mem;
  }
}


int swap_alloc(struct proc *p) {
  acquire(&swap_lock);
  for(int i = 0; i < MAX_SWAP_PAGES; i++){
    if(swap_table[i].used == 0){
      swap_table[i].used = 1;
      swap_table[i].p = p;

      release(&swap_lock);
      return i;
    }
  }
  release(&swap_lock);
  return -1;
}

void swap_out_page(struct proc *p, uint64 va, uint64 pa) {
  int idx = swap_alloc(p);
  if(idx < 0) panic("swap space is full");

  pte_t *pte = walk(p->pagetable, va, 0);
  if(pte == 0 || (*pte & PTE_V) == 0) panic("swap_out_page: invalid PTE");

  int flags = PTE_FLAGS(*pte);
  flags = (flags & ~PTE_V) | PTE_S;
  *pte = ((uint64)idx << 10) | flags;
  sfence_vma();

  uint base_logical_block = idx * BLKS_PER_PAGE;
  // int proc_priority = p->curr_qlevel; 

  // Push chunks to RAID layer
  for(int i = 0; i < BLKS_PER_PAGE; i++) {
    raid_write(base_logical_block + i, (char*)(pa + (i * BSIZE)));
    // raid_write(base_logical_block + i, (char*)(pa + (i * BSIZE)), proc_priority);
  }

  p->resident_pages--;
  p->pages_evicted++;
  p->pages_swapped_out++;
}


void swap_in_page(struct proc *p, uint64 va, uint64 new_pa) {
  pte_t *pte = walk(p->pagetable, va, 0);
  if(pte == 0) panic("swap_in_page: no pte");

  int idx = (*pte >> 10);
  if(idx < 0 || idx >= MAX_SWAP_PAGES) panic("swap_in_page: invalid index");

  uint base_logical_block = idx * BLKS_PER_PAGE;
  // int proc_priority = p->curr_qlevel;

  // Read chunks from RAID layer
  for(int i = 0; i < BLKS_PER_PAGE; i++) {
    raid_read(base_logical_block + i, (char*)(new_pa + (i * BSIZE)));
    // raid_read(base_logical_block + i, (char*)(new_pa + (i * BSIZE)), proc_priority);
  }

  free_swapslot(idx);

  int flags = PTE_FLAGS(*pte);
  flags = (flags & ~PTE_S) | PTE_V;
  *pte = PA2PTE(new_pa) | flags;

  p->pages_swapped_in++;
  sfence_vma();
}


void free_swapslot(int index) {
  if(index < 0 || index >= MAX_SWAP_PAGES) return;

  acquire(&swap_lock);
  // memset(swap_space[index],0,PGSIZE);
  swap_table[index].used = 0;
  swap_table[index].p = 0;

  release(&swap_lock);
}

/* void swap_out_page(struct proc *p, uint64 va, uint64 pa) {
  int idx = swap_alloc(p);
  if(idx < 0)
    panic("swap space is full");

  pte_t *pte = walk(p->pagetable, va, 0);
  if(pte == 0 || (*pte & PTE_V) == 0)
    panic("swap_out_page: invalid PTE");

  int flags = PTE_FLAGS(*pte);
  flags = (flags & ~PTE_V) | PTE_S;
  *pte = ((uint64)idx << 10) | flags;

  sfence_vma();

  memmove(swap_space[idx], (char*)pa, PGSIZE);

  p->resident_pages--;
  p->pages_evicted++;
  p->pages_swapped_out++;
} */



/* void swap_in_page(struct proc *p, uint64 va, uint64 new_pa) {

  pte_t *pte = walk(p->pagetable, va, 0);
  if(pte == 0)
    panic("swap_in_page: no pte");

  int idx = (*pte >> 10);
  if(idx < 0 || idx >= MAX_SWAP_PAGES)
    panic("swap_in_page: invalid index");

  memmove((char*)new_pa, swap_space[idx], PGSIZE);
  free_swapslot(idx);

  int flags = PTE_FLAGS(*pte);
  flags = (flags & ~PTE_S) | PTE_V;
  *pte = PA2PTE(new_pa) | flags;

  p->pages_swapped_in++;

  sfence_vma();
} */
