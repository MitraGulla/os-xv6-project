#include "types.h"
#include "param.h"
#include "memlayout.h"
#include "riscv.h"
#include "spinlock.h"
#include "proc.h"
#include "defs.h"

#define levels 4

struct cpu cpus[NCPU];

struct proc proc[NPROC];

struct proc *initproc;

int nextpid = 1;
struct spinlock pid_lock;

extern void forkret(void);
static void freeproc(struct proc *p);

extern char trampoline[]; // trampoline.S

int time_quantum[levels]={2,4,8,16};
struct spinlock index_lock;

// helps ensure that wakeups of wait()ing
// parents are not lost. helps obey the
// memory model when using p->parent.
// must be acquired before any p->lock.
struct spinlock wait_lock;


// Allocate a page for each process's kernel stack.
// Map it high in memory, followed by an invalid
// guard page.
void
proc_mapstacks(pagetable_t kpgtbl)
{
  struct proc *p;
  
  for(p = proc; p < &proc[NPROC]; p++) {
    char *pa = kalloc();
    if(pa == 0)
      panic("kalloc");
    uint64 va = KSTACK((int) (p - proc));
    kvmmap(kpgtbl, va, (uint64)pa, PGSIZE, PTE_R | PTE_W);
  }
}

// initialize the proc table.
void
procinit(void)
{
  struct proc *p;
  
  initlock(&pid_lock, "nextpid");
  initlock(&wait_lock, "wait_lock");
  initlock(&index_lock, "rr_indexes");

  for(p = proc; p < &proc[NPROC]; p++) {
      initlock(&p->lock, "proc");
      p->state = UNUSED;
      p->kstack = KSTACK((int) (p - proc));
  }
}

// Must be called with interrupts disabled,
// to prevent race with process being moved
// to a different CPU.
int
cpuid()
{
  int id = r_tp();
  return id;
}

// Return this CPU's cpu struct.
// Interrupts must be disabled.
struct cpu*
mycpu(void)
{
  int id = cpuid();
  struct cpu *c = &cpus[id];
  return c;
}

// Return the current struct proc *, or zero if none.
struct proc*
myproc(void)
{
  push_off();
  struct cpu *c = mycpu();
  struct proc *p = c->proc;
  pop_off();
  return p;
}

int
allocpid()
{
  int pid;
  
  acquire(&pid_lock);
  pid = nextpid;
  nextpid = nextpid + 1;
  release(&pid_lock);

  return pid;
}

// Look in the process table for an UNUSED proc.
// If found, initialize state required to run in the kernel,
// and return with p->lock held.
// If there are no free procs, or a memory allocation fails, return 0.
static struct proc*
allocproc(void)
{
  struct proc *p;

  for(p = proc; p < &proc[NPROC]; p++) {
    acquire(&p->lock);
    if(p->state == UNUSED) {
      goto found;
    } else {
      release(&p->lock);
    }
  }
  return 0;

found:
  p->pid = allocpid();
  p->state = USED;
  p->numsyscalls=0;

  // Allocate a trapframe page.
  if((p->trapframe = (struct trapframe *)kalloc()) == 0){
    freeproc(p);
    release(&p->lock);
    return 0;
  }

  // An empty user page table.
  p->pagetable = proc_pagetable(p);
  if(p->pagetable == 0){
    freeproc(p);
    release(&p->lock);
    return 0;
  }

  // Set up new context to start executing at forkret,
  // which returns to user space.
  memset(&p->context, 0, sizeof(p->context));
  p->context.ra = (uint64)forkret;
  p->context.sp = p->kstack + PGSIZE;

  p->curr_qlevel=0;
  p->curr_ticks=0;
  for(int i=0;i<levels;i++){
    p->ticks[i]=0;
  }
  p->num_scheduled=0;
  p->syscalls_start=0;


  /*for(int i = 0; i < MAX_SWAP_PAGES; i++){
    p->swap_table[i].valid = 0;
  }*/
  p->page_faults=0;
  p->pages_evicted=0;
  p->pages_swapped_in=0;
  p->pages_swapped_out=0;
  p->resident_pages=0;

  p->disk_reads=0;
  p->disk_writes=0;
  p->total_disk_latency=0;

  return p;
}

