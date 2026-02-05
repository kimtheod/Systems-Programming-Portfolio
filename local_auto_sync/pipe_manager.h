int** initialise(int max_workers);
int add_pipe(int**, int n, int pid, int p_out, int wd);
int remove_get_pipe(int**, int n, int pid, int* wd);
void free_arr(int** array, int n);
int is_wd_in_workers(int** arr, int n, int wd);