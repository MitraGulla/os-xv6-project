struct buf {
  int valid;   // has data been read from disk?
  int disk;    // does disk "own" buf?
  uint dev;
  uint blockno;
  struct sleeplock lock;
  uint refcnt;
  struct buf *prev; // LRU cache list
  struct buf *next;
  uchar data[BSIZE];

  struct proc *p;         // Process that initiated the request
  int is_write;           // 1 for write, 0 for read
  uint calculated_latency;
};

