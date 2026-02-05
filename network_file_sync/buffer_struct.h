#pragma once
#include "sync_info_mem_store.h"
#include <pthread.h>
#include <stdlib.h>

typedef struct jobs_buffer {
    sync_info_mem_store port_info;
    char* filename;
} * JobBuffer;

JobBuffer init_buffer(int size);

void add_job(sync_info_mem_store port_info, char* filename, pthread_cond_t* job_avail, 
pthread_cond_t* buf_free, pthread_mutex_t* buffer_mutex,
int buf_size, JobBuffer buflist);

int get_job(pthread_cond_t* job_avail, 
pthread_cond_t* buf_free, pthread_mutex_t* buffer_mutex,
int buf_size, JobBuffer buflist, sync_info_mem_store *data, char** filename, int* wait_on_empty_buffer);

int is_in_buffer(char* filename, sync_info_mem_store data, int buf_size, JobBuffer buflist, pthread_mutex_t* buffer_mutex);
int cancel_jobs(sync_info_mem_store data, int buf_size, JobBuffer buflist, pthread_mutex_t* buffer_mutex, pthread_cond_t* buf_free);