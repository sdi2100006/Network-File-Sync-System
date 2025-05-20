#include "../include/utilities.hpp"
#include <ctime>
#include <cstdlib>
#include <sstream>
#include <sys/types.h>
#include <sys/stat.h>
#include <unistd.h>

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