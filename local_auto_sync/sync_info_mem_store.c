#include <linux/limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

enum status { SUCCESS, PARTIAL, ERROR, NEW };

typedef struct sync_info_mem_store_node {
  char source_dir[PATH_MAX];
  char target_dir[PATH_MAX];
  enum status status;
  long last_sync_time;
  int active;          // Directory monitoring active
  int doing_full_sunc; // Pending FULL sync
  int error_count;
  int wd; // Watch directory from inotify. If not present then -1
} *sync_info_mem_store;

sync_info_mem_store new_monitor(char *source, char *target, int is_active) {
  sync_info_mem_store new_node =
      (sync_info_mem_store)malloc(sizeof(struct sync_info_mem_store_node));
  strncpy(new_node->source_dir, source, 300);
  strncpy(new_node->target_dir, target, 300);
  new_node->status = NEW;
  new_node->last_sync_time = 0;
  new_node->error_count = 0;
  new_node->active = is_active;
  new_node->wd = -1;
  return new_node;
}

void update_status(sync_info_mem_store monitored, enum status new_status) {
  monitored->status = new_status;
}

void update_last_sync(sync_info_mem_store monitored) {
  monitored->last_sync_time = (int)time(NULL);
}

void update_error_count(sync_info_mem_store monitored, int errs) {
  monitored->error_count += errs;
}

// If target == NULL compare only src, else also the target
int is_same(sync_info_mem_store element, char *src, char *target) {
  if (target != NULL)
    return !strcmp(element->source_dir, src) &&
           !strcmp(element->target_dir, target);
  else
    return !strcmp(element->source_dir, src);
}

int is_same_wd(sync_info_mem_store element, int wd) {
  return element->wd == wd;
}

int update_wd(sync_info_mem_store element, int wd) { element->wd = wd; }

void get_from_to(sync_info_mem_store element, char **src, char **target) {
  *src = element->source_dir;
  *target = element->target_dir;
}

// I assign a value to each of last_sync, st, errors if it is not NULL
void get_last_sync_status_errors(sync_info_mem_store element,
                                 long int *last_sync, enum status *st,
                                 int *errors) {
  if (last_sync != NULL)
    *last_sync = element->last_sync_time;
  if (st != NULL)
    *st = element->status;
  if (errors != NULL)
    *errors = element->error_count;
}

int get_wd(sync_info_mem_store element) { return element->wd; }

void set_active(sync_info_mem_store element, int set_to) {
  element->active = set_to;
}

int get_active(sync_info_mem_store element) { return element->active; }

void set_doing_full(sync_info_mem_store element, int set_to) {
  element->doing_full_sunc = set_to;
}

int get_doing_full(sync_info_mem_store element) {
  return element->doing_full_sunc;
}

void get_active_char(sync_info_mem_store element, char str[11]) {
  switch (element->active) {
  case 0:
    strcpy(str, "Not active");
    break;
  case 1:
    strcpy(str, "Active");
    break;
  default:
    strcpy(str, "Unknown");
    break;
  }
}