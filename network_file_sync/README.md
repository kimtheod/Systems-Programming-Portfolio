# Networked File Synchronization System (NFS)

## Overview
A multi-threaded, distributed file synchronization system capable of mirroring directories across remote machines over TCP/IP. The system implements a custom application-layer protocol to discover, pull, and push files between an orchestration manager and remote client nodes.

## Key Features
* **Multi-Threaded Architecture:** Utilizes a Thread Pool (pthreads) to handle multiple file transfers concurrently, optimizing network throughput.
* **Custom Network Protocol:** Implements a text-based protocol (commands: `LIST`, `PULL`, `PUSH`) over TCP sockets to manage file metadata and data chunks.
* **Concurrency Control:** Protects shared memory structures using Mutexes and orchestrates worker threads using Condition Variables to prevent race conditions.
* **Fault Tolerance:** Handles network interruptions and file permission errors gracefully, logging specific failure modes to a structured log file.

## Technical Architecture
* **networksync_manager:** The central server. It parses a configuration file of remote directory pairs, connects to remote clients, and distributes file transfer tasks to the thread pool.
* **networksync_client:** A lightweight listener running on remote machines. It binds to a specific port and responds to file requests (sending file data in chunks or accepting data streams).
* **networksync_console:** A console application that allows to submit, cancel jobs or shutdown networksync_manager.
* **Synchronization:** * **Producers:** The main thread discovers files via the `LIST` command and pushes tasks to a shared queue.
    * **Consumers:** Worker threads pop tasks and execute the `PULL`/`PUSH` sequence to transfer data between remote nodes.

## Build & Usage
### Dependencies
* GCC with `pthread` support

### Compilation
```bash
make
```

### Deployment

#### Start Clients on remote machines (or localhost ports):

```bash
./networksync_client -p 8080
./networksync_client -p 8090
```
#### Start the Manager:

```Bash
./networksync_manager -l system.log -c network_config.txt -n 10 -p 5000 -b 10
```
(Where network_config.txt defines pairs like /dir1@127.0.0.1:8080 /dir2@127.0.0.1:8090, -p the port networksync_console will communicate at)

#### Start the Console:

```Bash
./networksync_console -l console.log -h 127.0.0.1 -p 5000
```

Supported commands:
- add \<source dir\> \<target dir\> (e.g. add /dir1@127.0.0.1:8080 /dir2@127.0.0.1:8090): synces the specified folder
- cancel \<source dir\> (e.g. cancel /dir1@127.0.0.1:8080): cancels any pending jobs regarding the specific directory
- shutdown: shutdowns networksync_manager