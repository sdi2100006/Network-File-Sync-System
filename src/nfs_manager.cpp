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

using namespace std;

typedef struct job_pool {
	job_struct* jobs;       //maybe use a vector
	int start;
	int end;
	int count;
    int size;
} job_pool_struct;

int num_of_items = 25;

pthread_mutex_t mtx;
pthread_cond_t cond_nonempty;
pthread_cond_t cond_nonfull;
job_pool_struct pool;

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
		//printf(">> Found Buffer Full \n");
        cout << "Found Buffer Full" << endl;
		pthread_cond_wait(&cond_nonfull, &mtx);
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
		//printf(">> Found Buffer Empty \n");
        cout << "Found Buffer Empty" << endl;
		pthread_cond_wait(&cond_nonempty, &mtx);    //wait for the producer to put a job (check if the producer has more jobs to produce)
	}
	*job = pool->jobs[pool->start]; //get the job from the pool
	pool->start = (pool->start + 1) % pool->size;
	pool->count--;
    pthread_cond_signal(&cond_nonfull);
	pthread_mutex_unlock(&mtx);
	return 1;
}

void * producer(void * ptr) {    //if there are jobs it puts them in the pool in order to get them fullfiled 
    queue<config_entries_struct> *config_queue = (queue<config_entries_struct>*) ptr;
	while (!config_queue->empty()) {    //while config queue is not empty 
        //get an item from the config_queue
        config_entries_struct config_entry;
        config_entry = config_queue->front();
        config_queue->pop();
        //connect to source_host:source_port
        int sock;
        if ((sock = socket(AF_INET, SOCK_STREAM, 0)) < 0) {
            perror("socket creation");
            exit(1);
        }
        struct sockaddr_in server;
        server.sin_family = AF_INET;
        server.sin_port = htons(config_entry.source_port);  //in which port i will connect
        if (inet_pton(AF_INET, config_entry.source_host.c_str(), &server.sin_addr) <= 0) {     //the ip that we want to connect converterd to binary
            perror("inet_pton");
            exit(1);
        }
        if (connect(sock, (struct sockaddr*)&server, sizeof(server)) < 0) {
            perror("connect");
        }
        //printf ( "Producer Connecting to %s port %d \n" , config_entry.source_host.c_str(), config_entry.source_port);
        cout << "Producer connecting to " << config_entry.source_host <<  " port " << config_entry.source_port << endl;

        //send LIST
        char msg[256];
        snprintf(msg, sizeof(msg),"LIST %s", config_entry.source_dir.c_str());
        cout << "SENDING: " << msg << endl;
        //printf("Sending: %s\n", msg);
        if (write(sock, msg, strlen(msg)) == -1) {  //write the msg to the socket 
            perror("write LIST");
            exit(1);
        }
        //wait to receive files
        cout << "Waiting for files list" << endl;
        char file_list[256];        
        memset(file_list, 0, sizeof(file_list)); //clear the buffer
        if (read(sock, file_list, sizeof(file_list)) == -1) {
            perror("read files list");
            exit(1);
        }
        cout << "Received: " << file_list << endl;
        //read the file_list in a vector MAKE IT A FUNCTION 
        vector<string> files;
        istringstream iss(file_list);
        string file;
        while (getline(iss, file)) {
            files.push_back(file);
        }
        for (int i = 0; i < files.size(); i++) {
            cout << "File: " << files[i] << endl;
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

            //place the job in the pool if the pool is not full else wait on condition variable
            //lock the mutex
            place(&pool, job); //put jobs in the pool
            //printf("Producer added a job\n");
            cout << "Producer added a job" << endl;
        }
	}
    //signal no more jobs 
    pthread_mutex_lock(&mtx);
    //num_of_items = 0;
    pthread_cond_broadcast(&cond_nonempty);
    pthread_mutex_unlock(&mtx);
	pthread_exit(0);
}

