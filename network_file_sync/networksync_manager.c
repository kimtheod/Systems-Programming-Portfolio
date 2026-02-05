#define _GNU_SOURCE
#include <errno.h>
#include <linux/limits.h>
#include <netdb.h>      /* gethostbyname */
#include <netinet/in.h> /* internet sockets */
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>     /* exit */
#include <string.h>     /* strlen */
#include <sys/socket.h> /* sockets */
#include <sys/types.h>  /* sockets */
#include <unistd.h>     /* STDOUT_FILENO */
#include <unistd.h>
#define BUFFSIZE 256
#define CHUNK_SIZE 65536
#define Tostring(x) to_str(x)
#define to_str(s) #s
#define NFS_OUT_PRINT_AND_WAIT_CHAR -121
#define NFS_OUT_FINAL_CHAR -120

#include "buffer_struct.h"
#include "list.h"
#include "time_functions.h"

int port_number = -1;
int workers_limit = 5;
int buffer_size = -1;
int wait_on_empty_buffer = 1;
FILE *logfile_fp;
List monitored = NULL;

pthread_cond_t condvar_job_avail = PTHREAD_COND_INITIALIZER;
pthread_cond_t condvar_buffer_free = PTHREAD_COND_INITIALIZER;
pthread_mutex_t buffer_mutex = PTHREAD_MUTEX_INITIALIZER;

JobBuffer buf;

char wait_char = NFS_OUT_PRINT_AND_WAIT_CHAR;
char final_char = NFS_OUT_FINAL_CHAR;

pthread_t *tids;

void perror_exit(char *message);

/* Write() repeatedly until 'size' bytes are written */
int write_all(int fd, void *buff, size_t size) {
  int sent, n;
  for (sent = 0; sent < size; sent += n) {
    if ((n = write(fd, buff + sent, size - sent)) == -1)
      return -1; /* error */
  }
  return sent;
}

// Returns socket fd or -1 if it fails
int connect_socket(char *ip, int port) {
  struct sockaddr_in servadd;  /* The address of server */
  struct hostent *hp, hostbuf; /* to resolve server ip */
  int herr, res;
  int sock; /* socket */
  char error_buf[256];

  int buf_len = 1024;

  /* Step 1: Get a socket */
  if ((sock = socket(AF_INET, SOCK_STREAM, 0)) == -1)
    perror_exit("socket");

  /* Step 2: lookup server's address and connect there */
  // Use of thread safe gethostbyname_r
  char *buf = malloc(buf_len);
  while ((res = gethostbyname_r(ip, &hostbuf, buf, buf_len, &hp, &herr)) ==
         ERANGE) {
    buf_len *= 2;
    free(buf);
    buf = malloc(buf_len);
  }
  if (hp == NULL || res != 0) {
    printf("Could not connect at %s: %s\n", ip, hstrerror(herr));
    close(sock);
    return -1;
  }

  memcpy(&servadd.sin_addr, hp->h_addr_list[0], hp->h_length);
  servadd.sin_port = htons(port); /* set port number */
  servadd.sin_family = AF_INET;   /* set socket type */
  if (connect(sock, (struct sockaddr *)&servadd, sizeof(servadd)) != 0) {
    printf("Could not connect at %s:%d: %s\n", ip, port,
           strerror_r(errno, error_buf, 256));
    close(sock);
    return -1;
  }

  free(buf);
  return sock;
}

// Terminates the message command with newline and checks for errors
int write_to_socket(char *message, int sock) {
  if (write_all(sock, message, strlen(message)) == -1)
    perror_exit("write");
  if (write_all(sock, "\n", 1) == -1)
    perror_exit("write");
  return 0;
}

// Stores the string "dir/filename" in save_full_dir_in
void get_complete_path(char *dir, char *filename, char *save_full_dir_in) {
  strcpy(save_full_dir_in, dir);
  strcat(save_full_dir_in, "/");
  strcat(save_full_dir_in, filename);
}

