# Concurrent Banking System 🏦

A multithreaded Concurrent Banking System built in C implementing core
Operating Systems concepts — OS semester project at FAST-NUCES.

## Modules Implemented

| Module | Concept |
|---|---|
| Threading & Scheduling | FCFS, Priority, Round Robin with Gantt charts |
| Synchronization | Mutex locks and Semaphores for shared account access |
| Deadlock Handling | Banker's Algorithm for safe/unsafe state detection |
| IPC | Message queues and pipes for customer-bank communication |
| Memory Management | FIFO and LRU page replacement with page fault metrics |

## Customer Types
- Regular Customers — deposits and withdrawals
- Premium Customers — higher scheduling priority
- Loan Applicants — Banker's Algorithm loan validation
- Corporate Clients — multiple threads per client
- VIP Customers — highest priority, preempts all others

## How to Run
1. Compile all files:
   gcc *.c -o banking_system -lpthread
2. Run:
   ./banking_system

## Tech
C | pthreads | POSIX IPC | Memory Simulation

## Course
CL2006 – Operating System Lab | FAST-NUCES CFD | Spring 2026
