#include <iostream>
#include <stdio.h>
#include <fstream>
#include <string>
#include <sstream>
#include <unordered_map>
#include <unistd.h>
#include <vector>
#include <sys/wait.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <netdb.h>
#include <unistd.h>
#include <stdlib.h>
#include <ctype.h>
#include <signal.h>
#include "../include/types.hpp"
#include "../include/utilities.hpp"
#include <queue>
#include <string.h>
#include <arpa/inet.h>
#include <fcntl.h>

using namespace std;

#define perm 0644

typedef struct job_pool {
	job_struct* jobs;       //maybe use a vector
	int start;
	int end;
	int count;
    int size;
} job_pool_struct;

pthread_mutex_t mtx;
pthread_cond_t cond_nonempty;
pthread_cond_t cond_nonfull;
job_pool_struct pool;

pthread_mutex_t mtx_deque;

pthread_mutex_t mtx_console;

pthread_mutex_t mtx_shut;

int manager_log_fd;

int console_sock, new_sock;

bool shut = false;

deque<config_entries_struct> config_entries_queue;



void initialize(job_pool_struct *pool, int bufferSize) {
	pool->start = 0;
	pool->end = -1;
	pool->count = 0;
    pool->jobs = new job_struct[bufferSize];    //maybe use a vector to avoid new
    pool->size = bufferSize;
}

void place(job_pool_struct *pool, job_struct job) {   //add a job to the pool
	pthread_mutex_lock(&mtx);
	while (pool->count >= pool->size) {
        pthread_mutex_lock(&mtx_shut);
        bool tmp_shut = shut;
        pthread_mutex_unlock(&mtx_shut);
		pthread_cond_wait(&cond_nonfull, &mtx);
        pthread_mutex_lock(&mtx_shut);
        tmp_shut = shut;
        pthread_mutex_unlock(&mtx_shut);
        if (tmp_shut == true) {  //if shut is true, we exit the loop
            pthread_mutex_unlock(&mtx);
            return;  //no more jobs to place
        }
	}
	pool->end = (pool->end + 1) % pool->size;
	pool->jobs[pool->end] = job;
	pool->count++;
    pthread_cond_signal(&cond_nonempty);
	pthread_mutex_unlock(&mtx);
}

int obtain(job_pool_struct *pool, job_struct *job) { //get a job from the pool into the *job variable
	pthread_mutex_lock(&mtx);
	while (pool->count <= 0) {  //empty pool
        pthread_mutex_lock(&mtx_shut);
        bool tmp_shut = shut;
        pthread_mutex_unlock(&mtx_shut);
		pthread_cond_wait(&cond_nonempty, &mtx);    //wait for the producer to put a job (check if the producer has more jobs to produce)
        pthread_mutex_lock(&mtx_shut);
        tmp_shut = shut;
        pthread_mutex_unlock(&mtx_shut);
        if (tmp_shut == true) {  //if shut is true, we exit the loop
            pthread_mutex_unlock(&mtx);
            return 0;  //no more jobs to obtain
        }
        pthread_mutex_unlock(&mtx_shut);
	}
	*job = pool->jobs[pool->start]; //get the job from the pool
	pool->start = (pool->start + 1) % pool->size;
	pool->count--;
    pthread_cond_signal(&cond_nonfull);
	pthread_mutex_unlock(&mtx);
	return 1;
}

