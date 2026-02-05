#pragma once

typedef struct sync_info_mem_store_node *sync_info_mem_store;

sync_info_mem_store new_monitor(char* source_host, char* target_host, int source_port, int target_port, char* source, char* target, int is_active);
int is_same(sync_info_mem_store element, char* src, char* target);
int is_same_dir(sync_info_mem_store element, char* src, char* target);

void get_from_to(sync_info_mem_store element, char** src, char ** target);

char* get_friendly_from(sync_info_mem_store element);
char* get_friendly_to(sync_info_mem_store element);
char* get_host(sync_info_mem_store element, int which);
int get_port(sync_info_mem_store element, int which);