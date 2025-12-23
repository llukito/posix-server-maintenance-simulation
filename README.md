# POSIX Server Room Maintenance Simulation

A high-performance multithreading simulation in C that coordinates two distinct teams of specialists—Hardware and Software—to set up a server room. This project focuses on solving the Producer-Consumer problem and managing shared resources without the use of global variables.

## 🚀 Overview

In this simulation, a server room consists of $N$ desks. Each desk requires a two-stage setup:
1. **Hardware Maintenance:** A hardware specialist must assemble the physical components.
2. **Software Installation:** Once hardware is ready, a software specialist installs the necessary OS and drivers.

The challenge lies in ensuring that software specialists only begin work on a desk once the hardware phase is complete, while allowing multiple specialists to work in parallel on different desks without conflicts.

## 🛠️ Technical Implementation

### 1. Shared Context Architecture (No Globals)
To maintain clean memory management and thread safety, the project avoids global variables. Instead, it uses a **Shared Context Pattern**:
* A `roomContext` structure acts as the "Single Source of Truth."
* A `WorkerArg` wrapper passes both the shared context and individual thread IDs to each worker.

### 2. Synchronization Primitives
* **Mutexes (Fine-grained Locking):** Each desk has its own `Desklock` to prevent race conditions during the "claiming" phase. A room-wide lock protects shared counters.
* **Semaphores:** * `hardwareWaits`: Limits the number of specialists inside the room to the number of available desks.
  * `softWaits`: Acts as a signaling mechanism (Producer-Consumer) to wake up software specialists as hardware tasks are completed.

### 3. The "Poison Pill" Exit Strategy
To prevent thread leakage or infinite hangs, the implementation features a broadcast-signal exit strategy. When the final software task is completed, the "last man out" signals all remaining waiting threads to wake up and terminate gracefully.

## 🏗️ Architecture Flow



1. **Hardware Team:** Enters room -> Claims desk -> Completes work -> Signals Software Team -> Leaves room.
2. **Software Team:** Waits for signal -> Enters room -> Claims ready desk -> Completes work -> Checks for room completion -> Leaves room.

## 💻 Requirements

- Linux/Unix environment
- GCC Compiler
- POSIX Threads library (`-lpthread`)