// free a proc structure and the data hanging from it,
// including user pages.
// p->lock must be held.
static void
freeproc(struct proc *p)
{
  if(p->trapframe)
    kfree((void*)p->trapframe);
  p->trapframe = 0;
  if(p->pagetable)
    proc_freepagetable(p->pagetable, p->sz);
  p->pagetable = 0;
  p->sz = 0;
  p->pid = 0;
  p->parent = 0;
  p->name[0] = 0;
  p->chan = 0;
  p->killed = 0;
  p->xstate = 0;
  p->state = UNUSED;
  p->numsyscalls=0;

  p->curr_qlevel=0;
  p->curr_ticks=0;
  for(int i=0;i<levels;i++){
    p->ticks[i]=0;
  }
  p->num_scheduled=0;
  p->syscalls_start=0;

  p->page_faults=0;
  p->pages_evicted=0;
  p->pages_swapped_in=0;
  p->pages_swapped_out=0;
  p->resident_pages=0;

  p->disk_reads=0;
  p->disk_writes=0;
  p->total_disk_latency=0;
}

// Create a user page table for a given process, with no user memory,
// but with trampoline and trapframe pages.
pagetable_t
proc_pagetable(struct proc *p)
{
  pagetable_t pagetable;

  // An empty page table.
  pagetable = uvmcreate();
  if(pagetable == 0)
    return 0;

  // map the trampoline code (for system call return)
  // at the highest user virtual address.
  // only the supervisor uses it, on the way
  // to/from user space, so not PTE_U.
  if(mappages(pagetable, TRAMPOLINE, PGSIZE,
              (uint64)trampoline, PTE_R | PTE_X) < 0){
    uvmfree(pagetable, 0);
    return 0;
  }

  // map the trapframe page just below the trampoline page, for
  // trampoline.S.
  if(mappages(pagetable, TRAPFRAME, PGSIZE,
              (uint64)(p->trapframe), PTE_R | PTE_W) < 0){
    uvmunmap(pagetable, TRAMPOLINE, 1, 0);
    uvmfree(pagetable, 0);
    return 0;
  }

  return pagetable;
}

// Free a process's page table, and free the
// physical memory it refers to.
void
proc_freepagetable(pagetable_t pagetable, uint64 sz)
{
  uvmunmap(pagetable, TRAMPOLINE, 1, 0);
  uvmunmap(pagetable, TRAPFRAME, 1, 0);
  uvmfree(pagetable, sz);
}

// Set up first user process.
void
userinit(void)
{
  struct proc *p;

  p = allocproc();
  initproc = p;
  
  p->cwd = namei("/");

  p->state = RUNNABLE;

  release(&p->lock);
}

// Grow or shrink user memory by n bytes.
// Return 0 on success, -1 on failure.
int
growproc(int n)
{
  uint64 sz;
  struct proc *p = myproc();

  sz = p->sz;
  if(n > 0){
    if(sz + n > TRAPFRAME) {
      return -1;
    }
    if((sz = uvmalloc(p->pagetable, sz, sz + n, PTE_W)) == 0) {
      return -1;
    }
  } else if(n < 0){
    sz = uvmdealloc(p->pagetable, sz, sz + n);
  }
  p->sz = sz;
  return 0;
}

// Create a new process, copying the parent.
// Sets up child kernel stack to return as if from fork() system call.
int
kfork(void)
{
  int i, pid;
  struct proc *np;
  struct proc *p = myproc();

  // Allocate process.
  if((np = allocproc()) == 0){
    return -1;
  }
  release(&np->lock);

  // Copy user memory from parent to child.
  if(uvmcopy(p->pagetable, np->pagetable, p->sz,np) < 0){
    acquire(&np->lock);
    freeproc(np);
    release(&np->lock);
    return -1;
  }
  acquire(&np->lock);
  np->sz = p->sz;

  // copy saved user registers.
  *(np->trapframe) = *(p->trapframe);

  // Cause fork to return 0 in the child.
  np->trapframe->a0 = 0;

  // increment reference counts on open file descriptors.
  for(i = 0; i < NOFILE; i++)
    if(p->ofile[i])
      np->ofile[i] = filedup(p->ofile[i]);
  np->cwd = idup(p->cwd);

  safestrcpy(np->name, p->name, sizeof(p->name));

  pid = np->pid;

  release(&np->lock);


  acquire(&wait_lock);
  np->parent = p;
  release(&wait_lock);

  acquire(&np->lock);
  np->state = RUNNABLE;
  release(&np->lock);

  return pid;
}

