#pragma once
#include "sync_info_mem_store.h"

typedef struct list *List;

List add_item(List list, sync_info_mem_store item);
sync_info_mem_store search_item(List list, char* src, char* target);
void destroy_list(List list);
List remove_item(List list, sync_info_mem_store ptr);
sync_info_mem_store search_item_dir(List list, char* src, char* target, List* stopped_at);