void * worker(void *argp) {   //get jobs from the pool and fullfil them 
    while (true) {
        //grab a job from the pool
        job_struct job;
        obtain(&pool, &job); //get a job from the pool. if there are none it blocks and waits for a job to be added
        cout << "worker got a job" << endl;
        //connect to source_host:source_port
        int sock_source;
        if ((sock_source = socket(AF_INET, SOCK_STREAM, 0)) < 0) {
            perror("socket creation");
            exit(1);
        }
        struct sockaddr_in server_source;
        server_source.sin_family = AF_INET;
        server_source.sin_port = htons(job.source_port);  //in which port i will connect
        if (inet_pton(AF_INET, job.source_host.c_str(), &server_source.sin_addr) <= 0) {     //the ip that we want to connect converterd to binary
            perror("inet_pton");
            exit(1);
        }
        if (connect(sock_source, (struct sockaddr*)&server_source, sizeof(server_source)) < 0) {
            perror("worker connect");
        }
        //printf ( "Worker Connecting to %s port %d \n" , job.source_host.c_str(), job.source_port);
        cout << "Worker connecting to " << job.source_host <<  " port " << job.source_port << endl;

        //connect to target_host:target_port
        int sock_target;
        if ((sock_target = socket(AF_INET, SOCK_STREAM, 0)) < 0) {
            perror("socket creation");
            exit(1);
        }
        struct sockaddr_in server_target;
        server_target.sin_family = AF_INET;
        server_target.sin_port = htons(job.target_port);  //in which port i will connect
        if (inet_pton(AF_INET, job.target_host.c_str(), &server_target.sin_addr) <= 0) {     //the ip that we want to connect converterd to binary
            perror("inet_pton");
            exit(1);
        }
        if (connect(sock_target, (struct sockaddr*)&server_target, sizeof(server_target)) < 0) {
            perror("connect");
        }
        printf ( "Worker Connecting to %s port %d \n" , job.target_host.c_str(), job.target_port);

        //if the job is "." we have finished with the directory 
        if (job.filename == ".") {
            cout << "Worker finished with directory" << endl;
            //log message 
            close(sock_source);
            close(sock_target);
            continue;
        }

        //send pull to client t pull data from source 
        cout << "MAnager sending PULL to client" << endl;
        char msg[256];
        snprintf(msg, sizeof(msg),"PULL %s/%s", job.source_dir.c_str(), job.filename.c_str());
        //printf("Sending: %s\n", msg);
        cout << "SENDING: " << msg << endl;
        if (write(sock_source, msg, strlen(msg)) == -1) {  //write the msg to the socket 
            perror("write LIST");
            exit(1);
        } 
        //read the chunk the client sent
        cout << "Waiting for response from the pull request" << endl;

        //read the filesize from the source socket 
        char file_size[1024];
        int total_bytes_read = 0;
        total_bytes_read = read(sock_source, file_size, sizeof(file_size));
        if (total_bytes_read == -1) {
            perror("read file size");
            exit(1);
        }
        file_size[total_bytes_read] = '\0'; //null termintae JUST TRYING 
        cout << "Received the first chunk of the file: " << file_size << endl;
        //get the file size and the content
        vector<string> parts;
        parts = split(file_size, ' ');
        //recombine the parts
        string file_data = parts[1];
        for (int i=2 ; i<parts.size() ; i++) {
            file_data += " " + parts[i];
        }
        int filesize = atoi(parts[0].c_str());  //how many bytes the file has
        total_bytes_read = file_data.size(); //how many bytes we have read from the file
        cout << "File size: " << filesize << endl;
        //check for error (-1)
        if (filesize == -1) {
            cout << "Error: " << file_data << endl;
            perror("Error in file size");
            exit(1);
        }
        //send the first part to the target socket
        string command;
        command = "PUSH " + job.target_dir + "/" + job.filename + " " + "-1" + " " + file_data;
        cout << "Sending PUSH COMMAND TO CLIENT: " << command << endl;
        if (write(sock_target, command.c_str(), command.size()) == -1) {  
            perror("write LIST");
            exit(1);
        }
        //read repeatedly until filesize bytes are read
        while (total_bytes_read < filesize) {
            char buffer[1024];
            int bytes_read = read(sock_source, buffer, sizeof(buffer));
            if (bytes_read == -1) {
                perror("read file content");
                exit(1);
            }
            buffer[bytes_read] = '\0'; //JUST TRYING

            string command;
            command = "PUSH " + job.target_dir + "/" + job.filename + " " + to_string(bytes_read) + " " + string(buffer, bytes_read);
            cout << "Sending PUSH COMMAND TO CLIENT: " << command << endl;
            if (write(sock_target, command.c_str(), command.size()) == -1) {  
                perror("write LIST");
                exit(1);
            }
            total_bytes_read += bytes_read;
            //cout << "\nReICEIVED FROM THE SOURCE CLIENT " << buffer << endl;
        }
        command = "PUSH " + job.target_dir + "/" + job.filename + " " + "0" + ".";
        /*char buffer[1024];
        int bytes_read; 
        int total_bytes_read = 0;
        int file_size = get_file_size(job.source_dir + "/" + job.filename);*/


    }
}