// Pass p's abandoned children to init.
// Caller must hold wait_lock.
void
reparent(struct proc *p)
{
  struct proc *pp;

  for(pp = proc; pp < &proc[NPROC]; pp++){
    if(pp->parent == p){
      pp->parent = initproc;
      wakeup(initproc);
    }
  }
}

// Exit the current process.  Does not return.
// An exited process remains in the zombie state
// until its parent calls wait().
void
kexit(int status)
{
  struct proc *p = myproc();

  if(p == initproc)
    panic("init exiting");

  // Close all open files.
  for(int fd = 0; fd < NOFILE; fd++){
    if(p->ofile[fd]){
      struct file *f = p->ofile[fd];
      fileclose(f);
      p->ofile[fd] = 0;
    }
  }

  begin_op();
  iput(p->cwd);
  end_op();
  p->cwd = 0;

  acquire(&wait_lock);

  // Give any children to init.
  reparent(p);

  // Parent might be sleeping in wait().
  wakeup(p->parent);
  
  acquire(&p->lock);

  p->xstate = status;
  p->state = ZOMBIE;

  release(&wait_lock);

  // Jump into the scheduler, never to return.
  sched();
  panic("zombie exit");
}

// Wait for a child process to exit and return its pid.
// Return -1 if this process has no children.
// int
// kwait(uint64 addr)
// {
//   struct proc *pp;
//   int havekids, pid;
//   struct proc *p = myproc();

//   acquire(&wait_lock);

//   for(;;){
//     // Scan through table looking for exited children.
//     havekids = 0;
//     for(pp = proc; pp < &proc[NPROC]; pp++){
//       if(pp->parent == p){
//         // make sure the child isn't still in exit() or swtch().
//         acquire(&pp->lock);

//         havekids = 1;
//         if(pp->state == ZOMBIE){
//           // Found one.
//           pid = pp->pid;
//           if(addr != 0 && copyout(p->pagetable, addr, (char *)&pp->xstate,
//                                   sizeof(pp->xstate)) < 0) {
//             release(&pp->lock);
//             release(&wait_lock);
//             return -1;
//           }
//           freeproc(pp);
//           release(&pp->lock);
//           release(&wait_lock);
//           return pid;
//         }
//         release(&pp->lock);
//       }
//     }

//     // No point waiting if we don't have any children.
//     if(!havekids || killed(p)){
//       release(&wait_lock);
//       return -1;
//     }
    
//     // Wait for a child to exit.
//     sleep(p, &wait_lock);  //DOC: wait-sleep
//   }
// }

int
kwait(uint64 addr)
{
  struct proc *pp;
  int havekids, pid;
  struct proc *p = myproc();

  acquire(&wait_lock);

  for(;;){
    // Scan through table looking for exited children.
    havekids = 0;
    for(pp = proc; pp < &proc[NPROC]; pp++){
      if(pp->parent == p){
        // make sure the child isn't still in exit() or swtch().
        acquire(&pp->lock);

        havekids = 1;
        if(pp->state == ZOMBIE){
          // Found one.
          pid = pp->pid;
          
          // 1. Copy the exit status locally while we hold the locks
          int child_xstate = pp->xstate; 

          // 2. Free the child process and drop ALL spinlocks 
          // BEFORE we attempt to access user memory.
          freeproc(pp);
          release(&pp->lock);
          release(&wait_lock);

          // 3. SAFE ZONE: We hold no locks here. If copyout causes a 
          // page fault and sleeps for disk I/O, it is completely safe.
          if(addr != 0 && copyout(p->pagetable, addr, (char *)&child_xstate,
                                  sizeof(child_xstate)) < 0) {
            return -1;
          }
          return pid;
        }
        release(&pp->lock);
      }
    }

    // No point waiting if we don't have any children.
    if(!havekids || killed(p)){
      release(&wait_lock);
      return -1;
    }
    
    // Wait for a child to exit.
    sleep(p, &wait_lock);  //DOC: wait-sleep
  }
}

// Per-CPU process scheduler.
// Each CPU calls scheduler() after setting itself up.
// Scheduler never returns.  It loops, doing:
//  - choose a process to run.
//  - swtch to start running that process.
//  - eventually that process transfers control
//    via swtch back to the scheduler.

