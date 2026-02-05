#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define READ_BUFFER_SIZE 1024

int done = 0, skipped = 0, buffer_size = 1;
int op;
char *filename;

// Returns string with the whole path folder+filename
// Adds / at the end of the folder if it doesn't exist
char *whole_path(char *folder, char *filename) {
  char *new = malloc(strlen(folder) + strlen(filename) + 2);
  strcpy(new, folder);
  int len = strlen(folder);
  if (new[len - 1] != '/') {
    new[len] = '/';
    new[len + 1] = '\0';
  }

  strcat(new, filename);
  return new;
}

// Returns the error message as it appears in EXEC_REPORT
// (i.e. file: error)
char *create_error_msg(char *file, char *error) {
  char *error_message = malloc(strlen(file) + strlen(error) + 3);
  strcpy(error_message, file);
  strcat(error_message, ": ");
  strcat(error_message, error);

  return error_message;
}

// Prints the report with the errors contained in the buffer and exits
void print_report(char **buffer) {
  printf("EXEC_REPORT_START\n");
  printf("STATUS: ");

  // ERROR: all copies failed
  if (skipped > 0 && done == 0)
    printf("ERROR\n");
  // PARTIAL: some copies failed
  else if (skipped > 0)
    printf("PARTIAL\n");
  // SUCCESS: all copies succeeded
  else
    printf("SUCCESS\n");

  // Copying only one file, so in DETAILS I simply write the filename
  // (I know the status from above)
  if (done + skipped == 1 && op != 0)
    printf("DETAILS: File: %s\n", filename);
  // If there was an error then I also print the "x skipped" part
  else if (skipped > 0)
    printf("DETAILS: %d files copied, %d skipped\n", done, skipped);
  // If there was no error then I print "x files copied" only
  else
    printf("DETAILS: %d files copied\n", done);

  if (skipped) {
    // There are errors that I must print
    printf("ERRORS\n");
    int errors_written = skipped < buffer_size ? skipped : buffer_size;
    for (int i = 0; i < errors_written; i++) {
      printf("- File %s\n", buffer[i]);
      free(buffer[i]);
    }
  }
  free(buffer);
  printf("EXEC_REPORT_END\n");

  // Exit code is the operation with which I called the worker
  exit(op);
}

// Add error for the file to the buffer. If exit_immediately, I immediately
// print the EXEC_REPORT and exit
void add_error(char **buffer, char *filename, int exit_immediately) {
  // If buffer size cannot hold other errors, then previous realloc failed. I
  // don't write the error So, I write only if buffer_size allows
  if (buffer_size > skipped) {
    char *error = strerror(errno);

    // Places the current error in the next position (skipped) of the buffer
    // array
    *(buffer + skipped) = create_error_msg(filename, error);
  }

  skipped++;
  if (exit_immediately)
    print_report(buffer);
}

// File copy based on arguments.
void copy_file(char *src, char *target, char *filename, char **error_buffer,
               int terminate_on_error) {
  char *init = whole_path(src, filename);
  char *final = whole_path(target, filename);
  char data_buf[READ_BUFFER_SIZE];
  int read_size;

  // Opening source file
  int from_fd = open(init, O_RDONLY);
  if (from_fd == -1) {
    free(init);
    free(final);
    add_error(error_buffer, filename, terminate_on_error);
    return;
  }

  // Opening target file. If it doesn't exist, it is created, otherwise it just
  // opens.
  struct stat file_stat;
  stat(init, &file_stat);
  int to_fd = creat(final, file_stat.st_mode);
  if (to_fd == -1) {
    printf("%s\n", final);
    free(init);
    free(final);
    add_error(error_buffer, filename, terminate_on_error);
    return;
  }

  if (op == 1) { // ADDED, so I simply create the file
    done++;
    close(to_fd);
    return;
  }

  // Locking the target file, so that two workers don't write simultaneously
  // (case of consecutive MODIFIED for example)
  struct flock lock;
  lock.l_type = F_WRLCK;
  lock.l_start = 0;
  lock.l_whence = SEEK_SET;
  lock.l_len = 0;
  if (fcntl(to_fd, F_SETLKW, &lock) == -1) {
    free(init);
    free(final);
    add_error(error_buffer, filename, terminate_on_error);
    return;
  }

  lock.l_type = F_UNLCK;

  // Copy byte - byte
  while ((read_size = read(from_fd, &data_buf, READ_BUFFER_SIZE)) > 0) {
    int write_size = write(to_fd, &data_buf, read_size);
    if (write_size != read_size) {
      fcntl(to_fd, F_SETLK, &lock);
      free(init);
      free(final);
      add_error(error_buffer, filename, terminate_on_error);
      return;
    }
  }
  if (read_size == -1) {
    fcntl(to_fd, F_SETLK, &lock);
    free(init);
    free(final);
    add_error(error_buffer, filename, terminate_on_error);
    return;
  }
  // Unlocking target file
  fcntl(to_fd, F_SETLK, &lock);

  close(from_fd);
  close(to_fd);

  free(init);
  free(final);
  done++;
}

int main(int argc, char *argv[]) {
  if (argc != 5) {
    fprintf(stderr,
            "Usage: %s [source_directory] [target_directory] [filename] "
            "[operation]\n",
            argv[0]);
    exit(1);
  }

  char *src = argv[1];
  char *target = argv[2];
  filename = argv[3];

  switch (argv[4][0]) // operation selector
  {
  case 'F': // FULL
    op = 0;
    break;
  case 'A': // ADDED
    op = 1;
    break;
  case 'M': // MODIFIED
    op = 2;
    break;
  case 'D': // DELETED
    op = 3;
    break;
  default:
    fprintf(stderr, "Operation not recognized.\n");
    exit(-1);
  }

  char **buffer;
  if (op == 0) { // FULL
    // Buffer initialization for errors. Initial size 16.
    buffer_size = 16;
    buffer = malloc(sizeof(char *) * buffer_size);

    // Opening source directory, to find its files and copy them
    DIR *dir_ptr = opendir(src);
    if (dir_ptr == NULL) {
      fprintf(stderr, "Source folder not found.\n");
      exit(-1);
    }
    struct dirent *entry;

    while ((entry = readdir(dir_ptr)) != NULL) {
      if (skipped == buffer_size) {
        // error buffer full, I double it.
        char **buffer_new = realloc(buffer, sizeof(char *) * buffer_size * 2);

        // If realloc fails, I simply don't put other errors in the buffer
        // subsequently. Otherwise, I update the elements
        if (buffer_new != NULL) {
          buffer = buffer_new;
          buffer_size *= 2;
        }
      }
      // If it is indeed a file (and not entries . or ..), I copy it
      if (strcmp(".", entry->d_name) && strcmp("..", entry->d_name))
        copy_file(src, target, entry->d_name, buffer, 0);
    }
    closedir(dir_ptr);

  } else if (op == 1 || op == 2) {
    // ADDED or MODIFIED performs the same operation
    buffer = malloc(sizeof(char *));
    copy_file(src, target, filename, buffer, 1);

  } else {
    // DELETED, I do unlink
    buffer = malloc(sizeof(char *));
    char *final = whole_path(target, filename);

    int res = unlink(final);
    if (res == -1) {
      add_error(buffer, filename, 1);
    }
    done++;
  }

  print_report(buffer);
}