void printSyncInfoMemStore(unordered_map<string, sync_info_struct>& store) {
    cout << "in" << endl;
    for (auto& pair : store) {
        cout << "Key: " << pair.first << endl;
        cout << "Source Dir: " << pair.second.source_dir << endl;
        cout << "Source Host: " << pair.second.source_host << endl;
        cout << "Source Port: " << pair.second.source_port << endl;
        cout << "Target Dir: " << pair.second.target_dir << endl;
        cout << "Target Host: " << pair.second.target_host << endl;
        cout << "Target Port: " << pair.second.target_port << endl;
        cout << "Status: " << pair.second.status << endl;
        cout << "Error Count: " << pair.second.error_count << endl;
        cout << "-----------------------------" << endl;
    }
}

int main (int argc, char* argv[]) {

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
    vector<config_entries_struct> config_entries;
    queue<config_entries_struct> config_entries_queue;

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

        config_entries.push_back(config_entry);
        config_entries_queue.push(config_entry);
    }
    for (const auto& pair : config_entries) {
        std::cout << "SOURCE: " << pair.source_dir << "@" << pair.source_host << ":" << pair.source_port << "\n";
        std::cout << "TARGET: " << pair.target_dir << "@" << pair.target_host << ":" << pair.target_port << "\n";
    }

    //create socket for receiving messages from nfs_console
    int sock;
    if ((sock = socket(AF_INET, SOCK_STREAM, 0)) < 0) {
        perror("socket creation");
        exit(1);
    }
    struct sockaddr_in server;
    server.sin_family = AF_INET;
    server.sin_addr.s_addr = htonl(INADDR_ANY);
    server.sin_port = htons(port_number);
    //bind
    bind(sock, (struct sockaddr *)&server, sizeof(server));

    //have to listen for inbound connections now 

    //init worker thread pool of worker_limit threads
    initialize(&pool, bufferSize);
    pthread_mutex_init(&mtx, 0);
	pthread_cond_init(&cond_nonempty, 0);
	pthread_cond_init(&cond_nonfull, 0);
    
    //start worker threads  tids = malloc ( n * sizeof ( pthread_t ) ) ) maybe use a vector
    vector<pthread_t> workers(worker_limit);
    for (int i=0 ; i<worker_limit ; i++) {
        pthread_create(&workers[i], NULL, worker, NULL);
        
        //printf("Worker thread %d created\n", i);
        cout << "Worker thread " << i << " created" << endl;
    }
    //start producer thread
    cout << "Starting producer thread" << endl;
    pthread_t prodcuer_thread;
    pthread_create(&prodcuer_thread, NULL, producer, &config_entries_queue);


    while (true) {

    }
    //printSyncInfoMemStore(sync_info_mem_store);

    //while(true) {}


    return 0;
}