# hw2-sdi2100006
Name: Konstantinos Arastsiaris  
AM: 1115202100006 


## 1. General
Network File Sync System Implementation using server-client format

## 2. Files
- **nfs_manager.cpp**: Main Server logic - Workflow of the program 
- **nfs_client.cpp**: Program running on the host responsible for receiving commands and executing them.
- **nfs_console.cpp**: Console porgramm for the user to send commands
- **utilities.cpp**: General use functions
- **thread_pool.cpp**: Module for the thread pool logic

## 3. Program Workflow

### NFS_MANAGER
1. Parses config and put entries in a queue
2. Create socket for console communication
3. Initialize thread poo, mutexes and condition variables
4. Start the single producer thread and the multiple worker threads
5. Wait to accept connection from console
6. Main server loop - Read command from console 
7. Depending on command act accordinlgy and send back response
8. If command == shutdown - exit main loop, wait for threads to finish and terminate
### PRODUCER THREAD - If there are available jobs it places them in the threaad pool in order to get fulfilled
In a loop:
1. Pops an entry from the queue in order to place it in the thread pool.
2. Coonecs to the source_host source_port and sends the command LIST.
3. Waits to receive the response of a list of files that need syncing.
4. For every file it places it into the thread pool if there is available space else waits on a conditio variable.
5. If shutdown == true it exits the main loop, broadcasts to every worker thread that the thread pool is not empty to wake them up and exits.
### WORKER THREAD - Responsible for obtaining a job from the thread pool and handling the synncing of the job.
In a loop:
1. Obtains a job from the pool if its not empty. Else, waits on a condition varibale untill one job becomes available.
2. Connects with sockets to source_host source_port and target_host target_port.
3. Sends PULL command to client in order to receive the data of the file.
4. Reads the first chunk of the file that the client sent and extracts the file_size.
5. Sends PUSH command with chunk_size -1 to the client in order to signal to the client to create a new backup file.
6. Reads repeaedly from the socket the contents of the file until it readscfile_size bytes and for every chunk read it sends a PUSH command with the data read.
7. When file_size bytes are read it sends one last PUSH command with chun_size 0 to sgnal to the client that the sync finished for this file and i can close the file.
8. If shudown == true it exits
### NFS_CLIENT
1. Creates socket for manager communication and listens for connections
In a loop:
2. It accepts connecions from the manager
3. Reads the command:
If command == LIST:
4. Parses the directory and return a list of the files of that directory
If command == PULL:
5. It gets the file_size of the file and the data of the file and sends them to the manager.
If command == PUSH:
6. It opens the file and writes the contents received from the manager repeatedly until chunk_size 0 is received and the file is closed.
### THREAD_POOL
The logic of the code is from the course slides L13, page 65

## 2. Design Decisions
### NFS_MANAGER
- Used 2 threads. One producer thread resposnible for putting jobs in the pool and one worker thread resposnible for completing sync jobs.
- All the variables, file descriptors and data structs usedd by threads are global in order for esy access.
- Mutex mtx is responsible for locking and unlocking the pool in order for jobs to be added and removed. For that purpose i also use 2 condition variables. One for signaling that the pool in non-empty and one for signaling that the pool is non-full in order for the threads to wait.\
- Mutex deque is for avoiding race condition between the produce thread grabbng jobs from the deque and puting hem in the pool and the main thread that puts jobs in the deque when the add command is received.
- Mutex console is for avoiding race condition when the producer and the main thread are writing things to the console socket at the same time.
- I used a deque for all the directories that need syncing to be placed at first and then the producer thread grabs directories from there sends LIST receives files and puts the jobs in the pool. I used deque because if we receive an add command  th directory will get placed at the front of the deque ensuring that this directory gets synced first.
- Helper functin write_all responsible for ensuring that all the bytes where written in the socket.
- Helper function read_intil_delim resposnible for reading from the socket byte by byte until a delimeter is received. Used for reading untill \n hat signlaled the end of the command.
- Helper function read_num_bytes responsible for reading constantly from a socket untll num bytes are received. 


