#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/limits.h>
#include <netdb.h>      /* gethostbyname */
#include <netinet/in.h> /* internet sockets */
#include <stdio.h>
#include <stdlib.h>     /* exit */
#include <string.h>     /* strlen */
#include <sys/socket.h> /* sockets */
#include <sys/stat.h>
#include <sys/types.h> /* sockets */
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h> /* STDOUT_FILENO */
#define CHUNK_SIZE 65536

void perror_exit(char *msg);

/* Write() repeatedly until 'size' bytes are written */
int write_all(int fd, void *buff, size_t size) {
  int sent, n;
  for (sent = 0; sent < size; sent += n) {
    if ((n = write(fd, buff + sent, size - sent)) == -1)
      return -1; /* error */
  }
  return sent;
}

int create_socket(int port) {
  struct sockaddr_in myaddr; /* build our address here */
  int c, lsock;
  char dirname[BUFSIZ]; /* from client */
  char command[BUFSIZ]; /* for popen() */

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

// Receives the dir_name with a space at the beginning and sends the files to it
// on the socket
void send_dir_data(char *dir_name, int sock) {
  DIR *d;
  struct dirent *dir;

  // Convert /name to ./name to be a relative path
  dir_name[0] = '.';
  fflush(stdout);

  d = opendir(dir_name);
  if (d) {
    while ((dir = readdir(d)) != NULL) {
      if (dir->d_name[0] == '.')
        continue;
      fflush(stdout);
      write_all(sock, dir->d_name, strlen(dir->d_name));
      write_all(sock, "\n", 1);
    }
  }

  // The . indicates the end of the list
  write_all(sock, ".", 1);
  closedir(d);
}

// Writes the error in the requested format and sends it to the socket
void write_error(int csock) {
  char *error = strerror(errno);
  int write_size = write_all(csock, "-1 ", 3);
  write_size = write_all(csock, error, strlen(error));
  write_size = write_all(csock, "\n", 1);
  shutdown(csock, SHUT_RDWR);
  exit(1);
}

// Send the file with path from to the socket. The from has a space at the
// beginning
void send_file(char *from, int csock) {
  char file_read[CHUNK_SIZE];
  char num_buffer[11];

  // Convert /name to ./name to be a relative path
  from[0] = '.';
  int fd = open(from, O_RDONLY);
  int write_size;
  if (fd < 0) {
    write_error(csock);
  }
  uint32_t read_size;

  // Reading by CHUNK_SIZE and sending accordingly to the socket
  while ((read_size = read(fd, file_read, CHUNK_SIZE)) > 0) {
    snprintf(num_buffer, 10, "%d", read_size);
    write_size = write_all(csock, num_buffer, strlen(num_buffer));
    write_size += write_all(csock, " ", 1);
    write_size += write_all(csock, file_read, read_size);
  }

  close(fd);
  if (read_size < 0) {
    write_error(csock);
  }
}

// Input is command of format "filename chunk_size data"
// A null byte is placed in command to represent the target path
// In chunk, data, the chunk_size and the pointer to the data characters are
// stored.
void decipher_args(char *command, int *chunk, char **data) {
  char *end = strstr(command, " ");
  *end = '\0';
  char *chunk_size_str = end + 1;
  // At the end of chunk_size we expect a space
  end = strstr(chunk_size_str, " ");
  *chunk = atoi(chunk_size_str);

  // After the chunk space, the data
  *data = end + 1;
}

// Receiving file. 'to' is the entire command (without PUSH)
// Since it is the first reception, it is expected that in 'to' the chunksize=-1
void get_file(char *to, int csock) {
  char file_read[CHUNK_SIZE];
  int chunk_size;
  char *data;

  // Convert /name to ./name to be a relative path
  to[0] = '.';

  decipher_args(to, &chunk_size, &data);

  if (chunk_size != -1) {
    // Should not happen, error
    exit(1);
  }

  // Opening the file to write
  int fd = creat(to, 0777);
  int read_size;

  // TOGETHER with the space at the beginning
  int filename_len = strlen(to);
  char command_data[18 + filename_len];

  // First I read "PUSH filename "
  while ((read_size = read(csock, command_data, 5 + filename_len)) > 0) {
    int i = read_size;

    // Read until the space separating number and data
    do {
      i += read(csock, command_data + i, 1);
    } while (command_data[i - 1] != ' ' || i <= 5 + filename_len);
    int chunk_size = atoi(command_data + 5 + filename_len);

    if (chunk_size == 0) {
      // Data finished
      break;
    }

    int total_read = 0;
    // Reading data
    while ((read_size = read(csock, file_read + total_read,
                             chunk_size - total_read)) > 0) {
      int res = write_all(fd, file_read + total_read, read_size);
      if (res == -1) {
        // Error in writing
        exit(1);
      }
      total_read += read_size;
    }
  }

  close(fd);
}

int main(int argc, char *argv[]) {
  int csock;

  if (argc != 3) {
    printf("Usage: %s -p [port number]", argv[0]);
    exit(1);
  }
  int port_num = atoi(argv[2]);

  int lsock = create_socket(port_num);
  while (1) {
    // Reap any zombie processes
    while (waitpid(-1, NULL, WNOHANG) > 0)
      ;
    char command_buffer[2 * FILENAME_MAX + 6] = {0};
    if ((csock = accept(lsock, NULL, NULL)) < 0)
      perror_exit("accept");
    int i = 0;
    int res_read;

    // Reading the command from the manager
    while (1) {
      if ((res_read = read(csock, command_buffer + i, 1)) == -1)
        perror_exit("reading");
      if (res_read == 0)
        break;

      // Separation of commands with newline
      if (command_buffer[i] == '\n')
        break;
      i++;
    }
    if (res_read == 0)
      // The command was not sent completely, ignoring it
      continue;

    // Replacing newline at the end of the command with null byte
    command_buffer[i] = '\0';
    int res = fork();

    // The child will execute the required process
    if (res == 0) {
      if (!strncmp(command_buffer, "LIST", 4)) {
        send_dir_data(command_buffer + 4, csock);
      } else if (!strncmp(command_buffer, "PULL", 4)) {
        send_file(command_buffer + 4, csock);
      } else if (!strncmp(command_buffer, "PUSH", 4)) {
        get_file(command_buffer + 4, csock);
      }
      shutdown(csock, SHUT_RDWR);
      exit(0);
    } else {
      // Close the parent socket fd
      close(csock);
    }
  }
}

void perror_exit(char *message) {
  perror(message);
  exit(EXIT_FAILURE);
}
