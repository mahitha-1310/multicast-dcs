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
#include "../common/network.h"
#include "../common/constants.h"
#include "mdcs.h"
#include "../interface/types.h"

int main(int argc, char *argv[])
{
  int sockfd;
  int joined = 0;
  int join_requested = 0;

  if (argc < 2)
  {
    fprintf(stderr, "Usage: %s <config_file>\n", argv[0]);
    return EXIT_FAILURE;
  }

  const char *config_file = argv[1];
  const char *rp_addr = get_value_from_config(config_file, "RP_ADDRESS");
  const char *rp_group_addr = get_value_from_config(config_file, "RP_GROUP_ADDRESS");
  const char *peer_addr = get_value_from_config(config_file, "PEER_ADDRESS");

  if (!rp_addr || !rp_group_addr)
  {
    fprintf(stderr, "Failed to parse RP_ADDRESS or RP_GROUP_ADDRESS from config\n");
    return EXIT_FAILURE;
  }

  printf("Config parsed successfully\nRP_ADDRESS: %s\nRP_GROUP_ADDRESS: %s\nIP_PORT: %d\n", rp_addr, rp_group_addr, IP_PORT);
  sockfd = create_ipv6_raw_socket_client(IP_PORT, rp_group_addr);
  if (sockfd < 0)
  {
    return EXIT_FAILURE;
  }

  if (peer_addr)
  {
    if (bind_ipv6_raw_socket(sockfd, peer_addr) < 0)
    {
      close(sockfd);
      return EXIT_FAILURE;
    }
    printf("PEER_ADDRESS: %s\n", peer_addr);
  }
  else
  {
    printf("PEER_ADDRESS not set. Multiple local peers may share identity.\n");
  }

  struct sockaddr_in6 dest = {0};
  if (parse_ipv6_address(rp_addr, &dest) < 0)
  {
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
        else if (c == 'j')
        {
          join_requested = 1;
          send_mcds_message(sockfd, &dest, JOIN, rp_addr, 1);
        }
        else if (c == 'l')
        {
          joined = 0;
          join_requested = 0;
          send_mcds_message(sockfd, &dest, LEAVE, rp_addr, 1);
        }
        else if (c == 'k')
        {
          send_mcds_message(sockfd, &dest, KEEP_ALIVE_ACK, rp_addr, 1);
        }
        else
        {
          if (!joined)
          {
            printf("Not joined yet. Press 'j' first.\n");
          }
          else
          {
            unsigned char payload[1];
            payload[0] = (unsigned char)c;
            send_data_plane_message(sockfd, &dest, payload, sizeof(payload), rp_addr, 1);
          }
        }
      }
    }

    if (FD_ISSET(sockfd, &readfds))
    {
      struct sockaddr_in6 src_addr = {};
      char src_ip[INET6_ADDRSTRLEN];
      mcds_i *msg = NULL;

      if (recv_mcds_message(sockfd, &msg, &src_addr, src_ip, sizeof(src_ip), 0) > 0)
      {
        if (strcmp(src_ip, rp_addr) != 0)
        {
          continue;
        }

        if (msg->state >= JOIN && msg->state <= ERROR)
        {
          if (msg->state == JOIN_ACK)
          {
            if (join_requested)
            {
              joined = 1;
              join_requested = 0;
              printf("JOIN_ACK received from RP. Peer is now joined.\n");
            }
            else
            {
              printf("Ignoring unsolicited JOIN_ACK.\n");
            }
          }
          else if (msg->state == JOIN || msg->state == KEEP_ALIVE)
          {
            // Ignore ambient control traffic not meant for this peer instance.
            continue;
          }
          else if (msg->state == LEAVE_ACK)
          {
            joined = 0;
            printf("LEAVE_ACK received from RP. Peer is now left.\n");
          }
          else
          {
            printf("Control packet from RP: state=%d\n", msg->state);
          }
        }
        else
        {
          printf("Data packet from RP: %u bytes\n", msg->data_length);
        }
      }
    }
  }

  close(sockfd);
  return EXIT_SUCCESS;
}
