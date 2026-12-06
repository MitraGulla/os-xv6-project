# xv6 Operating System Enhancements

This repository contains my course project for **CS3523: Operating Systems II** at **IIT Hyderabad**. The project is built upon the **MIT xv6 RISC-V** teaching operating system and extends its kernel through four programming assignments.

The extensions cover system call implementation, process management, CPU scheduling, virtual memory, page replacement, and disk-backed storage.

## Implemented Features

### 1. Custom System Calls

Extended the xv6 system call interface to provide additional process information, statistics, and kernel-level utilities.

- Process and parent process information
- Child process statistics
- Per-process system call accounting
- Kernel-level utility system calls

### 2. System Call Aware Multi-Level Feedback Queue (SC-MLFQ)

Replaced the default Round-Robin scheduler with a **System Call Aware Multi-Level Feedback Queue (SC-MLFQ)** scheduler.

- Four-level priority queue structure
- Round-Robin scheduling within each priority queue
- Dynamic priority adjustment based on system call behavior
- Periodic priority boosting to prevent process starvation
- Scheduler statistics exposed through system calls

### 3. Virtual Memory and Page Replacement

Extended the xv6 virtual memory subsystem with lazy allocation, page replacement, and swapping support.

- Lazy page allocation
- Clock page replacement algorithm
- Scheduler-aware page eviction using SC-MLFQ priorities
- Swap space management
- Page fault handling and page restoration
- Global frame table for tracking physical memory
- Per-process virtual memory statistics

### 4. Disk-Backed Swap and Storage Management

Extended the swapping subsystem by introducing a software-modeled disk layer with configurable disk scheduling and RAID mechanisms.

- Disk-backed swap space using simulated disk storage
- Configurable disk scheduling algorithms: First-Come, First-Served (FCFS) and Shortest Seek Time First (SSTF)
- RAID-backed storage implementations: RAID 0, RAID 1, and RAID 5, using four simulated disks
- Disk request queue management
- Disk I/O statistics and latency tracking
- Integration with virtual memory and scheduler subsystems

## Technologies

- **Language:** C
- **Operating System:** xv6 (RISC-V)
- **Emulation:** QEMU
- **Toolchain:** RISC-V GNU Toolchain

## Building and Running

### Prerequisites

- RISC-V GNU toolchain with support for the RISC-V 64-bit architecture
- QEMU with RISC-V system emulation support
- GNU Make

Ensure the required tools are installed and available in your shell's `PATH`.

### Build and Run

```bash
make qemu
```

## Acknowledgements

This project is based on [MIT xv6 RISC-V](https://github.com/mit-pdos/xv6-riscv), which provided the original operating system codebase. I extended it as part of the CS3523 course project at IIT Hyderabad. Thanks to the MIT PDOS team for developing and making xv6 available as an educational resource.

---

**Note:** This repository contains a modified version of the original MIT xv6 RISC-V codebase. The system calls, scheduling mechanisms, virtual memory extensions, and storage management features described above were implemented as part of the CS3523 course project at IIT Hyderabad. This repository is not an official MIT xv6 release.