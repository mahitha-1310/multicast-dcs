#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <string.h>
#include <netinet/in.h>
#include <netinet/ip6.h>
#include <fcntl.h>
#include <sys/select.h>
#include "../common/util.h"
#include "../interface/mcds.h"
#include "../interface/types.h"

#define BUFFER_SIZE 256

int is_ipv6(const char *ip_str)
{
  return strchr(ip_str, ':') != NULL;
}

int main(int argc, char *argv[])
{
  int sockfd;

  if (argc < 2)
  {
    fprintf(stderr, "Usage: %s <config_file>\n", argv[0]);
    return EXIT_FAILURE;
  }

  const char *config_file = argv[1];
  const char *rp_addr = get_value_from_config(config_file, "RP_ADDRESS");
  const char *rp_group_addr = get_value_from_config(config_file, "RP_GROUP_ADDRESS");
  const char *ip_port = get_value_from_config(config_file, "IP_PORT");

  if (!rp_addr || !rp_group_addr || !ip_port)
  {
    fprintf(stderr, "Failed to parse RP_ADDRESS, RP_GROUP_ADDRESS or IP_PORT from config\n");
    return EXIT_FAILURE;
  }

  printf("Config parsed successfully\nRP_ADDRESS: %s\nRP_GROUP_ADDRESS: %s\nIP_PORT: %s\n", rp_addr, rp_group_addr, ip_port);
  sockfd = socket(AF_INET6, SOCK_RAW, atoi(ip_port));
  if (sockfd < 0)
  {
    perror("Failed to create IPv6 raw socket");
    return EXIT_FAILURE;
  }

  struct sockaddr_in6 dest = {0};
  dest.sin6_family = AF_INET6;
  int ret = inet_pton(AF_INET6, rp_addr, &dest.sin6_addr) != 1;
  if (ret != 1)
  {
    if (ret == 0)
      fprintf(stderr, "Invalid IPv6 address format: %s\n", rp_addr);
    else
      perror("inet_pton IPv6");
    close(sockfd);
    return EXIT_FAILURE;
  }

  int stdin_flags = fcntl(STDIN_FILENO, F_GETFL, 0);
  fcntl(STDIN_FILENO, F_SETFL, stdin_flags | O_NONBLOCK);

  printf("Press any key to send, 'q' to quit.\n");

  while (1)
  {
    fd_set readfds;
    FD_ZERO(&readfds);
    FD_SET(STDIN_FILENO, &readfds);
    FD_SET(sockfd, &readfds);

    int maxfd = sockfd > STDIN_FILENO ? sockfd : STDIN_FILENO;

    int ret = select(maxfd + 1, &readfds, NULL, NULL, NULL);
    if (ret < 0)
    {
      perror("select");
      break;
    }

    if (FD_ISSET(STDIN_FILENO, &readfds))
    {
      char c;
      if (read(STDIN_FILENO, &c, 1) > 0)
      {
        if (c == 'q')
        {
          printf("Quitting...\n");
          break;
        }
        else
        {
          send_mcds_message(sockfd, &dest, JOIN, rp_addr);
        }
      }
    }

    if (FD_ISSET(sockfd, &readfds))
    {
      struct sockaddr_in6 src_addr = {};
      char src_ip[INET6_ADDRSTRLEN];
      mcds_i msg;

      if (recv_mcds_message(sockfd, &msg, &src_addr, src_ip, sizeof(src_ip)) == 0)
      {
        printf("Received packet from [%s]: state=%d\n", src_ip, msg.state);
      }
    }
  }

  close(sockfd);
  return EXIT_SUCCESS;
}
