#define _POSIX_C_SOURCE 200809L

#include "jobs_queue.h"
#include "list.h"
#include "pipe_manager.h"
#include "time_functions.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <linux/limits.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/inotify.h>
#include <sys/signalfd.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define BUF_LEN (10 * (sizeof(struct inotify_event) + 256))
#define Tostring(x) to_str(x)
#define to_str(s) #s
#define CLEAN_LOGFILE_ON_INITIALIZE

int workers_limit = 5;
int active_workers = 0;
static struct sigaction siga;
int **pipe_arr;
List monitored = NULL;
char cwd[PATH_MAX];
Queue queued_jobs;
FILE *logfile_fp;

// Writes message to logfile_fp, depending on the given parameters
// Uses the current time for the timestamp
void write_to_logfile(char *message, char *from, char *to, int errors) {
  char time_now[26];
  get_str_time(NULL, time_now);
  if (from == NULL) {
    fprintf(logfile_fp, "[%s] %s\n", time_now, message);
  } else if (to == NULL) {
    fprintf(logfile_fp, "[%s] %s %s\n", time_now, message, from);
  } else if (errors == -1) {
    fprintf(logfile_fp, "[%s] %s %s -> %s\n", time_now, message, from, to);
  } else {
    fprintf(logfile_fp, "[%s] %s %s -> %s Errors: %d\n", time_now, message,
            from, to, errors);
  }
  fflush(logfile_fp);
}

// Creation and return of inotify file descriptor
int open_inotify_fd() {
  int fd;
  fd = inotify_init();

  if (fd < 0) {
    perror("inotify_init failed: ");
    exit(1);
  }
  return fd;
}

// Add dir to be monitored by inotify (fd), returns watch descriptor
int add_watch(int fd, char *dir) {
  int wd = inotify_add_watch(fd, dir, IN_CREATE | IN_DELETE | IN_MODIFY);
  if (wd < 0) {
    perror("inotify_add_watch");
    return -1;
  }

  print_log_time();
  printf("Monitoring started for %s\n", dir);
  write_to_logfile("Monitoring started for", dir, NULL, -1);

  return wd;
}

void make_worker(char *from, char *to, char *filename, char *mode, int wd);

// Addition of pair from -> to for monitoring and updating sync_info_mem_store.
// Finally, full synchronization

void add_command(int inotify_fd, char *from, char *to) {
  sync_info_mem_store res = search_item(monitored, from, NULL);
  char *expected_from, *expected_to;
  char date[26];

  if (res != NULL) { // If there is a registered synchronization from 'from' in
                     // our structure
    get_from_to(res, &expected_from, &expected_to);
    int is_active = get_active(res);

    // If the target given is different from the registered one (command
    // rejected) or if the pair (from, to) is already being actively monitored.
    if (strcmp(to, expected_to) || is_active) {
      print_log_time();
      printf("Already in queue: %s\n", from);
      return;
    }
  }

  int wd;
  if (res != NULL) { // Reactivation of monitoring for the pair (from, to)
    update_status(res, NEW);
    set_active(res, 1);
    wd = add_watch(inotify_fd, from);
    update_wd(res, wd);
    set_doing_full(res, 1);
    make_worker(from, to, "ALL", "FULL", wd);
    return;
  }

  sync_info_mem_store tmp;
  DIR *dir = opendir(from);
  if (dir) { // Source dir exists
    closedir(dir);
  } else if (ENOENT == errno) { // Source directory does not exist
    print_log_time();
    printf("Source does not exist: %s\n", from);
    return;
  } else {
    perror("Error accessing source");
    return;
  }

  dir = opendir(to);
  if (dir) { // Target dir exists
    closedir(dir);
  } else if (ENOENT == errno) { // Target directory does not exist - creating it
    int res = mkdir(to, 0755);
    if (res == -1) {
      perror("mkdir");
      return;
    }
  }

  tmp = new_monitor(from, to, 0);
  monitored = add_item(monitored, tmp);

  print_log_time();
  printf("Added directory: %s -> %s\n", from, to);

  write_to_logfile("Added directory:", from, to, -1);

  wd = add_watch(inotify_fd, from);
  if (wd == -1) {
    return;
  }

  update_wd(tmp, wd);
  set_active(tmp, 1);
  set_doing_full(tmp, 1);
  make_worker(from, to, "ALL", "FULL", wd); // Full synchronization at startup
}

