#pragma once
#include <string>

using namespace std;

#define perm 0644
#define ERROR_SIZE 256
#define BUFF_SIZE 1024
#define COMMAND_SIZE 256

typedef struct sync_info {
    string source_host;
    int source_port;
    string source_dir;
    string target_host;
    int target_port;
    string target_dir;
    string status;
    char last_sync_time[20];
    bool active;
    int error_count;
} sync_info_struct;

typedef struct job {
    string source_host;
    int source_port;
    string source_dir;
    string target_host;
    int target_port;
    string target_dir;
    string filename;
    string operation;
    bool from_console;
} job_struct;

typedef struct report_info{
    string timestamp;
    string source;
    string dest;
    pid_t pid;
    string operation;
    string status;
    string errors;
    int num;
} report_info_struct;

typedef struct config_entries {
    string source_host;
    int source_port;
    string source_dir;
    string target_host;
    int target_port;
    string target_dir;
    bool from_console;
} config_entries_struct;