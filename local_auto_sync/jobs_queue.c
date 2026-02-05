// Queue where pending jobs to be done are stored

#include <linux/limits.h>
#include <stdlib.h>
#include <string.h>

typedef struct job {
  char from[PATH_MAX];
  char to[PATH_MAX];
  char filename[256];
  char mode[9]; // Operation (FULL, ADDED, MODIFIED, DELETED)
  int wd;       // Watch descriptor from inotify
  struct job *next;
} *Job;

typedef struct queue {
  Job head;
  Job tail;
  int items;
} *Queue;

Queue initialize_queue() {
  Queue q = malloc(sizeof(struct queue));
  q->head = NULL;
  q->tail = NULL;
  q->items = 0;
  return q;
}

// Addition of job to the end of the queue
void add_job(Queue q, char *from, char *to, char *filename, char *mode,
             int wd) {
  Job new_job = malloc(sizeof(struct job));
  strcpy(new_job->from, from);
  strcpy(new_job->to, to);
  strcpy(new_job->filename, filename);
  strcpy(new_job->mode, mode);
  new_job->wd = wd;
  new_job->next = NULL;

  if (q->head == NULL && q->tail == NULL) {
    q->head = new_job;
    q->tail = new_job;
  } else {
    q->tail->next = new_job;
    q->tail = new_job;
  }
  (q->items)++;
}

// Removing job from the queue. If there is at least one in the queue returns 1,
// else -1
int get_job(Queue q, char *from, char *to, char *filename, char *mode,
            int *wd) {
  if (q->head == NULL)
    return -1;

  Job to_remove = q->head;
  strcpy(from, to_remove->from);
  strcpy(to, to_remove->to);
  strcpy(filename, to_remove->filename);
  strcpy(mode, to_remove->mode);
  *wd = to_remove->wd;

  if (q->items == 1) {
    q->head = NULL;
    q->tail = NULL;
  } else {
    q->head = to_remove->next;
  }

  (q->items)--;
  free(to_remove);
  return 1;
}

// Returns the number of jobs in the queue
int get_queued_items(Queue q) { return q->items; }

// Returns whether the queue contains a job with source dir 'from'.
// If mode!=NULL uses also the operation as comparison criterion
int is_in_queue(Queue q, char *from, char *mode) {
  Job traverse = q->head;
  while (traverse != NULL) {
    if (!strcmp(from, traverse->from)) {
      // The 'from' field matches

      if (mode != NULL)
        // true if the mode also matches
        return !strcmp(mode, traverse->mode);
      else
        return 1;
    }
    traverse = traverse->next;
  }
  return 0;
}