void *worker_function(void *argp) {
  char *data_buf;
  while (1) {
    int err;
    sync_info_mem_store info;
    char *filename;

    // Takes a job from the buffer. If none exists, it blocks with the condvar
    int res =
        get_job(&condvar_job_avail, &condvar_buffer_free, &buffer_mutex,
                buffer_size, buf, &info, &filename, &wait_on_empty_buffer);

    // Not finding a job means that wait_on_empty_buffer=0 and that we want the
    // thread to terminate as soon as it finishes with the tasks
    if (res == 0) {
      pthread_exit((void *)0);
    }

    char full_filename_from[2 * PATH_MAX + 1] = {0};
    char full_filename_to[2 * PATH_MAX + 1] = {0};
    char date[26];

    char *from_ptr, *to_ptr;
    get_from_to(info, &from_ptr, &to_ptr);
    get_complete_path(from_ptr, filename, full_filename_from);
    get_complete_path(to_ptr, filename, full_filename_to);

    char *source_host = get_host(info, 0);
    int source_port = get_port(info, 0);
    int source_sock = connect_socket(source_host, source_port);

    char *target_host = get_host(info, 1);
    int target_port = get_port(info, 1);
    int target_sock = connect_socket(target_host, target_port);

    // Error in connecting sockets - ignoring the job
    if (source_sock == -1 || target_sock == -1) {
      close(source_sock == -1 ? target_sock : source_sock);
      free(filename);
      continue;
    }

    char list_commnand[2 * PATH_MAX + 5];

    // Activation of the source client to start sending
    strcpy(list_commnand, "PULL ");
    strcat(list_commnand, full_filename_from);
    write_to_socket(list_commnand, source_sock);

    // Activation of the target client to open the file and start receiving
    strcpy(list_commnand, "PUSH ");
    strcat(list_commnand, full_filename_to);
    strcat(list_commnand, " -1");
    write_to_socket(list_commnand, target_sock);

    int read_size;
    int error = 0;

    // Max int size = 10
    char received_size_info[11] = {0};

    unsigned long long data_copied = 0;

    // As long as there are data to read in the source socket (I always read the
    // beginning of each command)
    while ((read_size = read(source_sock, received_size_info, 1)) > 0) {
      int i = read_size;

      // Read until the space separating the chunk size from the data
      while (received_size_info[i - 1] != ' ') {
        i += read(source_sock, received_size_info + i, 1);
      }
      received_size_info[i] = '\0';
      int chunk_size = atoi(received_size_info);

      int total_read = 0;

      if (chunk_size == 0) {
        // Normally this should never be received (due to the way the client is
        // written)
        break;
      } else if (chunk_size == -1) {
        data_buf = malloc(256);
        // There was an error. End of sending data to target, update of logs
        while ((read_size = read(source_sock, data_buf + total_read,
                                 256 - total_read)) > 0) {
          total_read += read_size;

          // Read until the newline signaling the end of the error message
          if (data_buf[total_read - 1] == '\n')
            break;
        }

        // Replacement of newline with null byte, for terminating the error
        // string
        data_buf[total_read - 1] = '\0';
        get_str_time(NULL, date);
        fprintf(
            logfile_fp,
            "[%s] [%s@%s:%d] [%s@%s:%d] [%lu] [PULL] [ERROR] [File: %s - %s]\n",
            date, full_filename_from, source_host, source_port,
            full_filename_to, target_host, target_port, pthread_self(),
            filename, data_buf);
        fflush(logfile_fp);

        free(data_buf);

        error = 1;
        break;
      }

      data_buf = malloc(chunk_size);
      // Read up to the chunk size
      while ((read_size = read(source_sock, data_buf + total_read,
                               chunk_size - total_read)) > 0) {
        total_read += read_size;
      }

      if (total_read < chunk_size) {
        // Socket closed before I read all data - transfer error?
        fprintf(logfile_fp,
                "[%s] [%s@%s:%d] [%s@%s:%d] [%lu] [PULL] [ERROR] [File: %s - "
                "Not enough data received]\n",
                date, full_filename_from, source_host, source_port,
                full_filename_to, target_host, target_port, pthread_self(),
                filename);
        fflush(logfile_fp);
        error = 1;
        break;
      }

      data_copied += chunk_size;

      // Push of data to the target client
      strcpy(list_commnand, "PUSH ");
      strcat(list_commnand, full_filename_to);
      strcat(list_commnand, " ");
      strcat(list_commnand, received_size_info);
      write_all(target_sock, list_commnand, strlen(list_commnand));
      write_all(target_sock, data_buf, chunk_size);

      free(data_buf);
    }

    if (error == 0) {
      get_str_time(NULL, date);
      fprintf(logfile_fp,
              "[%s] [%s@%s:%d] [%s@%s:%d] [%lu] [PULL] [SUCCESS] [%llu bytes "
              "pulled]\n",
              date, full_filename_from, source_host, source_port,
              full_filename_to, target_host, target_port, pthread_self(),
              data_copied);
    }

    // Signaling end of file for the target client
    strcpy(list_commnand, "PUSH ");
    strcat(list_commnand, full_filename_to);
    strcat(list_commnand, " 0 ");
    int write_res =
        write_all(target_sock, list_commnand, strlen(list_commnand));

    if (error == 0) {
      get_str_time(NULL, date);
      // If write_res==-1 (write failure) possibly the socket closed before data
      // copying completed. So, an error will appear
      if (write_res != -1)
        fprintf(logfile_fp,
                "[%s] [%s@%s:%d] [%s@%s:%d] [%lu] [PUSH] [SUCCESS] [%llu bytes "
                "pushed]\n",
                date, full_filename_from, source_host, source_port,
                full_filename_to, target_host, target_port, pthread_self(),
                data_copied);
      else {
        char error_buf[256];

        fprintf(
            logfile_fp,
            "[%s] [%s@%s:%d] [%s@%s:%d] [%lu] [PUSH] [ERROR] [File %s: %s]\n",
            date, full_filename_from, source_host, source_port,
            full_filename_to, target_host, target_port, pthread_self(),
            filename, strerror_r(errno, error_buf, 256));
      }
      fflush(logfile_fp);
    }

    free(filename);
    close(source_sock);
    close(target_sock);
  }
}