void * producer(void *argp) {    //if there are jobs it puts them in the pool in order to get them fullfiled 
	
    while (true) {   
        pthread_mutex_lock(&mtx_shut);
        bool tmp_shut = shut;
        pthread_mutex_unlock(&mtx_shut);    

        if (tmp_shut == true) {
            break;
        }
        if(config_entries_queue.empty()) {
            continue;
        }
        //get an item from the config_queue
        config_entries_struct config_entry;
        pthread_mutex_lock(&mtx_deque);
        config_entry = config_entries_queue.front();
        config_entries_queue.pop_front();
        pthread_mutex_unlock(&mtx_deque);
        //connect to source_host:source_port
        int sock;
        if ((sock = socket(AF_INET, SOCK_STREAM, 0)) < 0) {
            perror("socket creation");
            exit(1);
        }
        struct sockaddr_in server;
        server.sin_family = AF_INET;
        server.sin_port = htons(config_entry.source_port);  //in which port i will connect
        if (inet_pton(AF_INET, config_entry.source_host.c_str(), &server.sin_addr) < 0) {     //the ip that we want to connect converterd to binary
            perror("inet_pton");
            exit(1);
        }
        if (connect(sock, (struct sockaddr*)&server, sizeof(server)) < 0) {
            perror("connect");
        }
        //send LIST"
        char msg[256];
        snprintf(msg, sizeof(msg),"LIST %s\n", config_entry.source_dir.c_str());
        int bytes_sent = write_all(sock, msg, strlen(msg));  //write the msg to the socket
        if (bytes_sent == -1) {
            perror("write LIST");
            exit(1);
        }
        //receiving the response for the LIST command
        string files_list;
        while (true) {
            char buffer[256];
            memset(buffer, 0, sizeof(buffer)); //clear the buffer
            int bytes_read = read(sock, buffer, sizeof(buffer)-1);
            if (bytes_read == -1) {
                perror("read files list");
                exit(1);
            }
            buffer[bytes_read] = '\0'; //null terminate the string
            files_list += buffer;
            if (files_list.find(".\n") != string::npos) { //if we found .\n we stop reading
                break;
            }
        }
        vector<string> files;
        istringstream iss(files_list);
        string file;
        while (getline(iss, file)) {
            files.push_back(file);
        }
        for (int i = 0; i < files.size(); i++) {
            //make a job
            job_struct job;
            job.source_host = config_entry.source_host;
            job.source_port = config_entry.source_port;
            job.source_dir = config_entry.source_dir;

            job.target_host = config_entry.target_host;
            job.target_port = config_entry.target_port;
            job.target_dir = config_entry.target_dir;
            job.filename = files[i];

            job.from_console = config_entry.from_console; 

            //place the job in the pool if the pool is not full else wait on condition variable
            place(&pool, job); //put jobs in the pool
            //write to manager logfile
            if (job.filename == "." ) {
                //send end to terminate 
                if (job.from_console == true) {
                    char end_msg[] = "END\n";
                    int bytes_written = write_all(new_sock, end_msg, strlen(end_msg));
                    if (bytes_written == -1) {
                        perror("write console log");
                        exit(1);
                    }
                }
                continue; 
            }
            char log_message[1024];
            snprintf(log_message, sizeof(log_message), "[%s] Added file: %s/%s@%s:%d -> %s/%s@%s:%d\n", get_current_time(), job.source_dir.c_str(), job.filename.c_str(), job.source_host.c_str(), job.source_port, job.target_dir.c_str(), job.filename.c_str(), job.target_host.c_str(), job.target_port);
            if (shut == false)
                cout << log_message; //print to console
            if (write(manager_log_fd, log_message, strlen(log_message)) == -1) {
                perror("write manager log");
                exit(1);
            }
            //send message to the console if it was from a console add command
            if (job.from_console == true) {
                pthread_mutex_lock(&mtx_console);
                int bytes_written = write_all(new_sock, log_message, strlen(log_message));
                if (bytes_written == -1) {
                    perror("write console log");
                    exit(1);
                }
                pthread_mutex_unlock(&mtx_console);
            }
        }
        close(sock);
	}
    //signal no more jobs 
    pthread_mutex_lock(&mtx);
    pthread_cond_broadcast(&cond_nonempty);
    pthread_mutex_unlock(&mtx);
	pthread_exit(NULL);
}

