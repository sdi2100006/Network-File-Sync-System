#include "../include/utilities.hpp"
#include <ctime>
#include <cstdlib>
#include <sstream>
#include <sys/types.h>
#include <sys/stat.h>
#include <unistd.h>
#include <iostream>
#include <string.h>

using namespace std;

char* get_current_time () {
    time_t raw_time;
    struct tm *time_info;
    static char formatted_time[20];

    time(&raw_time);
    time_info = localtime(&raw_time);
    strftime(formatted_time, sizeof(formatted_time), "%F %T", time_info);
    //cout << "DEBUG: " << formatted_time << endl;
    return formatted_time;
}

int get_random_index(int worker_limit) {
    return rand() % worker_limit;
}

vector<string> split(string str, char delimeter) {
    stringstream ss(str);
    string token;
    vector<string> parts;

    while (getline(ss, token, delimeter)) {
        parts.push_back(token);
    }

    return parts;
}

int get_file_size(string filepath) {
    struct stat file_stat;
    if (stat(filepath.c_str(), &file_stat) == -1) {
        perror("stat");
        return -1;
    }
    return file_stat.st_size;
}

int write_all(int socket_fd,const char* buffer, int length) {
    int total_written = 0;
    while (total_written < length) {
        int bytes_written = write(socket_fd, buffer + total_written, length - total_written);
        if (bytes_written < 0) {
            perror("write");
            return -1;
        }
        total_written += bytes_written;
    }
    return total_written;
}

int read_until_delim(int socket_fd, string& buffer, char delim) {   //reads one char at a time until the delimiter is found
    char ch;
    int total_read = 0;
    while (true) {
        //cout << "DEBUG: Waiting to read a char..." << endl; // Debugging line
        int bytes_read = read(socket_fd, &ch, 1);
        //cout << "DEBUG: Read char: " << ch << endl; // Debugging line
        if (bytes_read < 0) {
            perror("read");
            return -1;
        } 
        if (bytes_read == 0) { // EOF
            break;
        }
        total_read += bytes_read;
        if (ch == delim) {
            break;
        }
        buffer += ch;
    }
    return total_read;
}

int read_num_bytes(int socket_fd, char *buffer, int num_bytes) {
    int total_read = 0;
    while (total_read < num_bytes) {
        int bytes_read = read(socket_fd, buffer + total_read, num_bytes - total_read);
        if (bytes_read < 0) {
            perror("read");
            return -1;
        }
        if (bytes_read == 0) { // EOF
            break;
        }
        total_read += bytes_read;
    }
    return total_read;
}

void cleanup(string manager_logfile) {
    if (access(manager_logfile.c_str(), F_OK) == 0) {       //file exists
        if (unlink(manager_logfile.c_str()) == -1) {    //delete it
            perror("cant delete logfile");
            exit(1);
        }
    }
}
