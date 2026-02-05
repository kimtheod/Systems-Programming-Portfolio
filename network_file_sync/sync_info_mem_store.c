#include <linux/limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

typedef struct sync_info_mem_store_node {
  char source_host[40];
  char target_host[40];
  int source_port;
  int target_port;
  char source_dir[PATH_MAX];
  char target_dir[PATH_MAX];
  char friendly_name_from[PATH_MAX + 46];
  char friendly_name_to[PATH_MAX + 46];
} *sync_info_mem_store;

sync_info_mem_store new_monitor(char *source_host, char *target_host,
                                int source_port, int target_port, char *source,
                                char *target, int is_active) {
  sync_info_mem_store new_node =
      (sync_info_mem_store)malloc(sizeof(struct sync_info_mem_store_node));
  strncpy(new_node->source_dir, source, PATH_MAX);
  strncpy(new_node->source_host, source_host, 39);
  strncpy(new_node->target_dir, target, PATH_MAX);
  strncpy(new_node->target_host, target_host, 39);
  snprintf(new_node->friendly_name_from, PATH_MAX + 46, "%s@%s:%d", source,
           source_host, source_port);
  snprintf(new_node->friendly_name_to, PATH_MAX + 46, "%s@%s:%d", target,
           target_host, target_port);
  new_node->source_port = source_port;
  new_node->target_port = target_port;
  return new_node;
}

// If target == NULL compare only src, otherwise target too
int is_same(sync_info_mem_store element, char *src, char *target) {
  if (target != NULL)
    return !strcmp(element->friendly_name_from, src) &&
           !strcmp(element->friendly_name_to, target);
  else
    return !strcmp(element->friendly_name_from, src);
}

// If target == NULL compare only src, otherwise target too
int is_same_dir(sync_info_mem_store element, char *src, char *target) {
  if (target != NULL)
    return !strcmp(element->source_dir, src) &&
           !strcmp(element->target_dir, target);
  else
    return !strcmp(element->source_dir, src);
}

void get_from_to(sync_info_mem_store element, char **src, char **target) {
  *src = element->source_dir;
  *target = element->target_dir;
}

char *get_friendly_from(sync_info_mem_store element) {
  return element->friendly_name_from;
}

char *get_friendly_to(sync_info_mem_store element) {
  return element->friendly_name_to;
}

// which==0: source host
// which==1: target host
char *get_host(sync_info_mem_store element, int which) {
  if (which == 0)
    return element->source_host;
  else
    return element->target_host;
}

// which==0: source port
// which==1: target port
int get_port(sync_info_mem_store element, int which) {
  if (which == 0)
    return element->source_port;
  else
    return element->target_port;
}