void add_command(char *source_host, char *target_host, int source_port,
                 int target_port, char *source, char *target, int print_to,
                 char *friendly_from, char *friendly_to) {
  char date[26];

  // Search if there is a folder with same data in monitored elements
  // Helps for checking in the buffer later
  sync_info_mem_store tmp;
  tmp = search_item(monitored, friendly_from, friendly_to);
  if (tmp == NULL) {
    tmp = new_monitor(source_host, target_host, source_port, target_port,
                      source, target, 0);
    monitored = add_item(monitored, tmp);
  }

  int source_sock = connect_socket(source_host, source_port);

  if (source_sock == -1) {
    if (print_to != -1)
      write(print_to, &final_char, 1);
    return;
  }
  char list_commnand[PATH_MAX + 5];

  // Sending LIST command to client
  strcpy(list_commnand, "LIST ");
  strcat(list_commnand, source);
  write_to_socket(list_commnand, source_sock);
  int i = 0;
  char files_buffer[PATH_MAX] = {0};

  // As long as there are data to read from the socket
  while (1) {
    if (read(source_sock, files_buffer + i, 1) <= 0) {
      break;
    }
    if (files_buffer[0] == '.') {
      // If the entry starts with a dot, then it signals the end of the file
      // list
      break;
    }

    if (files_buffer[i] == '\n') {
      // Signals the end of our entry. Send to buffer and continue with the next
      // element

      // Replacement of newline with null byte
      files_buffer[i] = '\0';

      char *myfile = malloc(strlen(files_buffer) + 1);
      strcpy(myfile, files_buffer);
      if (is_in_buffer(myfile, tmp, buffer_size, buf, &buffer_mutex)) {
        // Already exists in the jobs buffer, rejection of the specific file
        get_str_time(NULL, date);
        if (print_to != -1) {
          dprintf(print_to, "[%s] Already in queue: %s/%s@%s:%d\n", date,
                  source, myfile, source_host, source_port);
          write(print_to, &wait_char, 1);
        } else {
          print_log_time();
          printf("Already in queue: %s/%s@%s:%d\n", source, myfile, source_host,
                 source_port);
        }
        i = 0;
        free(myfile);
        continue;
      }

      add_job(tmp, myfile, &condvar_job_avail, &condvar_buffer_free,
              &buffer_mutex, buffer_size, buf);

      // It will be incremented by 1 at the end, so it points again to the
      // beginning of files_buffer for the next file
      i = -1;

      get_str_time(NULL, date);
      fprintf(logfile_fp, "[%s] Added file: %s/%s@%s:%d -> %s/%s@%s:%d\n", date,
              source, files_buffer, source_host, source_port, target,
              files_buffer, target_host, target_port);
      fflush(logfile_fp);
      if (print_to != -1) {
        dprintf(print_to, "[%s] Added file: %s/%s@%s:%d -> %s/%s@%s:%d\n", date,
                source, files_buffer, source_host, source_port, target,
                files_buffer, target_host, target_port);
        write(print_to, &wait_char, 1);
      } else {
        print_log_time();
        printf("Added file: %s/%s@%s:%d -> %s/%s@%s:%d\n", source, files_buffer,
               source_host, source_port, target, files_buffer, target_host,
               target_port);
      }
    }
    i++;
  }

  // Informing networksync_console that we finished with the add process, it can send
  // the next command
  if (print_to != -1) {
    write(print_to, &final_char, 1);
  }
  close(source_sock);
}