/*void
scheduler(void)
{
  struct proc *p;
  struct cpu *c = mycpu();

  c->proc = 0;
  for(;;){
    // The most recent process to run may have had interrupts
    // turned off; enable them to avoid a deadlock if all
    // processes are waiting. Then turn them back off
    // to avoid a possible race between an interrupt
    // and wfi.
    intr_on();
    intr_off();

    int found = 0;
    for(p = proc; p < &proc[NPROC]; p++) {
      acquire(&p->lock);
      if(p->state == RUNNABLE) {
        // Switch to chosen process.  It is the process's job
        // to release its lock and then reacquire it
        // before jumping back to us.
        p->state = RUNNING;
        c->proc = p;
        swtch(&c->context, &p->context);

        // Process is done running for now.
        // It should have changed its p->state before coming back.
        c->proc = 0;
        found = 1;
      }
      release(&p->lock);
    }
    if(found == 0) {
      // nothing to run; stop running on this core until an interrupt.
      asm volatile("wfi");
    }
  }
    //int index = (rr_indexes[level] + i) % NPROC;
    //p=&proc[index];
}*/

int rr_indexes[levels]={0,0,0,0};
void scheduler(void){
  struct proc *p;
  struct cpu *c = mycpu();

  c->proc = 0;

  for(;;){
    intr_on();
    intr_off();

    int found=0;
    int level=0;

    for(level=0;level<4;level++){
      int start;
      int end;
      int s0,s1,e0,e1;
      acquire(&index_lock);
      s0=rr_indexes[level];
      e0=NPROC;

      s1=0;
      e1=rr_indexes[level];
      release(&index_lock);
      
      for(int j=0;j<2;j++){
        if (j==0) {
          start=s0;
          end=e0;
        }
        if (j==1) {
          start=s1;
          end=e1;
        }

        for(int i=start;i<end;i++){
          p=&proc[i];
          acquire(&p->lock);

          if (p->state==RUNNABLE && p->curr_qlevel==level){
            found=1;

            p->state=RUNNING;
            p->num_scheduled++;
            
            c->proc=p;
             if (p->curr_ticks == 0){
              p->syscalls_start=p->numsyscalls;
            } 

            acquire(&index_lock);
            rr_indexes[level]=(i+1)% NPROC;
            release(&index_lock);

            swtch(&c->context,&p->context);

            int time_slice=time_quantum[p->curr_qlevel];
            if (p->state==RUNNABLE && p->curr_ticks >= time_slice){

              int diff_s=(p->numsyscalls)-(p->syscalls_start);
              if (diff_s < p->curr_ticks && p->curr_qlevel<3){
                p->curr_qlevel++;
              }
              p->curr_ticks=0;
              p->syscalls_start=p->numsyscalls;
            }

            c->proc=0;
            found=1;
            release(&p->lock);
            break;
          }

          release(&p->lock);
        }
        if (found) break;
      }
      if (found) break;
    }
    
    if(found == 0) {
      // nothing to run; stop running on this core until an interrupt.
      asm volatile("wfi");
    }
  }
}

// Switch to scheduler.  Must hold only p->lock
// and have changed proc->state. Saves and restores
// intena because intena is a property of this
// kernel thread, not this CPU. It should
// be proc->intena and proc->noff, but that would
// break in the few places where a lock is held but
// there's no process.
void
sched(void)
{
  int intena;
  struct proc *p = myproc();

  if(!holding(&p->lock))
    panic("sched p->lock");
  if(mycpu()->noff != 1){
    printf("%d",mycpu()->noff);
    panic("sched locks");
  }
  if(p->state == RUNNING)
    panic("sched RUNNING");
  if(intr_get())
    panic("sched interruptible");

  intena = mycpu()->intena;
  swtch(&p->context, &mycpu()->context);
  mycpu()->intena = intena;
}

// Give up the CPU for one scheduling round.
void
yield(void)
{
  struct proc *p = myproc();
  acquire(&p->lock);
  p->state = RUNNABLE;
  sched();
  release(&p->lock);
}

