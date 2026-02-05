#include "sync_info_mem_store.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct jobs_buffer {
  sync_info_mem_store port_info;
  char *filename;
} *JobBuffer;

JobBuffer init_buffer(int n) {
  JobBuffer buf = calloc(n, sizeof(struct jobs_buffer));
  if (buf == NULL) {
    perror("calloc");
  }
  return buf;
}

// Adds a new job to the buffer. If there is no space, it blocks until something
// leaves (signaled by get_job)
void add_job(sync_info_mem_store port_info, char *filename,
             pthread_cond_t *job_avail, pthread_cond_t *buf_free,
             pthread_mutex_t *buffer_mutex, int buf_size, JobBuffer buflist) {
  int done = 0;
  pthread_mutex_lock(buffer_mutex);
  while (1) {
    for (int i = 0; i < buf_size; i++) {
      if (buflist[i].filename == NULL) {
        buflist[i].filename = filename;
        buflist[i].port_info = port_info;
        done = 1;
        // There is a job available after the current insertion, the
        // corresponding condvar is signaled
        pthread_cond_signal(job_avail);
        break;
      }
    }
    // The job was inserted, no need to block
    if (done)
      break;

    // It will block until space is found
    pthread_cond_wait(buf_free, buffer_mutex);
  }
  pthread_mutex_unlock(buffer_mutex);
}

// Removes a job from the buffer, stores its data in filename and data.
// If there is no job, it blocks until something is inserted (signaled by
// add_job), provided wait_on_empty_buffer==1. If wait_on_empty_buffer==0, it
// returns 0 if there is no job. If it takes a job it returns 1.
int get_job(pthread_cond_t *job_avail, pthread_cond_t *buf_free,
            pthread_mutex_t *buffer_mutex, int buf_size, JobBuffer buflist,
            sync_info_mem_store *data, char **filename,
            int *wait_on_empty_buffer) {
  int done = 0;
  pthread_mutex_lock(buffer_mutex);
  while (1) {
    for (int i = 0; i < buf_size; i++) {
      if (buflist[i].filename != NULL) {
        *filename = buflist[i].filename;
        *data = buflist[i].port_info;
        buflist[i].filename = NULL;
        buflist[i].port_info = NULL;
        done = 1;
        break;
      }
    }
    if (done) {
      pthread_cond_signal(buf_free);
      break;
    }

    if (*wait_on_empty_buffer) {
      // It will block until a job arrives
      pthread_cond_wait(job_avail, buffer_mutex);
    } else {
      break;
    }
  }
  pthread_mutex_unlock(buffer_mutex);

  return done;
}

// Returns 1 if there is a job with the same data and filename in the buffer.
int is_in_buffer(char *filename, sync_info_mem_store data, int buf_size,
                 JobBuffer buflist, pthread_mutex_t *buffer_mutex) {
  pthread_mutex_lock(buffer_mutex);
  for (int i = 0; i < buf_size; i++) {
    if (buflist[i].port_info == data &&
        !strcmp(buflist[i].filename, filename)) {
      pthread_mutex_unlock(buffer_mutex);
      return 1;
    }
  }
  pthread_mutex_unlock(buffer_mutex);
  return 0;
}

// Cancel (remove from buffer) jobs that exist with the same
// sync_info_mem_store. Returns 1 if such a job was found, otherwise 0.
int cancel_jobs(sync_info_mem_store data, int buf_size, JobBuffer buflist,
                pthread_mutex_t *buffer_mutex, pthread_cond_t *buf_free) {
  pthread_mutex_lock(buffer_mutex);
  int found = 0;
  for (int i = 0; i < buf_size; i++) {
    if (buflist[i].port_info == data) {
      free(buflist[i].filename);
      buflist[i].filename = NULL;
      buflist[i].port_info = NULL;
      pthread_cond_signal(buf_free);
      found = 1;
    }
  }
  pthread_mutex_unlock(buffer_mutex);
  return found;
}