// Receives strings from and to in format dir@host:port
// Parses each component of the strings and sends it to add_command
void decipher_and_add(char *from, char *to, int print_to) {
  char from_path[PATH_MAX] = {0};
  char from_addr[80] = {0};
  char to_path[PATH_MAX] = {0};
  char to_addr[80] = {0};
  int from_port, to_port;

  char *path_end = strstr(from, "@");
  if (path_end == NULL)
    // Bad format
    return;
  int path_len = path_end - from;
  strncpy(from_path, from, path_len);
  char *next = from + path_len + 1;
  path_end = strstr(next, ":");
  int addr_len = path_end - next;
  strncpy(from_addr, next, addr_len);
  from_port = atoi(next + addr_len + 1);

  path_end = strstr(to, "@");
  path_len = path_end - to;
  strncpy(to_path, to, path_len);
  next = to + path_len + 1;
  path_end = strstr(next, ":");
  addr_len = path_end - next;
  strncpy(to_addr, next, addr_len);
  to_port = atoi(next + addr_len + 1);

  add_command(from_addr, to_addr, from_port, to_port, from_path, to_path,
              print_to, from, to);
}

// Adds (source, target) from configfile
int configfile_handler(const char *filename, List *monitored, int in_fd) {
  FILE *fp = fopen(filename, "r");

  if (fp == NULL) {
    perror("error opening configfile");
    exit(2);
  }

  char from_buffer[PATH_MAX + 1];
  char to_buffer[PATH_MAX + 1];

  while (fscanf(fp, "%" Tostring(PATH_MAX) "s %" Tostring(PATH_MAX) "s",
                from_buffer, to_buffer) == 2) {
    decipher_and_add(from_buffer, to_buffer, -1);
    fgetc(fp); // Catches the newline at the end of the line
  }

  fclose(fp);
  return 0;
}

int create_socket(int port) {
  struct sockaddr_in myaddr; /* build our address here */
  int c, lsock;

  /** create a TCP a socket **/
  if ((lsock = socket(AF_INET, SOCK_STREAM, 0)) < 0)
    perror_exit("socket");
  /** bind address to socket. **/
  myaddr.sin_addr.s_addr = htonl(INADDR_ANY);
  myaddr.sin_port = htons(port); /*port to bind socket*/
  myaddr.sin_family = AF_INET;   /* internet addr family */
  int reuse = 1;

  setsockopt(lsock, SOL_SOCKET, SO_REUSEADDR, (const char *)&reuse,
             sizeof(reuse));
  if (bind(lsock, (struct sockaddr *)&myaddr, sizeof(myaddr)))
    perror_exit("bind");
  /** listen for connections with Qsize=5 **/
  if (listen(lsock, 5) != 0)
    perror_exit("listen");

  return lsock;
}

// Cancellation of any job in the buffer with directory dir
void cancel_sync(int csock, char *dir) {
  char date[26];

  List stopped_at = monitored;
  sync_info_mem_store tmp;
  int found = 0;

  while ((tmp = search_item_dir(stopped_at, dir, NULL, &stopped_at)) != NULL) {
    // Check for each source that has this directory
    int res =
        cancel_jobs(tmp, buffer_size, buf, &buffer_mutex, &condvar_buffer_free);
    get_str_time(NULL, date);
    if (res == 1) {
      dprintf(csock, "[%s] Synchronization stopped for %s\n", date,
              get_friendly_from(tmp));
      fprintf(logfile_fp, "[%s] Synchronization stopped for %s\n", date,
              get_friendly_from(tmp));
      fflush(logfile_fp);
      found++;
    }
  }

  if (found == 0) {
    // No monitored directory with this name was found in the buffer
    get_str_time(NULL, date);
    dprintf(csock, "[%s] Directory not being synchronized: %s\n", date, dir);
  }
  write(csock, &final_char, 1);
}

