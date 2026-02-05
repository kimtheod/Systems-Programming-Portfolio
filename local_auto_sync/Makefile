# compile with gcc
CC=gcc

# Compiler options:
CFLAGS = -g

# Linker options:
LDFLAGS += 

all: worker fss_manager

worker: worker.o
	$(CC) $(CFLAGS) worker.o $(LDFLAGS) -o worker

fss_manager: fss_manager.o time_functions.o jobs_queue.o list.o sync_info_mem_store.o pipe_manager.o
	$(CC) $(CFLAGS) fss_manager.o time_functions.o jobs_queue.o list.o sync_info_mem_store.o pipe_manager.o $(LDFLAGS) -o fss_manager

clean:
	rm -f fss_manager fss_manager.o time_functions.o jobs_queue.o list.o sync_info_mem_store.o pipe_manager.o
	rm -f worker worker.o
