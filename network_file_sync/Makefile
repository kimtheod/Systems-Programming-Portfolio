# compile with gcc
CC=gcc

# Compiler options:
CFLAGS = -g

# Linker options:
LDFLAGS += -lpthread

all: networksync_client networksync_manager networksync_console

networksync_client: networksync_client.o
	$(CC) $(CFLAGS) networksync_client.o $(LDFLAGS) -o networksync_client

networksync_manager: networksync_manager.o time_functions.o buffer_struct.o list.o sync_info_mem_store.o
	$(CC) $(CFLAGS) networksync_manager.o time_functions.o buffer_struct.o list.o sync_info_mem_store.o $(LDFLAGS) -o networksync_manager

networksync_console: networksync_console.o time_functions.o
	$(CC) $(CFLAGS) networksync_console.o time_functions.o $(LDFLAGS) -o networksync_console

clean:
	rm -f networksync_manager networksync_manager.o time_functions.o buffer_struct.o list.o sync_info_mem_store.o
	rm -f networksync_console networksync_console.o
	rm -f networksync_client networksync_client.o
