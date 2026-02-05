#include <stdio.h>
#include <time.h>

// Returns a string containing the time given in rawtime
// in the required format. If rawtime==NULL, the current time is used.
// The string must be freed after use
void get_str_time(time_t *rawtime, char buffer[26]) {
  if (rawtime == NULL) {
    time_t time_struct;
    time(&time_struct);
    rawtime = &time_struct;
  }
  struct tm *timeinfo = localtime(rawtime);
  strftime(buffer, 26, "%Y-%m-%d %H:%M:%S", timeinfo);
}

// Prints the current time to stdout
void print_log_time() {
  char buffer[26];
  get_str_time(NULL, buffer);
  printf("[%s] ", buffer);
}