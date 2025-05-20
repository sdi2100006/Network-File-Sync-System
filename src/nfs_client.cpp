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

using namespace std;

//parses the given directory and retruns a vector containing the file names
vector<char*> parse_directory(const char dirname[]) {
    DIR *dir_ptr;
    struct dirent *direntp;
    vector<char*> files;
    cout << "Parsing directory: " << dirname << endl;
    if( (dir_ptr = opendir(dirname) ) == NULL ) {
        perror("opendir");
    } else {
        while ( (direntp=readdir(dir_ptr)) != NULL ) {

            if ( strcmp(direntp->d_name, ".") == 0 || strcmp(direntp->d_name, "..") == 0 ) {   //skip curent and back direcotries
                continue;
            }

            char* file;

            files.push_back(strdup(direntp->d_name));   //insert a duplacate of d_name i need to free them after SOS!!!
        }
        closedir(dir_ptr);
    }
    return files;
}

int main(int argc, char *argv[]) {
    //parse commandline args
    int port_number;
    int opt;
    while ((opt = getopt(argc, argv, "p:")) != -1) {
        switch (opt) {
            case 'p':
                port_number = atoi(optarg);   //the port number where the client is listening for conections from the manager
                break;
            default:
                cout << "Wrong Call " << endl;
                exit(1);
        }
    }

    //create socket for receiving connections from nfs_manager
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
    if (bind(sock, (struct sockaddr *)&server, sizeof(server)) < 0) {
        perror("bind");
        exit(1);
    }
    //listen    
    if (listen(sock, 5) < 0) {
        perror("listen");
        exit(1);
    }
    cout << "Listening for connections on port " << port_number << endl;

    /*
    loop{
        accept 
        close
    }*/
    while (1) {
        struct sockaddr_in client;
        socklen_t client_len = sizeof(client);
        int new_sock = accept(sock, (struct sockaddr *)&client, &client_len);
        if (new_sock < 0) {
            perror("accept");
            exit(1);
        }
        cout << "Accepted connection from client" << endl;

        //receive data from the client
        char command[256];
        int bytes_received = read(new_sock, command, sizeof(command));
        if (bytes_received < 0) {
            perror("read");
            close(new_sock);
            continue;
        }
        command[bytes_received] = '\0';
        vector<string> parts;
        parts = split(command, ' ');

        if (strcmp(parts[0].c_str(), "LIST") == 0) {
            cout << "Received: " << command << endl;
            //get the files in the directory
            vector<char*> files = parse_directory(parts[1].c_str());
            for (int i = 0; i < files.size(); i++) {
                cout << files[i] << endl;
            }
            //put the files in a buffer response
            string response_list;
            for (int i=0 ; i<files.size() ; i++) {
                response_list +=files[i];
                response_list += '\n';
            }
            response_list += ".\n";
            cout << "Response: " << response_list << endl;
            //send response to manager
            if (write(new_sock, response_list.c_str(), response_list.length()) == -1) {
                perror("write LIST");
                close(new_sock);
                exit(1);
            }

        } else if(strcmp(parts[0].c_str(), "PULL") == 0) {  //the source directory
            cout << "Received: " << command << endl;
            //open the file
            string file_content;
            ifstream file(parts[1].c_str());
            if(!file) {
                file_content = "-1 File not found\n";
                cout << file_content << endl;
            } else {
                //get the file size
                int file_size = get_file_size(parts[1]);
                if (file_size == -1) {
                    perror("get_file_size");
                    exit(1);
                } else {
                    //get the file content in a string 
                    stringstream buffer;
                    buffer << file.rdbuf();
                    string file_data = buffer.str();
                    file_content = to_string(file_size) + " " + file_data + "\n";
                }
                cout << file_content << endl;
                //send back to the manager
                if (write(new_sock, file_content.c_str(), file_content.length()) == -1) {
                    perror("write PULL");
                    close(new_sock);
                    exit(1);
                }
            }



        } else if(strcmp(parts[0].c_str(), "PUSH") == 0) {  //to the target directory
            cout << "Received: " << command << endl;
            
        } else {
            cout << "Unknown command: " << command << endl;
        }

        //close the connection
        close(new_sock);
    }
    close(sock);
    return 0;

}