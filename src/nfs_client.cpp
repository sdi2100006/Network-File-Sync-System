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
        char command[1024];
        memset(command, 0, sizeof(command)); //clear the buffer

        int bytes_received = read(new_sock, command, sizeof(command)-1);
        if (bytes_received < 0) {
            perror("read");
            close(new_sock);
            exit(1);
        }
        cout << "catch: " << command << endl;
        cout << "bytes received: " << bytes_received << endl;
        command[bytes_received] = '\0';
        vector<string> parts;
        parts = split(command, ' ');
        cout << "Received: " << command << endl;
        cout << "Parts size: " << parts.size() << endl;
        //print the parts
        for (int i = 0; i < parts.size(); i++) {
            cout << "Part " << i << ": " << parts[i] << endl;
        }
        if (parts[0] == "LIST") {  //the source directory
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

        } else if (parts[0] == "PULL") {  //the source directory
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
                    file_content = to_string(file_size) + " " + file_data;
                }
                cout << "CLIENT ABOUT TO SEND FILE CONTENT: " << file_content << endl;
                //send back to the manager
                if (write(new_sock, file_content.c_str(), file_content.length()) == -1) {
                    perror("write PULL");
                    close(new_sock);
                    exit(1);
                }
            }

        } else if(parts[0] == "PUSH") {  //to the target directory
            cout << "Received FROM TJE MANAGER: " << command << endl;

            string file_path = parts[1];
            int chunk_size = atoi(parts[2].c_str());
            string data = parts[3];

            int fd;

            if (chunk_size == -1) {
                //open the file for writing and truncate
                cout << "Opening file for writing and truncating: " << file_path << endl;
                fd = open(file_path.c_str(), O_WRONLY | O_TRUNC, perm);
                if (fd == -1) {
                    perror("open file");
                    exit(1);
                }
                //write the first chunk
                if (write(fd, data.c_str(), data.length()) == -1) {
                    perror("write file");
                    exit(1);
                }
                cout << "First chunk written to file: " << file_path << endl;
                close(fd);
            } else if (chunk_size > 0) {
                //open the file for writing and append
                fd = open(file_path.c_str(), O_WRONLY | O_APPEND, perm);
                if (fd == -1) {
                    perror("open file");
                    exit(1);
                }
                //write the chunk
                if (write(fd, data.c_str(), data.length()) == -1) {
                    perror("write file");
                    exit(1);
                }
                close(fd);
            } else if (chunk_size == 0) {
                //close the file
                //close(fd);
                cout << "File transfer complete" << endl;
            }
            
        } else {
            cout << "Unknown command: " << command << endl;
        }

        //close the connection
        close(new_sock);
    }
    close(sock);
    return 0;

}