void * worker(void *argp) {   //get jobs from the pool and fullfil them 
    while (true) {
        pthread_mutex_lock(&mtx_shut);
        bool tmp_shut = shut;
        pthread_mutex_unlock(&mtx_shut);

        if (tmp_shut == true) {
            break;
        }
        //grab a job from the pool
        job_struct job;
        obtain(&pool, &job); //get a job from the pool. if there are none it blocks and waits for a job to be added

        pthread_mutex_lock(&mtx_shut);
        bool tmp_shut3 = shut;
        pthread_mutex_unlock(&mtx_shut);
        if (tmp_shut3 == true) {
            break;  //if shut is true, we exit the loop
        }
        sleep(15); 
        //if the job is "." skip 
        if (job.filename == ".") {
            continue;
        }
        pthread_mutex_lock(&mtx_shut);
        bool tmp_shut2 = shut;
        pthread_mutex_unlock(&mtx_shut);
        if (tmp_shut2 == true) {
            break;  //if shut is true, we exit the loop
        }

        int sock_source;
        if ((sock_source = socket(AF_INET, SOCK_STREAM, 0)) < 0) {
            strerror(errno);
            perror("socket creation");
            exit(1);
        }
        struct sockaddr_in server_source;
        server_source.sin_family = AF_INET;
        server_source.sin_port = htons(job.source_port);  //in which port i will connect
        if (inet_pton(AF_INET, job.source_host.c_str(), &server_source.sin_addr) < 0) {     //the ip that we want to connect converterd to binary
            perror("inet_pton");
            exit(1);
        }
        if (connect(sock_source, (struct sockaddr*)&server_source, sizeof(server_source)) < 0) {
            perror("worker connect");
        }

        //connect to target_host:target_port
        int sock_target;
        if ((sock_target = socket(AF_INET, SOCK_STREAM, 0)) < 0) {
            perror("socket creation");
            exit(1);
        }
        struct sockaddr_in server_target;
        server_target.sin_family = AF_INET;
        server_target.sin_port = htons(job.target_port);  //in which port i will connect
        if (inet_pton(AF_INET, job.target_host.c_str(), &server_target.sin_addr) < 0) {     //the ip that we want to connect converterd to binary
            perror("inet_pton");
            exit(1);
        }
        if (connect(sock_target, (struct sockaddr*)&server_target, sizeof(server_target)) < 0) {
            perror("connect");
        }
        //send pull to client t pull data from source 
        char msg[256];
        snprintf(msg, sizeof(msg),"PULL %s/%s\n", job.source_dir.c_str(), job.filename.c_str());
        
        int bytes_written = write_all(sock_source, msg, strlen(msg));  //write the msg to the socket
        if (bytes_written == -1) {
            perror("write PULL");
            exit(1);
        }

        //read the chunk the client sent
        string file_size_str;
        int bytes_read = 0;
        bytes_read = read_until_delim(sock_source, file_size_str, ' ');  //read until we find a space
        if (bytes_read == -1) {
            perror("read file size");
            exit(1);
        }
        int file_size = atoi(file_size_str.c_str());
        if (file_size == -1) { //mean there was an error
            //read the error message after the -1
            string error_buffer;
            int bytes_read = read_until_delim(sock_source, error_buffer, '\n');  //read until we find a newline
            char log_pull_message[1024];
            snprintf(log_pull_message, sizeof(log_pull_message), "[%s] [%s/%s@%s:%d] [%s/%s@%s:%d] [%lu] [PULL] [ERROR] [%d]\n", get_current_time(), job.source_dir.c_str(), job.filename.c_str(), job.source_host.c_str(), job.source_port, job.target_dir.c_str(), job.filename.c_str(), job.target_host.c_str(), job.target_port, pthread_self(), error_buffer.c_str());
            if (write(manager_log_fd, log_pull_message, strlen(log_pull_message)) == -1) {
                perror("write manager log pull");
                exit(1);
            }
            close(sock_source);
            close(sock_target);
            continue;
        }

        int total_bytes_pulled = 0;
        int total_bytes_pushed = 0;

        //send a PUSH to the target to create nd open the file
        string push_command = "PUSH " + job.target_dir + "/" + job.filename + " " + "-1 ";
        int bytes_written_push = write_all(sock_target, push_command.c_str(), push_command.length());
        if (bytes_written_push == -1) {
            perror("write PUSH");
            exit(1);
        }

        int total_read = 0;
        while (total_read < file_size) {
            int tmp_bytes_read = 0;
            char tmp_file_content[1024];
            tmp_bytes_read = read(sock_source, tmp_file_content, 1024 -1);
            if (tmp_bytes_read == -1) {
                                
                exit(1);
            }
            total_bytes_pulled += tmp_bytes_read;
            total_read += tmp_bytes_read;
            tmp_file_content[tmp_bytes_read] = '\0';

            //send a PULL with what you read to the target
            string push_command = "PUSH " + job.target_dir + "/" + job.filename + " " + to_string(tmp_bytes_read) + " " + tmp_file_content;
            int bytes_written_push = write_all(sock_target, push_command.c_str(), push_command.length());
            if (bytes_written_push == -1) {
                perror("write PUSH");
                exit(1);
            }

            total_bytes_pushed += tmp_bytes_read;
        }

        //send a PUSH with 0 to the target to close the file
        string close_command = "PUSH " + job.target_dir + "/" + job.filename + " 0 ";
        int bytes_written_close = write_all(sock_target, close_command.c_str(), close_command.length());
        if (bytes_written_close == -1) {
            perror("write PUSH close");
            exit(1);
        }
        //LOG PULL and PUSH
        char log_pull_message[1024];
        snprintf(log_pull_message, sizeof(log_pull_message), "[%s] [%s/%s@%s:%d] [%s/%s@%s:%d] [%lu] [PULL] [SUCCESS] [%d bytes pulled]\n", get_current_time(), job.source_dir.c_str(), job.filename.c_str(), job.source_host.c_str(), job.source_port, job.target_dir.c_str(), job.filename.c_str(), job.target_host.c_str(), job.target_port, pthread_self(), total_bytes_pulled);

        if (write(manager_log_fd, log_pull_message, strlen(log_pull_message)) == -1) {
            perror("write manager log pull");
            exit(1);
        }
        char log_push_message[1024];
        snprintf(log_push_message, sizeof(log_push_message), "[%s] [%s/%s@%s:%d] [%s/%s@%s:%d] [%lu] [PUSH] [SUCCESS] [%d bytes pushed]\n", get_current_time(), job.source_dir.c_str(), job.filename.c_str(), job.source_host.c_str(), job.source_port, job.target_dir.c_str(), job.filename.c_str(), job.target_host.c_str(), job.target_port, pthread_self(), total_bytes_pushed);
        if (write(manager_log_fd, log_push_message, strlen(log_push_message)) == -1) {
            perror("write manager log push");
            exit(1);
        }
        //close the sockets
        close(sock_source);
        close(sock_target);
    }
    //signal no more jobs
    pthread_exit(NULL);
}

