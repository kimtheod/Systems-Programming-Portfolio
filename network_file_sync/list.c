// Linked list containing the elements for monitored directories
#include "sync_info_mem_store.h"
#include <stdlib.h>

typedef struct list {
  sync_info_mem_store item;
  struct list *next;
} *List;

// Add element to the end of the list
List add_item(List list, sync_info_mem_store item) {
  List node = malloc(sizeof(struct list));
  node->item = item;
  node->next = NULL;

  if (list == NULL)
    return node;

  List traverse = list;

  while (traverse->next != NULL)
    traverse = traverse->next;

  traverse->next = node;
  return list;
}

// Check if there is an element with src and target (in format
// dir@hostname:port) If target == NULL, then only src is checked Returns the
// pointer to the matching element or NULL
sync_info_mem_store search_item(List list, char *src, char *target) {
  List traverse = list;
  while (traverse != NULL) {
    if (is_same(traverse->item, src, target))
      return traverse->item;
    traverse = traverse->next;
  }
  return NULL;
}

// Search if there is an element with the same src and target dir
// If target == NULL, then only src is checked
// Returns the pointer to the matching element or NULL
// Stores in last_pos the next list entry from the one found, so we can continue
// the search
sync_info_mem_store search_item_dir(List list, char *src, char *target,
                                    List *last_pos) {
  List traverse = list;
  while (traverse != NULL) {
    if (is_same_dir(traverse->item, src, target)) {
      *last_pos = traverse->next;
      return traverse->item;
    }
    traverse = traverse->next;
  }
  return NULL;
}

// Removes the given pointer from the list
List remove_item(List list, sync_info_mem_store ptr) {
  List traverse = list;
  if (ptr == traverse->item) {
    list = traverse->next;
    free(traverse);
    return list;
  }
  while (traverse->next != NULL) {
    if (ptr == traverse->next->item) {
      List tmp = traverse->next;
      traverse->next = traverse->next->next;
      return list;
    }
    traverse = traverse->next;
  }
  return list;
}

// Frees all the space allocated by the list and its elements
void destroy_list(List list) {
  List traverse = NULL;
  while (list != NULL) {
    traverse = list->next;
    free(list->item);
    free(list);
    list = traverse;
  }
}