// Adds (source, target) from configfile
int configfile_handler(const char *filename, List *monitored, int in_fd) {
  FILE *fp = fopen(filename, "r");

  if (fp == NULL) {
    perror("error opening configfile");
    exit(2);
  }

  char from[PATH_MAX + 1];
  char to[PATH_MAX + 1];

  while (fscanf(fp, "%" Tostring(PATH_MAX) "s %" Tostring(PATH_MAX) "s", from,
                to) == 2) {
    add_command(in_fd, from, to);
    fgetc(fp); // Catches the newline at the end of the line
  }

  fclose(fp);
  return 0;
}

// Job termination process after worker sent the signal.
// Reading and decoding EXEC_REPORT from worker's pipe
// and updating structures and logs. If take_job_from_queue is true, takes the
// next job from the queue
void close_job(pid_t pid, int status, int take_job_from_queue) {
  int bytes_read, wd;
  char *from, *to;
  char buffer[1000] = {0};

  active_workers--;

  // Find the pipe corresponding to the terminated pid and remove it from active
  // processes.
  int pipe_fd = remove_get_pipe(pipe_arr, workers_limit, (int)pid, &wd);

  bytes_read = read(pipe_fd, buffer, 1000);

  char str_status[9];

  // Find the position where sync status is mentioned. Always mentioned 8
  // characters after the substring "STATUS: "

  char *ptr = strstr(buffer, "STATUS: ");

  // Substring "STATUS: " not found. Error.
  if (ptr == NULL)
    return;
  enum status struct_status;

  // Examine the 8th character, immediately after "STATUS: "
  switch (ptr[8]) {
  case 'S':
    strcpy(str_status, "SUCCESS");
    struct_status = SUCCESS;
    break;
  case 'P':
    strcpy(str_status, "PARTIAL");
    struct_status = PARTIAL;
    break;
  case 'E':
    strcpy(str_status, "ERROR");
    struct_status = ERROR;
    break;
  default: // Error
    return;
  }

  // Operation value at most 8 characters "MODIFIED"
  char operation[9];
  char details[500];

  // Worker has exit code depending on the operation given to it.
  int op = WEXITSTATUS(status);

  switch (op) {
  case 0:
    strcpy(operation, "FULL");
    break;
  case 1:
    strcpy(operation, "ADDED");
    break;
  case 2:
    strcpy(operation, "MODIFIED");
    break;
  case 3:
    strcpy(operation, "DELETED");
    break;
  }

  // After "DETAILS: " (9 characters), the number of successful and failed
  // copies
  ptr = strstr(buffer, "DETAILS: ");
  int i;

  // Read until newline, copying "x files copied, y skipped" or "File: x" from
  // the report
  for (i = 0; ptr[9 + i] != '\n' && i < 50; i++) {
    details[i] = ptr[9 + i];
  }
  details[i] = '\0';

  sync_info_mem_store tmp = search_item_wd(monitored, wd);
  enum status st;
  get_from_to(tmp, &from, &to);
  get_last_sync_status_errors(tmp, NULL, &st, NULL);

  int errors = 0;
  char *errors_buf = NULL;

  // If there were errors in FULL copy, where then I will have status PARTIAL or
  // ERROR. Update of error counter in the structure.
  if ((struct_status == PARTIAL || struct_status == ERROR) && op == 0) {
    // The number of errors immediately after "files copied, " (14 characters)
    errors_buf = strstr(buffer, "files copied, ");
    errors = atoi(errors_buf + 14);
    update_error_count(tmp, errors);
  }

  // Finding position "ERRORS\n". If it exists and I didn't do a FULL copy, then
  // I must learn the error that occurred
  char *errors_pos = strstr(buffer, "ERRORS\n");
  if (errors_pos != NULL && op != 0) {
    // The error will be in the format "filename: error_description" followed by
    // newline So, I find the text between ": "  και στο "\n" and copy it
    char *error_msg = strstr(errors_pos, ": ") + 2;
    char *to_msg = strstr(error_msg, "\n");
    int error_len = to_msg - error_msg;
    update_error_count(tmp, 1);

    // In details there will be the message "File: filename" from before
    // I will add " - error_type"
    strcat(details, " - ");

    // Ensure I won't write more than the details buffer
    int avail_space = 500 - strlen(details);
    error_len = avail_space < error_len ? avail_space : error_len;
    strncat(details, error_msg, error_len);
  }

  char date[26];

  // FULL sync happens when monitoring was activated (where status == NEW)
  if (op == 0 && st != NEW) {
    get_str_time(NULL, date);
    printf("[%s] Sync completed %s -> %s Errors: %d\n", date, from, to, errors);
    write_to_logfile("Sync completed", from, to, errors);
  }

  update_status(tmp, struct_status);
  update_last_sync(tmp);
  set_doing_full(tmp, 0);

  get_str_time(NULL, date);
  fprintf(logfile_fp, "[%s] [%s] [%s] [%d] [%s] [%s] [%s]\n", date, from, to,
          pid, operation, str_status, details);
  fflush(logfile_fp);
  close(pipe_fd);

  // If activated by take_job_from_queue, then a worker is created for the next
  // job in the queue, if it exists
  if (get_queued_items(queued_jobs) > 0 && take_job_from_queue) {
    char q_from[PATH_MAX], q_to[PATH_MAX];
    char filename[256];
    char mode[9];
    int q_wd;
    get_job(queued_jobs, q_from, q_to, filename, mode, &q_wd);
    make_worker(q_from, q_to, filename, mode, q_wd);
  }
}

