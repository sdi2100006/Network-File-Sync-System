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

using namespace std;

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

    printSyncInfoMemStore(sync_info_mem_store);


    return 0;
}