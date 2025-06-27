#include <bpf/libbpf.h>
#include <bpf/bpf.h>
#include <errno.h>
#include <string.h>
#include "../common/util.h"
#include "../common/defs.h"
#include "../interface/mcds.h"
#include "../interface/types.h"

#define BUFFER_SIZE 2048

int peer_list_fd = -1;
int iface_counter_fd = -1;

int main(int argc, char *argv[])
{
  int sockfd;

  if (argc < 2)
  {
    fprintf(stderr, "Usage: %s <config_file>\n", argv[0]);
    return EXIT_FAILURE;
  }

  peer_list_fd = create_bpf_hash_map("peer_list",
                                     sizeof(struct ip_ifindex),
                                     sizeof(__u64),
                                     MAX_ENTRIES,
                                     "/sys/fs/bpf/peer_list");

  iface_counter_fd = create_bpf_hash_map("iface_counter",
                                         sizeof(__u32),
                                         sizeof(__u32),
                                         512,
                                         "/sys/fs/bpf/iface_counter");

  if (peer_list_fd < 0)
  {
    fprintf(stderr, "Failed to create peer_list map: %s\n", strerror(errno));
    return EXIT_FAILURE;
  }

  if (iface_counter_fd < 0)
  {
    fprintf(stderr, "Failed to create iface_counter map: %s\n", strerror(errno));
    return EXIT_FAILURE;
  }

  const char *config_file = argv[1];
  const char *rp_group_addr = get_value_from_config(config_file, "RP_GROUP_ADDRESS");
  const char *ip_port = get_value_from_config(config_file, "IP_PORT");

  if (!rp_group_addr || !ip_port)
  {
    fprintf(stderr, "Failed to parse RP_GROUP_ADDRESS or IP_PORT from config\n");
    return EXIT_FAILURE;
  }

  printf("Config parsed successfully\nRP_GROUP_ADDRESS: %s\nIP_PORT: %s\n", rp_group_addr, ip_port);
  sockfd = socket(AF_INET6, SOCK_RAW, atoi(ip_port));
  if (sockfd < 0)
  {
    perror("Failed to create IPv6 raw socket");
    return EXIT_FAILURE;
  }

  while (1)
  {
    struct sockaddr_in6 src_addr = {};
    char src_ip[INET6_ADDRSTRLEN] = {};
    mcds_i msg = {};

    if (recv_mcds_message(sockfd, &msg, &src_addr, src_ip, sizeof(src_ip)) < 0)
    {
      continue;
    }

    printf("Received packet from [%s]: state=%d\n", src_ip, msg.state);

    if (msg.state == JOIN)
    {
      struct ip_ifindex key = {
          .ip = src_addr.sin6_addr,
          .ifindex = src_addr.sin6_scope_id};

      __u64 ts = (__u64)time(NULL);
      int ret = bpf_map_update_elem(peer_list_fd, &key, &ts, BPF_NOEXIST);
      if (ret < 0)
      {
        perror("bpf_map_update_elem");
      }

      printf("Added [%s] on ifindex %d\n", src_ip, key.ifindex);
    }
  }

  close(sockfd);
  return EXIT_SUCCESS;
}