// Creation of new worker for the job described in arguments. If we are at max
// workers it is added to the jobs queue.
void make_worker(char *from, char *to, char *filename, char *mode, int wd) {
  int tmp_pipe[2];
  int fork_res;

  // If I can add a new worker
  if (active_workers < workers_limit) {
    // Creation of pipe for worker - manager communication
    if (pipe(tmp_pipe) == -1) {
      perror("pipe");
      exit(1);
    }

    if ((fork_res = fork()) == -1) {
      perror("fork");
      exit(1);
    } else if (fork_res == 0) {
      // Worker code

      // Closes the reader part of the pipe - not needed
      close(tmp_pipe[0]);

      // Redirect stdout to the write part of the pipe
      close(STDOUT_FILENO);
      dup2(tmp_pipe[1], STDOUT_FILENO);

      // Execution of worker (adding full path for its binary)
      strcat(cwd, "/worker");
      int retval = execl(cwd, "worker", from, to, filename, mode, NULL);
      if (retval == -1) {
        perror("execl");
        exit(1);
      }
    } else {
      // Manager code

      // Closing the writer part
      close(tmp_pipe[1]);

      // Converting read pipe to non blocking
      int retval =
          fcntl(tmp_pipe[0], F_SETFL, fcntl(tmp_pipe[0], F_GETFL) | O_NONBLOCK);
      if (retval == -1) {
        perror("fcntl");
      }

      // Update pipe_arr with the new active worker
      add_pipe(pipe_arr, workers_limit, fork_res, tmp_pipe[0], wd);
      active_workers++;
    }
  } else {
    // Add job to queue
    add_job(queued_jobs, from, to, filename, mode, wd);
  }
}

// Handling event from inotify.
void inotify_event_handler(int inotify_fd) {
  char buffer[BUF_LEN];
  struct inotify_event *event;
  int n = sizeof(struct inotify_event);
  int read_data = 0;
  sync_info_mem_store tmp;

  // Reading at most 10 inotify events
  int res = read(inotify_fd, buffer, BUF_LEN);
  if (res < 0) {
    perror("read");
    exit(2);
  }

  char *i = buffer;
  while (i < buffer + res) {
    event = (struct inotify_event *)i;
    char *from, *to;
    char mode[9];
    switch (event->mask) {
    case IN_CREATE:
      strcpy(mode, "ADDED");
      break;
    case IN_MODIFY:
      strcpy(mode, "MODIFIED");
      break;
    case IN_DELETE:
      strcpy(mode, "DELETED");
      break;
    case IN_IGNORED:
      return;
    }

    // Finding data from structure for the watch descriptor of the event
    tmp = search_item_wd(monitored, event->wd);
    get_from_to(tmp, &from, &to);

    make_worker(from, to, event->name, mode, event->wd);

    // Continue to next event (size of inotify_event and filename_path)
    i += n + event->len;
  }
}

