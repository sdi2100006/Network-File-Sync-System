# hw1-sdi2100006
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
- 

## 3. Assumptions
- **The users enters correct existing directories**: There is some error handling for wrong directories and commands given by the user but i dont check all cases.
- **Either use absolute or relative paths for the entirety of the program**: Because the directory path is used as the key to the unordered map. I used relative paths for testing so i hope that by making the buffer sizes bigger i accommodated for absolute paths.
- **Sync command SKIP message**: [2025-03-30 10:24:00] Sync already in progress /home/user/docs is gonna be printed if there is another worker for the same directory actively running at the exact same time the command was given. 
- **Before the program is terminated with shutdown all the congif file jobs will have finished**

## 4. How to run 
- Compile using **"Make"**
- Run like this **"./fss_manager -l <manager_logfile> -c <config_file> -n <worker_limit>"** and **"./fss_console -l <console-logfile>"**