void priority_boost(void){
  struct proc* p;

  for(p=proc;p<&proc[NPROC];p++){
    acquire(&p->lock);

    if (p->state==RUNNABLE){
      p->curr_qlevel=0;
      p->curr_ticks=0;
      p->syscalls_start=p->numsyscalls;
    }
    release(&p->lock);
  }
} 

// A fork child's very first scheduling by scheduler()
// will swtch to forkret.
void
forkret(void)
{
  extern char userret[];
  static int first = 1;
  struct proc *p = myproc();

  // Still holding p->lock from scheduler.
  release(&p->lock);

  if (first) {
    // File system initialization must be run in the context of a
    // regular process (e.g., because it calls sleep), and thus cannot
    // be run from main().
    fsinit(ROOTDEV);

    first = 0;
    // ensure other cores see first=0.
    __sync_synchronize();

    // We can invoke kexec() now that file system is initialized.
    // Put the return value (argc) of kexec into a0.
    p->trapframe->a0 = kexec("/init", (char *[]){ "/init", 0 });
    if (p->trapframe->a0 == -1) {
      panic("exec");
    }
  }

  // return to user space, mimicing usertrap()'s return.
  prepare_return();
  uint64 satp = MAKE_SATP(p->pagetable);
  uint64 trampoline_userret = TRAMPOLINE + (userret - trampoline);
  ((void (*)(uint64))trampoline_userret)(satp);
}

// Sleep on channel chan, releasing condition lock lk.
// Re-acquires lk when awakened.
void
sleep(void *chan, struct spinlock *lk)
{
  struct proc *p = myproc();
  
  // Must acquire p->lock in order to
  // change p->state and then call sched.
  // Once we hold p->lock, we can be
  // guaranteed that we won't miss any wakeup
  // (wakeup locks p->lock),
  // so it's okay to release lk.

  acquire(&p->lock);  //DOC: sleeplock1
  release(lk);

  // Go to sleep.
  p->chan = chan;
  p->state = SLEEPING;

  sched();

  // Tidy up.
  p->chan = 0;

  // Reacquire original lock.
  release(&p->lock);
  acquire(lk);
}

// Wake up all processes sleeping on channel chan.
// Caller should hold the condition lock.
void
wakeup(void *chan)
{
  struct proc *p;

  for(p = proc; p < &proc[NPROC]; p++) {
    if(p != myproc()){
      acquire(&p->lock);
      if(p->state == SLEEPING && p->chan == chan) {
        p->state = RUNNABLE;
      }
      release(&p->lock);
    }
  }
}

// Kill the process with the given pid.
// The victim won't exit until it tries to return
// to user space (see usertrap() in trap.c).
int
kkill(int pid)
{
  struct proc *p;

  for(p = proc; p < &proc[NPROC]; p++){
    acquire(&p->lock);
    if(p->pid == pid){
      p->killed = 1;
      if(p->state == SLEEPING){
        // Wake process from sleep().
        p->state = RUNNABLE;
      }
      release(&p->lock);
      return 0;
    }
    release(&p->lock);
  }
  return -1;
}

void
setkilled(struct proc *p)
{
  acquire(&p->lock);
  p->killed = 1;
  release(&p->lock);
}

int
killed(struct proc *p)
{
  int k;
  
  acquire(&p->lock);
  k = p->killed;
  release(&p->lock);
  return k;
}

// Copy to either a user address, or kernel address,
// depending on usr_dst.
// Returns 0 on success, -1 on error.
int
either_copyout(int user_dst, uint64 dst, void *src, uint64 len)
{
  struct proc *p = myproc();
  if(user_dst){
    return copyout(p->pagetable, dst, src, len);
  } else {
    memmove((char *)dst, src, len);
    return 0;
  }
}

// Copy from either a user address, or kernel address,
// depending on usr_src.
// Returns 0 on success, -1 on error.
int
either_copyin(void *dst, int user_src, uint64 src, uint64 len)
{
  struct proc *p = myproc();
  if(user_src){
    return copyin(p->pagetable, dst, src, len);
  } else {
    memmove(dst, (char*)src, len);
    return 0;
  }
}

