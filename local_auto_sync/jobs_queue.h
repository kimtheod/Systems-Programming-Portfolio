typedef struct job *Job;

typedef struct queue *Queue;

Queue initialize_queue();

void add_job(Queue q, char* from, char* to, char* filename, char* mode, int wd);
int get_job(Queue q, char* from, char* to, char* filename, char* mode, int* wd);
int get_queued_items(Queue q);
int is_in_queue(Queue q, char* from, char* mode);