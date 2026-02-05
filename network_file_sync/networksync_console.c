#include "time_functions.h"
#include <fcntl.h>
#include <netdb.h>      /* gethostbyname */
#include <netinet/in.h> /* internet sockets */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h> /* sockets */
#include <sys/types.h>  /* sockets */
#include <unistd.h>
#include <unistd.h> /* STDOUT_FILENO */
#define NFS_OUT_PRINT_AND_WAIT_CHAR -121
#define NFS_OUT_FINAL_CHAR -120

int connect_socket(char *ip, int port) {
  struct sockaddr_in servadd; /* The address of server */
  struct hostent *hp;         /* to resolve server ip */
  int sock, n_read;           /* socket and message length */

  /* Step 1: Get a socket */
  if ((sock = socket(AF_INET, SOCK_STREAM, 0)) == -1) {
    perror("socket");
    exit(1);
  }
  /* Step 2: lookup server's address and connect there */
  if ((hp = gethostbyname(ip)) == NULL) {
    herror("gethostbyname");
    exit(1);
  }
  memcpy(&servadd.sin_addr, hp->h_addr_list[0], hp->h_length);
  servadd.sin_port = htons(port); /* set port number */
  servadd.sin_family = AF_INET;   /* set socket type */
  if (connect(sock, (struct sockaddr *)&servadd, sizeof(servadd)) != 0) {
    perror("connect");
    exit(1);
  }
  return sock;
}

int main(int argc, char *argv[]) {
  if (argc != 7 || strcmp(argv[1], "-l")) {
    fprintf(stderr,
            "Usage: %s -l console_log_file -h <host_IP> -p <host_port>\n",
            argv[0]);
  }
  char *logfile, *ip;
  int port;

  for (int i = 2; i < argc; i += 2) {
    if (strcmp(argv[i - 1], "-l") == 0) { // logfile path
      logfile = argv[i];
    } else if (strcmp(argv[i - 1], "-h") == 0) { // host ip
      ip = argv[i];
    } else if (strcmp(argv[i - 1], "-p") == 0) { // port number
      port = atoi(argv[i]);
    }
  }

  FILE *console_log = fopen(argv[2], "w");

  if (console_log == NULL) {
    perror("fopen console_log_file");
    exit(1);
  }

  if (port <= 0) {
    fprintf(stderr, "Port must be positive.\n");
    exit(1);
  }

  int csock = connect_socket(ip, port);

  char command[650];
  char output[1000] = {0};

  // Loop reading from terminal
  while (1) {
    printf("> ");

    // Read until newline
    scanf("%[^\n]", command);
    int len = strlen(command);

    // The newline signals the end of the command in networksync_manager, as we send the
    // data to the pipe
    command[len] = '\n';
    command[len + 1] = '\0';

    char time_str[26];
    get_str_time(NULL, time_str);

    // Adding arrow to "add source -> target"
    if (!strncmp(command, "add", 3)) {
      char to_print[strlen(command) + 4];
      strcpy(to_print, command);

      char *target_source_space =
          strchr(command + 4, ' '); // Immediately after the space of "add "

      if (target_source_space == NULL) {
        // Wrong format in command (no target) - just write the command on the
        // log
        fprintf(console_log, "[%s] Command %s", time_str, command);
      } else {
        int source_len = target_source_space - command;
        strcpy(to_print + source_len, " -> ");

        strcat(to_print, target_source_space + 1);
        fprintf(console_log, "[%s] Command %s", time_str, to_print);
      }

    } else
      fprintf(console_log, "[%s] Command %s", time_str, command);

    // Reading the newline at the end of stdin
    getchar();

    int written = write(csock, command, len + 1);
    int l = 0;
    int last_code;

    while (read(csock, output + l, 1) && l < 1000) {
      // networksync_console puts a special value at the end of each pipe message
      // Until it reads one of these, it continues to read byte-byte
      if (output[l] == NFS_OUT_FINAL_CHAR ||
          output[l] == NFS_OUT_PRINT_AND_WAIT_CHAR) {
        // Special character value is stored in last_code
        last_code = output[l];

        // Replacing it with null byte
        output[l] = '\0';

        if (l == 0)
          // Bad input, since networksync_manager sent nothing, so I simply ignore
          break;
        printf("%s", output);
        fprintf(console_log, "%s", output);
        fflush(console_log);

        if (last_code == NFS_OUT_FINAL_CHAR) {
          // The action finished from the manager
          // networksync_console can accept the next input
          break;
        }
        // Reset buffer pointer to the beginning for the next message
        // (it will be incremented by 1 immediately after, so eventually it
        // becomes 0)
        l = -1;
      }
      l++;
    }
    // If command == shutdown, then networksync_console also terminates
    if (!strncmp(command, "shutdown", 8)) {
      fclose(console_log);
      exit(0);
    }
  }
}