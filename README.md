# C Thread Pool & Delayed Task Scheduler

A lightweight, deadlock-safe **POSIX Thread Pool** and **Min-Heap Delayed Task Scheduler** library written in C11. Designed around the producer-consumer concurrency pattern, it allows immediate task execution as well as millisecond-precision delayed task scheduling without busy-waiting.

## Key Features

- **Min-Heap Priority Queue ($O(\log n)$):** Orders scheduled tasks by monotonic execution timestamp (`run_at_ms`) while preserving FIFO order for equal timestamps via sequence numbers.
- **Self-Deadlock Prevention:** Worker threads release the pool mutex before invoking user task callbacks, allowing running tasks to safely submit nested sub-tasks (`recursive submit`).
- **Zero Busy-Waiting:** Uses `pthread_cond_timedwait` paired with monotonic clocks (`CLOCK_MONOTONIC` / `GetTickCount64`) so worker threads sleep until the earliest task deadline or new task arrival.
- **Graceful & Immediate Shutdown:** Supports draining all queued tasks (`SHUTDOWN_GRACEFUL`) or cancelling pending tasks immediately (`SHUTDOWN_IMMEDIATE`), performing `pthread_join` outside the critical section.
- **Opaque Pointer Encapsulation:** Hides internal synchronization primitives behind `threadpool_t` in `include/threadpool.h` to prevent external race conditions.

## Architecture Overview

```text
  threadpool_submit() / threadpool_schedule()
                     │
                     ▼  (Acquires pool->lock)
        ┌─────────────────────────┐
        │   Min-Heap Task Queue   │  ◄── Ordered by (run_at_ms, seq)
        └────────────┬────────────┘
                     │  pthread_cond_signal / timedwait
                     ▼
        ┌─────────────────────────┐
        │   Worker Thread Loop    │  ──► Releases pool->lock BEFORE execution
        └────────────┬────────────┘
                     │
                     ▼
           task.fn(task.arg)          (Executed concurrently outside lock)
```

## Project Structure

```text
c-threadpool-scheduler/
├── include/
│   ├── threadpool.h        # Public API & status codes
│   └── min_heap.h          # Priority queue interface
├── src/
│   ├── threadpool.c        # Worker loop, condvar timing & shutdown logic
│   └── min_heap.c          # Binary min-heap implementation
├── tests/
│   └── test_concurrency.c  # Throughput, ordering, recursive & shutdown tests
├── Makefile
├── LICENSE
└── README.md
```

## Build & Run Tests

### Using Make (Linux / macOS / Windows MinGW)
```bash
# Linux / macOS
make test

# Windows (MinGW-w64)
mingw32-make test
```

### Direct GCC Compilation
```bash
gcc -Wall -Wextra -std=c11 -O2 -Iinclude src/min_heap.c src/threadpool.c tests/test_concurrency.c -pthread -o test_pool
./test_pool
```

## Usage Example

```c
#include "threadpool.h"
#include <stdio.h>

void print_message(void *arg) {
    printf("Executed task: %s\n", (const char *)arg);
}

int main(void) {
    threadpool_t *pool = threadpool_create(4, 64);

    threadpool_schedule(pool, print_message, "Delayed 100ms", 100);
    threadpool_submit(pool, print_message, "Immediate task");

    threadpool_wait(pool);
    threadpool_destroy(pool, SHUTDOWN_GRACEFUL);
    return 0;
}
```

## Concurrency Guarantees

1. **Single Lock Discipline:** All queue mutations and state transitions are guarded by a single `pthread_mutex_t`, avoiding AB-BA lock-order inversions.
2. **Spurious Wakeup Safety:** Condition waits re-evaluate queue emptiness, shutdown flags, and monotonic deadlines inside a loop.
3. **Lock-Free Join:** `threadpool_destroy` broadcasts wakeups and unlocks the mutex prior to calling `pthread_join` across worker threads.
