// Array where data for active workers is stored

#include <stdlib.h>

#define WORKER_PID 0
#define WORKER_PIPE 1
#define WORKER_WD 2

// Initialization of array with malloc
int **initialise(int max_workers) {
  int **arr = malloc(sizeof(int *) * max_workers);
  for (int i = 0; i < max_workers; i++) {
    arr[i] = malloc(sizeof(int) * 3);
    arr[i][WORKER_PID] = 0;
    arr[i][WORKER_PIPE] = 0;
    arr[i][WORKER_WD] = 0;
  }
  return arr;
}

int add_pipe(int **arr, int n, int pid, int p_out, int wd) {
  for (int i = 0; i < n; i++) {
    if (arr[i][WORKER_PID] ==
        0) { // 0 is the value for empty position in the array
      arr[i][WORKER_PID] = pid;
      arr[i][WORKER_PIPE] = p_out;
      arr[i][WORKER_WD] = wd;
      return 1;
    }
  }
  return -1;
}

int remove_get_pipe(int **arr, int n, int pid, int *wd) {
  for (int i = 0; i < n; i++) {
    if (arr[i][WORKER_PID] == pid) {
      arr[i][WORKER_PID] = 0;
      *wd = arr[i][WORKER_WD];
      return arr[i][WORKER_PIPE];
    }
  }
  return -1;
}

int is_wd_in_workers(int **arr, int n, int wd) {
  for (int i = 0; i < n; i++) {
    // If wd matches and this position is active (i.e. PID!=0)
    if (arr[i][WORKER_WD] == wd && arr[i][WORKER_PID] != 0) {
      return 1;
    }
  }
  return 0;
}

void free_arr(int **array, int n) {
  for (int i = 0; i < n; i++) {
    free(array[i]);
  }
  free(array);
}