OBJS = nfs_manager.o utilities.o nfs_console.o nfs_client.o thread_pool.o
SRCS = src/nfs_manager.cpp src/nfs_client.cpp src/utilities.cpp src/nfs_console.cpp src/thread_pool.cpp
CC = g++
FLAGS = -pthread -g -c 
OUT_MANAGER = nfs_manager
OUT_CLIENT = nfs_client
OUT_CONSOLE = nfs_console

all: $(OUT_MANAGER) $(OUT_CLIENT) $(OUT_CONSOLE)

$(OUT_MANAGER): nfs_manager.o utilities.o thread_pool.o
	$(CC) -pthread -g nfs_manager.o utilities.o thread_pool.o -o $(OUT_MANAGER)

$(OUT_CLIENT): nfs_client.o utilities.o 
	$(CC) -pthread -g nfs_client.o utilities.o -o $(OUT_CLIENT)

$(OUT_CONSOLE): nfs_console.o utilities.o
	$(CC) -pthread -g nfs_console.o utilities.o -o $(OUT_CONSOLE)

nfs_manager.o: src/nfs_manager.cpp
	$(CC) $(FLAGS) src/nfs_manager.cpp

nfs_client.o: src/nfs_client.cpp
	$(CC) $(FLAGS) src/nfs_client.cpp

utilities.o: src/utilities.cpp
	$(CC) $(FLAGS) src/utilities.cpp

nfs_console.o: src/nfs_console.cpp
	$(CC) $(FLAGS) src/nfs_console.cpp

thread_pool.o: src/thread_pool.cpp
	$(CC) $(FLAGS) src/thread_pool.cpp

# Clean up
clean:
	rm -f *.o $(OUT_MANAGER) $(OUT_CLIENT) $(OUT_CONSOLE)
	clear