void shutdown_process(int csock) {
  char date[26];
  // print_log_time();
  // printf("Shutting down manager...\n");
  get_str_time(NULL, date);
  dprintf(csock, "[%s] Shutting down manager...\n", date);
  write(csock, &wait_char, 1);

  // print_log_time();
  // printf("Waiting for all active workers to finish.\n");
  get_str_time(NULL, date);
  dprintf(csock, "[%s] Waiting for all active workers to finish.\n", date);
  write(csock, &wait_char, 1);

  // Setting to 0, the worker will not wait on the condvar if there is no job in
  // the buffer but will return immediately. Then, it will terminate
  wait_on_empty_buffer = 0;

  // Unblocking all workers that are possibly waiting for a job
  pthread_mutex_lock(&buffer_mutex);
  pthread_cond_broadcast(&condvar_job_avail);
  pthread_mutex_unlock(&buffer_mutex);

  // print_log_time();
  // printf("Processing remaining queued tasks.\n");
  get_str_time(NULL, date);
  dprintf(csock, "[%s] Processing remaining queued tasks.\n", date);
  write(csock, &wait_char, 1);

  int err;
  for (int i = 0; i < workers_limit; i++) {
    if ((err = pthread_join(*(tids + i), NULL))) {
      exit(1);
    }
  }

  destroy_list(monitored);
  free(tids);
  free(buf);
  fclose(logfile_fp);

  // print_log_time();
  // printf("Manager shutdown complete.\n");
  get_str_time(NULL, date);
  dprintf(csock, "[%s] Manager shutdown complete.\n", date);
  write(csock, &final_char, 1);

  exit(0);
}

int main(int argc, char *argv[]) {
  if (argc % 2 == 0) {
    fprintf(stderr,
            "Usage: %s -l <manager_logfile> -c <config_file> -n <worker_limit> "
            "-p <port_number> -b <buffer_size>.\n",
            argv[0]);
    exit(1);
  }

  char *logfile = NULL, *configfile = NULL;

  for (int i = 2; i < argc; i += 2) {
    if (strcmp(argv[i - 1], "-l") == 0) { // logfile path
      logfile = argv[i];
    } else if (strcmp(argv[i - 1], "-c") == 0) { // configfile path
      configfile = argv[i];
    } else if (strcmp(argv[i - 1], "-n") == 0) { // workers number
      workers_limit = atoi(argv[i]);
    } else if (strcmp(argv[i - 1], "-p") == 0) { // port number
      port_number = atoi(argv[i]);
    } else if (strcmp(argv[i - 1], "-b") == 0) { // buffer size
      buffer_size = atoi(argv[i]);
    }
  }

  if (workers_limit < 1)
    workers_limit = 5;

  if (logfile == NULL) {
    fprintf(stderr, "Path for logfile not given.\n");
    exit(1);
  }

  if (buffer_size <= 0) {
    fprintf(stderr, "Buffer size <= 0\n");
    exit(1);
  }

  logfile_fp = fopen(logfile, "w");

  if (logfile_fp == NULL) {
    perror("Can't open logfile");
    exit(2);
  }

  if (port_number == -1) {
    fprintf(stderr, "Port number not given.\n");
    exit(1);
  }

  buf = init_buffer(buffer_size);

  if ((tids = malloc(workers_limit * sizeof(pthread_t))) == NULL) {
    perror("malloc");
    exit(1);
  }
  int err;
  for (int i = 0; i < workers_limit; i++) {
    if ((err = pthread_create(tids + i, NULL, worker_function, (void *)NULL))) {
      exit(1);
    }
  }

  if (configfile != NULL)
    configfile_handler(configfile, &monitored, 0);

  int lsock = create_socket(port_number);
  char command_buffer[PATH_MAX + 9];
  char date[26];

  while (1) {
    // First loop: connection with networksync_console, so if it terminates networksync_manager
    // waits for the next connection
    int csock;
    if ((csock = accept(lsock, NULL, NULL)) < 0)
      perror_exit("accept");

    while (1) {
      // Second loop: accepts commands from networksync_console
      int i = 0;
      int res;
      while (1) {
        if ((res = read(csock, command_buffer + i, 1)) == -1)
          perror_exit("reading");
        // The socket closed and consequently networksync_console
        else if (res == 0)
          break;

        // Commands sent terminate with newline. So, I took the whole command
        if (command_buffer[i] == '\n' || i >= PATH_MAX + 9)
          break;
        i++;
      }
      if (res == 0) {
        // networksync_console closed, I will wait for the next connection
        break;
      }
      command_buffer[i] = '\0';

      if (!strncmp(command_buffer, "add", 3)) {
        // source starts 4 characters after ("add ")
        char *from_to_seperator = strstr(command_buffer + 4, " ");
        // target after the space
        *from_to_seperator = '\0';
        decipher_and_add(command_buffer + 4, from_to_seperator + 1, csock);
      } else if (!strncmp(command_buffer, "cancel", 6)) {
        // dirname after "cancel " (7 characters)
        cancel_sync(csock, command_buffer + 7);
      } else if (!strncmp(command_buffer, "shutdown", 8)) {
        shutdown_process(csock);
      } else {
        write(csock, &final_char, 1);
      }
    }
  }
}

void perror_exit(char *message) {
  perror(message);
  exit(EXIT_FAILURE);
}