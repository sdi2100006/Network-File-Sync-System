#include <string>
#include <vector>

using namespace std;

char* get_current_time();

int get_random_index(int);

vector<string> split(string str, char delimeter);

int get_file_size(string filename);

int write_all(int socket_fd, const char* buffer, int length);

int read_until_delim(int socket_fd, string& buffer, char delim);

int read_num_bytes(int socket_fd, char *buffer, int num_bytes);

void cleanup(string manager_logfile);

vector<char*> parse_directory(const char dirname[]);