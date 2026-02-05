# Local File Synchronization System (FSS)

## Overview
A high-performance local directory mirroring tool written in C for Linux. The system monitors source directories in real-time and automatically synchronizes changes (creation, modification, deletion) to target directories. Unlike simple polling scripts, FSS utilizes the Linux Kernel API for efficient, event-driven monitoring.

## Key Features
* **Real-Time Monitoring:** Uses the `inotify` system calls to detect file system events instantly without CPU-intensive polling.
* **Process-Based Concurrency:** Implements a manager-worker architecture where the `fss_manager` spawns lightweight worker processes (using `fork` and `exec`) to handle heavy I/O operations.
* **Robust Signal Handling:** Custom handlers for `SIGCHLD` to manage worker process lifecycles and prevent zombie processes.

## Technical Architecture
* **fss_manager:** The daemon process that maintains a memory store of monitored paths. It multiplexes I/O between the `inotify` file descriptor and signal events using `poll()`.
* **Worker Processes:** Transient processes spawned to execute specific synchronization tasks (Copy, Update, Delete) securely using low-level I/O (`open`, `read`, `write`, `unlink`).

## Build & Usage
### Dependencies
* GCC Compiler
* Linux Environment (required for `inotify` and `<sys/stat.h>`)

### Compiling

```
make
```

### Running the System

**Start the Manager:**
```bash
./fss_manager -l manager.log -c config.txt -n 5
```
* `-l`: Path to log file (required).
* `-c`: Path to a configuration file. (with the form `source target` per line - e.g dir1 dir2)
* `-n`: Optional maximum number of concurrent worker processes (default: 5).

**Stopping the Manager:**
Send SIGINT (Ctrl+C) or SIGTERM to gracefully shutdown the manager. It will wait for all active workers to finish and process remaining queued tasks before exiting.

Tested on Ubuntu 22.04