int main (int argc, char* argv[]) {
    //initialize mutexes
    pthread_mutex_init(&mtx_deque, 0);
    pthread_mutex_init(&mtx_console, 0);
    pthread_mutex_init(&mtx_shut, 0);

    //parse commandline args
    string manager_logfile, config_file;
    int worker_limit, port_number, bufferSize;
    int opt;
    while ((opt = getopt(argc, argv, "l:c:n:p:b:")) != -1) {
        switch (opt) {
            case 'l':
                manager_logfile = optarg;
                break;
            case 'c':
                config_file = optarg;
                break;
            case 'n':
                worker_limit = atoi(optarg);
                break;
            case 'p':
                port_number = atoi(optarg);
                break;
            case 'b':
                bufferSize = atoi(optarg);  //number of slots
                break;
            default:
                cout << "Wrong Call " << endl;
                exit(1);
        }
    }

    //read config file 
    unordered_map<string, sync_info_struct> sync_info_mem_store;

    cleanup(manager_logfile);
    ifstream configFile(config_file);
    if (!configFile) {
        perror("Failed to open config.txt");
        exit(1);
    }
    string line, source, destination;
    while (getline(configFile, line)) {
        istringstream iss(line);
        iss >> source >> destination;

        //get the source_dir
        vector<string> parts = split(source, '@');
        string source_dir = parts[0];
        //get source_host and source_port
        vector<string> parts1 = split(parts[1], ':');
        string source_host = parts1[0];
        string source_port = parts1[1];

        //get the target_dir
        parts = split(destination, '@');
        string target_dir = parts[0];
        //get source_host and source_port
        parts1 = split(parts[1], ':');
        string target_host = parts1[0];
        string target_port = parts1[1];

        sync_info_struct info;
        info.source_dir = source_dir;
        info.source_host = source_host;
        info.source_port = atoi(source_port.c_str());
        info.target_dir = target_dir;
        info.target_host = target_host;
        info.target_port = atoi(target_port.c_str());
        info.status = "Inactive";
        info.error_count = 0;
        info.active = false;
        //info.last_sync_time = NULL;
        sync_info_mem_store[source_dir] = info;

        //place all the config entries in a vector
        config_entries_struct config_entry;
        config_entry.source_dir = source_dir;
        config_entry.source_port = atoi(source_port.c_str());
        config_entry.source_host = source_host;

        config_entry.target_dir = target_dir;
        config_entry.target_port = atoi(target_port.c_str());
        config_entry.target_host = target_host;

        config_entry.from_console = false; 

        config_entries_queue.push_back(config_entry);
    }

    //open managerlogfile with O_APPEND because it is atomic 
    manager_log_fd = open(manager_logfile.c_str(), O_WRONLY | O_CREAT | O_APPEND, perm);

    //create socket for receiving messages from nfs_console. Its GLOBAL because producer needs to access it 
    if ((console_sock = socket(AF_INET, SOCK_STREAM, 0)) < 0) {
        perror("socket creation");
        exit(1);
    }
    struct sockaddr_in server;
    server.sin_family = AF_INET;
    server.sin_addr.s_addr = htonl(INADDR_ANY);
    server.sin_port = htons(port_number);
    
    bind(console_sock, (struct sockaddr *)&server, sizeof(server));
    //listen for connections 
    if (listen(console_sock, 5) < 0) {
        perror("listen");
        exit(1);
    }
    //init worker thread pool of worker_limit threads
    initialize(&pool, bufferSize);
    pthread_mutex_init(&mtx, 0);
	pthread_cond_init(&cond_nonempty, 0);
	pthread_cond_init(&cond_nonfull, 0);
    
    //start worker threads  tids = malloc ( n * sizeof ( pthread_t ) ) ) maybe use a vector
    vector<pthread_t> workers(worker_limit);
    for (int i=0 ; i<worker_limit ; i++) {
        pthread_create(&workers[i], NULL, worker, NULL);
    }
    //start producer thread
    pthread_t prodcuer_thread;
    pthread_create(&prodcuer_thread, NULL, producer, &config_entries_queue);

    //accept a connection
    struct sockaddr_in client;
    socklen_t client_len = sizeof(client);
    new_sock = accept(console_sock, (struct sockaddr *)&client, &client_len);
        if (new_sock < 0) {
        perror("accept");
        exit(1);
    }

    //main server loop for receiving commands
    while(true){
        //read commnd from socket
        string command;
        read_until_delim(new_sock, command, '\n');  //blocks until a command is received
        vector<string> command_parts = split(command, ' ');

        if (command_parts[0] == "add") {
            //command format: add source_dir@source_host:source_port target_dir@target_host:target_port
            //get the source_dir
            vector<string> parts = split(command_parts[1], '@');
            string source_dir = parts[0];
            //get source_host and source_port
            vector<string> parts1 = split(parts[1], ':');
            string source_host = parts1[0];
            string source_port = parts1[1];

            //get the target_dir
            parts = split(command_parts[2], '@');
            string target_dir = parts[0];
            //get target_host and target_port
            parts1 = split(parts[1], ':');
            string target_host = parts1[0];
            string target_port = parts1[1];

            config_entries_struct config_entry;
            config_entry.source_dir = source_dir;
            config_entry.source_port = atoi(source_port.c_str());
            config_entry.source_host = source_host;

            config_entry.target_dir = target_dir;
            config_entry.target_port = atoi(target_port.c_str());
            config_entry.target_host = target_host;

            //check if there is in the queue
            pthread_mutex_lock(&mtx);
            int pos = pool.start;
            bool found = false;
            for (int i=0 ; i<pool.count ; i++) {
                job_struct job = pool.jobs[pos];
                if ((job.source_dir == source_dir && job.target_dir == target_dir) && (job.source_host == source_host && job.target_host == target_host) && (job.source_port == atoi(source_port.c_str()) && job.target_port == atoi(target_port.c_str())) && (job.filename != ".")) {
                    found = true;
                    char msg[256];
                    
                    snprintf(msg, sizeof(msg), "[%s] Already in queue: %s/%s@%s:%d\n", get_current_time(), job.source_dir.c_str(), job.filename.c_str(), job.source_host.c_str(), job.source_port);
                    if(shut == false)
                        cout << msg;

                    
                    //send to console 
                    pthread_mutex_lock(&mtx_console);
                    int bytes_written = write_all(new_sock, msg, strlen(msg));
                    if (bytes_written == -1) {
                        perror("write console log");
                        exit(1);
                    }
                    pthread_mutex_unlock(&mtx_console);
                }
                pos = (pos + 1) % pool.size; // wrap around
            }
            pthread_mutex_unlock(&mtx);
            char end_msg[] = "END\n";
            if (found == true) {
                int bytes_written = write_all(new_sock, end_msg, strlen(end_msg));
                if (bytes_written == -1) {
                    perror("write console log");
                    exit(1);
                }
                continue; 
            }

            config_entry.from_console = true; 

            //add to queue for the producer thread to take
            pthread_mutex_lock(&mtx_deque);
            config_entries_queue.push_front(config_entry);
            pthread_mutex_unlock(&mtx_deque);

        } else if (command_parts[0] == "cancel") {

            //command format: cancel source_dir@source_host:source_port
            //get the source_dir
            vector<string> parts = split(command_parts[1], '@');
            string source_dir = parts[0];
            //get source_host and source_port
            vector<string> parts1 = split(parts[1], ':');
            string source_host = parts1[0];
            string source_port = parts1[1];

            //search through the pool
            //if you find a job with the same sourde dir, remove it
            //log 
            pthread_mutex_lock(&mtx);
            int pos = pool.start;
            bool found = false;
            for (int i=0 ; i<pool.count ; i++) {
                if ( (pool.jobs[pos].source_dir == source_dir) && (pool.jobs[pos].source_host == source_host) && (pool.jobs[pos].source_port == atoi(source_port.c_str())) ) {
                    found = true;
                    //remove the job
                    job_struct job = pool.jobs[pos];
                    pool.count--;
                    //shift the remaining jobs  one place behind 
                    for (int j=i ; j<pool.count ; j++) { //for every job after the one we want to remove 
                        pool.jobs[(pool.start + j) % pool.size] = pool.jobs[(pool.start + j + 1) % pool.size]; //shift the job one place behind
                    }
                    //move the end index one place behind
                    pool.end = (pool.end -1 + pool.size) % pool.size; //+ pool size because of negative mod
                }
            }
            pthread_mutex_unlock(&mtx);

            if (found == false) {
                //log cout + send to console
                char log_message[256];
                snprintf(log_message, sizeof(log_message), "[%s] Directory not being synchronized: %s@%s:%d\n", get_current_time(), source_dir.c_str(), source_host.c_str(), atoi(source_port.c_str()));
                cout << log_message;
                //send to console
                pthread_mutex_lock(&mtx_console);
                int bytes_written = write_all(new_sock, log_message, strlen(log_message));
                if (bytes_written == -1) {
                    perror("write console log");
                    exit(1);
                }

                bytes_written = write_all(new_sock, "END\n", 4);
                if (bytes_written == -1) {
                    perror("write console log");
                    exit(1);
                }
                pthread_mutex_unlock(&mtx_console);
            } else {
                //cout + write managerlogfile + send nfs_console
                char log_message[1024];
                snprintf(log_message, sizeof(log_message), "[%s] Synchronization stopped for %s@%s:%d\n", get_current_time(), source_dir.c_str(), source_host.c_str(), atoi(source_port.c_str()));
                cout << log_message;
                if (write(manager_log_fd, log_message, strlen(log_message)) == -1) {
                    perror("write manager log");
                    exit(1);
                }
                //send to cosnole
                pthread_mutex_lock(&mtx_console);
                int bytes_written = write_all(new_sock, log_message, strlen(log_message));
                if (bytes_written == -1) {
                    perror("write console log");
                    exit(1);
                }

                bytes_written = write_all(new_sock, "END\n", 4);
                if (bytes_written == -1) {
                    perror("write console log");
                    exit(1);
                }
                pthread_mutex_unlock(&mtx_console);
            }
        } else if (command_parts[0] == "shutdown") {
            pthread_mutex_lock(&mtx_shut);
            shut = true;
            pthread_mutex_unlock(&mtx_shut);

            pthread_mutex_lock(&mtx);
            pthread_cond_broadcast(&cond_nonempty); //signal all worker threads to wake up and exit
            pthread_cond_broadcast(&cond_nonfull); //signal the producer thread to wake up and exit
            pthread_mutex_unlock(&mtx);

            cout << "[" << get_current_time() << "] Shutting down manager..." << endl;

            break;
        } else {
            cout << "Unknown command: " << command << endl;
            exit(1);
        }


    }

    //wait for producer and worker threads to finish
    cout << "[" << get_current_time() << "] Waiting for all actve workers to finish..." << endl;
    //cout << "Waiting for producer thread to finish..." << endl;
    pthread_join(prodcuer_thread, NULL);
    for (int i = 0; i < worker_limit; i++) {
        pthread_join(workers[i], NULL); 
    }
    cout << "[" << get_current_time() << "] Proccesing remaining qued tasks..." << endl;

    //close the sockets
    close(console_sock);
    close(new_sock);
    close(manager_log_fd);
    pthread_mutex_destroy(&mtx);
    pthread_mutex_destroy(&mtx_deque);
    pthread_mutex_destroy(&mtx_console);
    pthread_cond_destroy(&cond_nonempty);
    pthread_cond_destroy(&cond_nonfull);       


    cout << "[" << get_current_time() << "] Manager shutdown completed." << endl;
    return 0;
}