// Print a process listing to console.  For debugging.
// Runs when user types ^P on console.
// No lock to avoid wedging a stuck machine further.
void
procdump(void)
{
  static char *states[] = {
  [UNUSED]    "unused",
  [USED]      "used",
  [SLEEPING]  "sleep ",
  [RUNNABLE]  "runble",
  [RUNNING]   "run   ",
  [ZOMBIE]    "zombie"
  };
  struct proc *p;
  char *state;

  printf("\n");
  for(p = proc; p < &proc[NPROC]; p++){
    if(p->state == UNUSED)
      continue;
    if(p->state >= 0 && p->state < NELEM(states) && states[p->state])
      state = states[p->state];
    else
      state = "???";
    printf("%d %s %s", p->pid, state, p->name);
    printf("\n");
  }
}


int Hello(void){
  printf("Hello from the kernel!\n");
  return 0;
}

int Getpid2(void){
  struct proc *p=myproc();
  int pid=p->pid;

  return pid;
}

int Getppid(void){
  struct proc *p=myproc();

  int ppid;
  acquire(&wait_lock);

  if (p->parent){
    acquire(&p->parent->lock);
    ppid=p->parent->pid;
    release(&p->parent->lock);
  }
  else ppid=-1;

  release(&wait_lock);
  return ppid;
}

int Getnumchild(void){
  struct proc *currproc = myproc();
  struct proc *p;
  int count=0;

  acquire(&wait_lock);
  for(p=proc;p<&proc[NPROC];p++){
    acquire(&p->lock);
    if (p->state!=ZOMBIE && p->parent==currproc ){
      count++;
    }
    release(&p->lock);
  }
  release(&wait_lock);
  return count;
}


int Getsyscount(void){
  struct proc *p=myproc();

  acquire(&p->lock);
  int count=p->numsyscalls;
  release(&p->lock);

  return count;

}

int Getchildsyscount(int pid){
  struct proc* curr_proc=myproc();
  struct proc *p;
  int numsys=-1;

  acquire(&wait_lock);
  for(p=proc;p<&proc[NPROC];p++){

    acquire(&p->lock); 
    if (p->parent==curr_proc ){

      if (p->pid==pid){
        numsys=p->numsyscalls;
        release(&p->lock);

        break;
      }
    }
    release(&p->lock);
  }
  release(&wait_lock);

  return numsys;
}

int Getlevel(void){
  struct proc* p=myproc();
  int level;

  acquire(&p->lock);
  level=p->curr_qlevel;
  release(&p->lock);

  return level;
}

int Getmlfqinfo(int pid,uint64 user_addr){
  struct proc* p;
  struct mlfqinfo temp_info;
  int found=0;

  for(p=proc;p<&proc[NPROC];p++){
    acquire(&p->lock);
    if (p->pid==pid){
      found=1;
      temp_info.level=p->curr_qlevel;

      temp_info.ticks[0]=p->ticks[0];
      temp_info.ticks[1]=p->ticks[1];
      temp_info.ticks[2]=p->ticks[2];
      temp_info.ticks[3]=p->ticks[3];

      temp_info.times_scheduled=p->num_scheduled;
      temp_info.total_syscalls=p->numsyscalls;

      release(&p->lock);
      break;
    }
    release(&p->lock);
  }

  if (found==0) return -1;

  struct proc* curr_proc=myproc();
  int val=copyout(curr_proc->pagetable,user_addr,(char *)&temp_info, sizeof(temp_info));
  if (val<0) return -1;
  return 0;
}


int
Getvmstats(int pid, uint64 addr)
{
  struct proc *p;

  for(p = proc; p < &proc[NPROC]; p++){
    acquire(&p->lock);
    if(p->state != UNUSED && p->pid == pid){

      struct vmstats stats;
      stats.page_faults = p->page_faults;
      stats.pages_evicted = p->pages_evicted;
      stats.pages_swapped_in = p->pages_swapped_in;
      stats.pages_swapped_out = p->pages_swapped_out;
      stats.resident_pages = p->resident_pages;

      stats.disk_reads = p->disk_reads;
      stats.disk_writes = p->disk_writes;


      uint total_io = p->disk_reads + p->disk_writes;
      
      if (total_io > 0) {
          stats.avg_disk_latency = p->total_disk_latency / total_io; 
      } else {
          stats.avg_disk_latency = 0;
      }

      release(&p->lock);

      if(copyout(myproc()->pagetable, addr, (char *)&stats, sizeof(stats)) < 0)
        return -1;
      
      return 0;
    }
    release(&p->lock);
  }

  return -1; 
}
