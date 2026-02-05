enum status {SUCCESS, PARTIAL, ERROR, NEW};

typedef struct sync_info_mem_store_node *sync_info_mem_store;

sync_info_mem_store new_monitor(char* source, char* target, int is_active);
void update_status(sync_info_mem_store monitored, enum status new_status);
void update_last_sync(sync_info_mem_store monitored);
void update_error_count(sync_info_mem_store monitored, int errs);
void set_active(sync_info_mem_store element, int set_to);
void set_doing_full(sync_info_mem_store element, int set_to);
int is_same(sync_info_mem_store element, char* src, char* target);
int is_same_wd(sync_info_mem_store element, int wd);

int update_wd(sync_info_mem_store element, int wd);
void get_from_to(sync_info_mem_store element, char** src, char ** target);
void get_last_sync_status_errors(sync_info_mem_store element, long int* last_sync, enum status* st, int* errors);
void get_active_char(sync_info_mem_store element, char str[11]);
int get_wd(sync_info_mem_store element);
int get_active(sync_info_mem_store element);
int get_doing_full(sync_info_mem_store element);