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
    int listening_sock;
    if ((listening_sock = socket(AF_INET, SOCK_STREAM, 0)) < 0) {
        perror("socket creation");
        exit(1);
    }
    struct sockaddr_in server;
    server.sin_family = AF_INET;
    server.sin_addr.s_addr = htonl(INADDR_ANY);
    server.sin_port = htons(port_number);
    //bind
    if (bind(listening_sock, (struct sockaddr *)&server, sizeof(server)) < 0) {
        perror("bind");
        exit(1);
    }
    //listen    
    if (listen(listening_sock, 5) < 0) {
        perror("listen");
        exit(1);
    }

    while (1) {
        struct sockaddr_in client;
        socklen_t client_len = sizeof(client);
        int new_sock = accept(listening_sock, (struct sockaddr *)&client, &client_len);

        if (new_sock < 0) {
            perror("accept");
            exit(1);
        }

        //read the command from the socket
        string command;
        command.clear();
        int bytes_read_command = 0;
        //read the command from the socket
        bytes_read_command = read_until_delim(new_sock, command, ' ');  //read until we find a space
        if (bytes_read_command < 4) {
            cout << "Error reading command from manager" << endl;
            close(new_sock);
            exit(1);
        }

        if (command == "LIST") {
            //read the path in a loop until we find a newline
            string path;
            int bytes_read_path = 0;
            bytes_read_path = read_until_delim(new_sock, path, '\n');  //read until we find a newline
            if (bytes_read_path < 0) {
                cout << "Error reading path from manager" << endl;
                close(new_sock);
                exit(1);
            }

            //parse the directory and return the file names
            vector<char*> files = parse_directory(path.c_str());
            //put the file names in a string
            string files_list;
            for (size_t i = 0; i < files.size(); i++) {
                files_list += string(files[i]) + "\n";  //add a newline after each file name
            }
            files_list += ".\n";  //add a .\n at the end to indicate the end of the list

            //send it back to the manager
            int bytes_written = write_all(new_sock, files_list.c_str(), files_list.size());
            if (bytes_written < 0) {
                cout << "Error writing files list to manager" << endl;
                close(new_sock);
                exit(1);
            }

        } else if (command == "PULL") {
            //read the path in a loop until we find a newline
            bool error = false;
            string path;
            int bytes_read_path = 0;
            char error_buffer[256];
            bytes_read_path = read_until_delim(new_sock, path, '\n');  //read until we find a newline
            if (bytes_read_path <0) {
                snprintf(error_buffer, sizeof(error_buffer), "Error reading path from managers response to PULL command: %s\n", strerror(errno));
                string error_response = "-1 " + string(error_buffer);  
                int bytes_written = write_all(new_sock, error_response.c_str(), error_response.size());  //write the response to the socket
                if (bytes_written < 0) {
                    //cout << "Error writing pull response to manager" << endl;
                    perror("write pull response");
                    exit(1);
                }
                close(new_sock);
                continue;
            }

            //get the file size
            int file_size = get_file_size(path);
            if (file_size < 0) {
                perror("get_file_size");
                close(new_sock);
                exit(1);
            }
            //get the file content
            ifstream file(path);
            if (!file) {
                snprintf(error_buffer, sizeof(error_buffer), "Error opening file: %s\n", strerror(errno));
                string error_response = "-1 " + string(error_buffer);  //the first part is the file size
                int bytes_written = write_all(new_sock, error_response.c_str(), error_response.size());  //write the response to the socket
                if (bytes_written < 0) {
                    cout << "Error writing pull response to manager" << endl;
                    exit(1);
                }
                close(new_sock);
                continue;
            }
            stringstream buffer;
            buffer << file.rdbuf();
            string file_content = buffer.str();
            file.close();

            string pull_response = to_string(file_size) + " " + file_content;  //the first part is the file size
    
            int bytes_written = write_all(new_sock, pull_response.c_str(), pull_response.size());  //write the response to the socket
            if (bytes_written < 0) {
                cout << "Error writing pull response to manager" << endl;
                close(new_sock);
                exit(1);
            }

        } else if (command == "PUSH") {
            //read the path
            string path;
            int bytes_read_path = 0;
            bytes_read_path = read_until_delim(new_sock, path, ' ');  //read until we find a space
            if (bytes_read_path < 0) {
                cout << "Error reading path from manager" << endl;
                close(new_sock);
                exit(1);
            }

            //read the chunk size 
            string chunk_size_str;
            int bytes_read_chunk_size = 0;
            bytes_read_chunk_size = read_until_delim(new_sock, chunk_size_str, ' ');  //read until we find a space
            if (bytes_read_chunk_size < 0) {
                cout << "Error reading chunk size from manager" << endl;
                close(new_sock);
                exit(1);
            }
            int chunk_size = atoi(chunk_size_str.c_str());
            int fd = -1;
            if (chunk_size == -1) {
                fd = open(path.c_str(), O_CREAT | O_WRONLY | O_TRUNC, perm);
                if (fd < 0) {
                    cout << "Error opening file for writing: " << path << endl;
                    close(new_sock);
                    exit(1);
                }
            }
            //i read the first push command 
            //now i will read the file content in chunks until i receive a chunk size of 0 with PUSH commands
            while (true) {
                string command;
                int bytes_read_command = read_until_delim(new_sock, command, ' ');  //read until we find a space
                if (bytes_read_command < 4) {
                    cout << "Error reading command from manager" << endl;
                    close(new_sock);
                    exit(1);
                }
                if (command != "PUSH") {
                    cout << "Error: expected PUSH command, received: " << command << endl;
                    close(new_sock);
                    exit(1);
                }

                //read the path 
                string path;
                int bytes_read_path = 0;
                bytes_read_path = read_until_delim(new_sock, path, ' ');  //read until we find a space
                if (bytes_read_path < 0) {
                    cout << "Error reading path from manager" << endl;
                    close(new_sock);
                    exit(1);
                }

                //read the chunk size 
                string chunk_size_str;
                int bytes_read_chunk_size = 0;
                bytes_read_chunk_size = read_until_delim(new_sock, chunk_size_str, ' ');  //read until we find a space
                if (bytes_read_chunk_size < 0) {
                    cout << "Error reading chunk size from manager" << endl;
                    close(new_sock);
                    exit(1);
                }
                int chunk_size = atoi(chunk_size_str.c_str());

                if (chunk_size > 0) {
                    //read chunk_size bytes from the socket
                    char buffer_content[1025];  
                    int bytes_read_content = read_num_bytes(new_sock, buffer_content, chunk_size);  //read the chunk size bytes from the socket
                    if (bytes_read_content < 0) {
                        cout << "Error reading file content from manager" << endl;
                        close(new_sock);
                        exit(1);
                    } 

                    //open the file for writing in append mode
                    //int fd = open(path.c_str(), O_WRONLY | O_APPEND);
                    if (fd < 0) {
                        cout << "Error opening file for writing: " << path << endl;
                        close(new_sock);
                        exit(1);
                    }
                    //write the content to the file
                    int bytes_written = write(fd, buffer_content, bytes_read_content);
                    if (bytes_written < 0) {
                        cout << "Error writing file content to file: " << path << endl;
                        close(fd);
                        close(new_sock);
                        exit(1);
                    }
                } else if (chunk_size == 0) {
                    cout << "Received 0 chunk size, closing file: " << path << endl;
                    if (fd >= 0) {
                        close(fd);  //close the file descriptor
                        fd = -1;  //reset the file descriptor
                    }
                    break;
                }

            }
          
        }
        //close the connection
        close(new_sock);
    }
    close(listening_sock);
    return 0;
}