// Termination of fss_manager
void shutdown_process(int inotify_fd) {
  int status;
  char date[26];

  get_str_time(NULL, date);
  printf("[%s] Shutting down manager...\n", date);

  // Termination of inotify struct
  close(inotify_fd);

  get_str_time(NULL, date);
  printf("[%s] Waiting for all active workers to finish.\n", date);

  // Waiting for all active workers to terminate
  while (active_workers) {
    pid_t pid = wait(&status);
    close_job(pid, status, 0);
  }

  get_str_time(NULL, date);
  printf("[%s] Processing remaining queued tasks.\n", date);

  // Pending jobs run per workers_limit
  while (get_queued_items(queued_jobs)) {
    while (active_workers < workers_limit && get_queued_items(queued_jobs)) {
      char q_from[PATH_MAX], q_to[PATH_MAX];
      char filename[256];
      char mode[9];
      int q_wd;
      get_job(queued_jobs, q_from, q_to, filename, mode, &q_wd);
      make_worker(q_from, q_to, filename, mode, q_wd);
    }

    while (active_workers) {
      pid_t pid = wait(&status);
      close_job(pid, status, 0);
    }
  }

  get_str_time(NULL, date);
  printf("[%s] Manager shutdown complete.\n", date);

  // Free of all allocated space
  destroy_list(monitored);
  free(queued_jobs);
  free_arr(pipe_arr, workers_limit);
  fclose(logfile_fp);
  exit(0);
}

// Signal handler for SIGINT/SIGTERM to trigger graceful shutdown
static int shutdown_requested = 0;
static int global_inotify_fd = -1;

void signal_handler(int sig) { shutdown_requested = 1; }

int main(int argc, char *argv[]) {
  // Initialization of jobs queue
  queued_jobs = initialize_queue();

  char *cwd_res = getcwd(cwd, PATH_MAX);
  if (cwd_res == NULL) {
    perror("getcwd");
    exit(1);
  }

  char *logfile = NULL, *configfile = NULL;
  int inotify_fd = open_inotify_fd();
  global_inotify_fd = inotify_fd;

  if (argc % 2 == 0) {
    fprintf(
        stderr,
        "You have not given values for all arguemnts. Please check again.\n");
    exit(1);
  }

  for (int i = 2; i < argc; i += 2) {
    if (strcmp(argv[i - 1], "-l") == 0) { // logfile path
      logfile = argv[i];
    } else if (strcmp(argv[i - 1], "-c") == 0) { // configfile path
      configfile = argv[i];
    } else if (strcmp(argv[i - 1], "-n") == 0) { // workers number
      workers_limit = atoi(argv[i]);
    }
  }

  // Initialization of array with active workers
  pipe_arr = initialise(workers_limit);

  if (workers_limit < 1)
    workers_limit = 5;

  if (logfile == NULL) {
    fprintf(stderr, "Path for logfile not given.\n");
    exit(1);
  }

#ifdef CLEAN_LOGFILE_ON_INITIALIZE
  logfile_fp = fopen(logfile, "w");
#else
  logfile_fp = fopen(logfile, "a");
#endif

  if (logfile_fp == NULL) {
    perror("Can't open logfile");
    exit(2);
  }

  // Set up signal handler for graceful shutdown
  struct sigaction sa;
  sa.sa_handler = signal_handler;
  sigemptyset(&sa.sa_mask);
  sa.sa_flags = 0;
  sigaction(SIGINT, &sa, NULL);
  sigaction(SIGTERM, &sa, NULL);

  // Blocking SIGCHLD signal, since it will be handled via signalfd
  sigset_t set;
  sigemptyset(&set);
  sigaddset(&set, SIGCHLD);
  if (sigprocmask(SIG_BLOCK, &set, NULL) == -1) {
    perror("sigprocmask");
    exit(1);
  }

  if (configfile != NULL) {
    configfile_handler(configfile, &monitored, inotify_fd);
  }

  int sigfd = signalfd(-1, &set, 0);
  if (sigfd == -1) {
    perror("signalfd");
    exit(1);
  }

  struct pollfd arr[2];
  arr[0].fd = inotify_fd;
  arr[0].events = POLLIN;
  arr[0].revents = 0;
  arr[1].fd = sigfd;
  arr[1].events = POLLIN;
  arr[1].revents = 0;

  while (1) {
    // Check if shutdown was requested via signal
    if (shutdown_requested) {
      shutdown_process(inotify_fd);
    }

    int poll_res = poll(arr, 2, -1);

    if (poll_res == -1) {
      if (errno == EINTR) {
        // Interrupted by signal, check shutdown flag
        continue;
      }
      perror("poll");
      exit(2);
    } else {
      if (arr[0].revents & POLLIN) { // inotify event
        inotify_event_handler(inotify_fd);
      }
      if (arr[1].revents & POLLIN) { // SIGCHLD signal received
        struct signalfd_siginfo fdsi;
        read(sigfd, &fdsi, sizeof(struct signalfd_siginfo));
        int status;
        pid_t pid;
        while ((pid = waitpid(-1, &status, WNOHANG)) > 0)
          close_job(pid, status, 1);
      }
    }
  }
}