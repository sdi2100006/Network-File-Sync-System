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
#include <dirent.h>
#include <fcntl.h>

using namespace std;
#define perm 0644

int main(int argc, char *argv[]) {
    //parse commandline args
    string console_logfile, host_ip;
    int host_port, opt;
    while ((opt = getopt(argc, argv, "l:h:p:")) != -1) {
        switch (opt) {
            case 'l':
                console_logfile = optarg;
                break;
            case 'h':
                host_ip = optarg;
                break;
            case 'p':
                host_port = atoi(optarg); 
                break;
            default:
                cout << "Wrong Call " << endl;
                exit(1);
        }
    }

    //open console logfile
    ofstream logfile(console_logfile);

    //create soccket for manager communication
    int sock;
    sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0) {
        perror("socket creation");
        exit(1);
    }
    struct sockaddr_in server;
    server.sin_family = AF_INET;
    server.sin_addr.s_addr = inet_addr(host_ip.c_str());
    server.sin_port = htons(host_port);
    
    if (connect(sock, (struct sockaddr*)&server, sizeof(server)) < 0) {
        perror("connect");
        exit(1);
    }

    while (true) {

        cout << "> ";
        string user_input;
        getline(cin, user_input);

        istringstream iss(user_input);
        vector<string> command;
        string command_part;
        while (iss >> command_part) {
            command.push_back(command_part);
        }

        bool command_error = false;

        if (command[0] == "add") {
            if (command.size() != 3) {
                command_error = true;
            } else {
                logfile << "[" << get_current_time() << "]" << " Command " << command[0] << " " << command[1] << " -> " << command[2] << endl; 
            }
  
        } else if (command[0] == "cancel") {
            if (command.size() != 2) {
                command_error = true;
            } else {
                logfile << "[" << get_current_time() << "]" << " Command " << command[0] << " " << command[1] << endl; 
            }

        } else if (command[0] == "shutdown") {
            if (command.size() != 1) {
                command_error = true;
            } else {
                logfile << "[" << get_current_time() << "]" << " Command " << command[0] << endl;
            }
        } else {
            command_error = true;
        }
        
        if (command_error == true) {
            cout << "command error try again" << endl;
            continue;
        }

        //send command to manager
        user_input += "\n";  //for manager to know when the command ends
        int bytes_written = write_all(sock, user_input.c_str(), user_input.size());
        if (bytes_written < 0) {
            cout << "Error writing command to manager" << endl;
            close(sock);
            exit(1);
        } else {
           // cout << "Command sent to manager" << endl;
        }

        //read responses from manager
        while (true) {
            string response;
            int bytes_read = read_until_delim(sock, response, '\n');  //read until we find a newline
            if (bytes_read < 0) {
                cout << "Error reading response from manager" << endl;
                close(sock);
                exit(1);
            }

            if (response == "END") {
                //cout << "No more files to process in this directory." << endl;
                break;  //end of response
            }
            cout << response << endl;
            logfile << response << endl; 
            //write response to console logfile
            //[2025-02-10 10:00:01] Added file: /dir1/file1@1.2.3.4:8080(4) -> /dir2/file1@4.5.6.7:8090

            vector<string> response_parts = split(response, ' ');
            string path;
            vector<string> path_parts;
            string source_dir;
            vector<string> source_parts;
            string file;

            if (response_parts.size() > 6) {
                path = response_parts[4];  
                //cout << "Path: " << path << endl;
                //dir1/file1 (0) @1.2.3.4:8080
                path_parts = split(path, '@');
                source_dir = path_parts[0];
                //cout << "Source Directory: " << source_dir << endl;
                source_parts = split(path_parts[0], '/');
                string file = source_parts[source_parts.size() - 1]; 
                //cout << "File: " << file << endl;

            } else {
                path = response_parts[5];
                //cout << "Path: " << path << endl;
                //dir1/file1 (0) @1.2.3.4:8080
                path_parts = split(path, '@');
                source_dir = path_parts[0];
                //cout << "Source Directory: " << source_dir << endl;
                source_parts = split(path_parts[0], '/');
                string file = source_parts[source_parts.size() - 1]; 
                //cout << "File: " << file << endl;
            }
        }
    }


}