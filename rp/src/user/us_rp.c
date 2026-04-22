#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <errno.h>
#include <unistd.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <pthread.h>
#include <linux/bpf.h>
#include <bpf/bpf.h>
#include <bpf/libbpf.h>
#include <sys/select.h>
#include <sys/time.h>
#include "../common/util.h"
#include "../common/network.h"
#include "../common/constants.h"
#include "../interface/mdcs.h"
#include "../interface/types.h"
#include "../common/mdcs.h"

static int global_sockfd = -1;
static pthread_mutex_t peer_mutex = PTHREAD_MUTEX_INITIALIZER;

static int peer_list_fd = -1;
static int interface_counter_fd = -1;
static int multicast_addr_fd = -1;
static int upstream_iface_fd = -1;

// RP mesh variables
static struct sockaddr_in6 rpa_addr = {0};
static uint32_t upstream_interface = 0;
static int joined_mesh = 0;

static int set_multicast_address(const char *multicast_addr_str)
{
  struct sockaddr_in6 multicast_addr = {0};
  if (parse_ipv6_address(multicast_addr_str, &multicast_addr) < 0)
  {
    printf("Failed to parse multicast address: %s\n", multicast_addr_str);
    return -1;
  }

  __u32 key = 0;
  if (bpf_map_update_elem(multicast_addr_fd, &key, &multicast_addr.sin6_addr, BPF_ANY) < 0)
  {
    printf("Failed to update multicast address in BPF map\n");
    return -1;
  }

  printf("Multicast address %s stored in BPF map\n", multicast_addr_str);
  return 0;
}

int main(int argc, char *argv[])
{
  if (argc < 2)
  {
    fprintf(stderr, "Usage: %s <config_file>\n", argv[0]);
    return EXIT_FAILURE;
  }

  const char *config_file = argv[1];
  const char *rp_address = get_value_from_config(config_file, "RP_ADDRESS");
  const char *rp_group_addr = get_value_from_config(config_file, "RP_GROUP_ADDRESS");
  const char *rpa_address = get_value_from_config(config_file, "RPA_ADDRESS");
  const char *mesh_address = get_value_from_config(config_file, "MESH_ADDRESS");

  if (!rp_address || !rp_group_addr)
  {
    fprintf(stderr, "Failed to parse RP_ADDRESS or RP_GROUP_ADDRESS from config\n");
    return EXIT_FAILURE;
  }

  printf("Config parsed successfully\nRP_ADDRESS: %s\nRP_GROUP_ADDRESS: %s\n", rp_address, rp_group_addr);

  if (rpa_address && mesh_address)
  {
    printf("RPA_ADDRESS: %s\nMESH_ADDRESS: %s\n", rpa_address, mesh_address);
    if (parse_ipv6_address(rpa_address, &rpa_addr) < 0)
    {
      fprintf(stderr, "Failed to parse RPA_ADDRESS\n");
      return EXIT_FAILURE;
    }
  }
  else
  {
    printf("No RPA configured - operating in standalone mode\n");
  }

  if (set_multicast_address(rp_group_addr) < 0)
  {
    return EXIT_FAILURE;
  }

  printf("IP_PORT: %d\n", IP_PORT);

  global_sockfd = create_ipv6_raw_socket_bound(IP_PORT, rp_address);
  if (global_sockfd < 0)
  {
    return EXIT_FAILURE;
  }

  keepalive_bpf_args_t keepalive_args = {
      .group_addr = rp_group_addr,
      .global_sockfd = &global_sockfd,
      .counter_map_fd = &interface_counter_fd,
      .mutex = &peer_mutex,
      .participant_name = "peer",
      .interval = KEEP_ALIVE_INTERVAL,
      .keep_alive = KEEP_ALIVE};

  pthread_t keepalive_tid;
  if (pthread_create(&keepalive_tid, NULL, keepalive_bpf_thread, &keepalive_args) != 0)
  {
    fprintf(stderr, "Failed to create keep-alive thread\n");
    close(global_sockfd);
    return EXIT_FAILURE;
  }

  printf("BPF keep-alive thread started to %s\n", rp_group_addr);

  gc_bpf_config_t gc_config = {
      .peer_map_fd = &peer_list_fd,
      .counter_map_fd = &interface_counter_fd,
      .mutex = &peer_mutex,
      .treshold = GC_THRESHOLD_PEERS,
      .interval = GC_INTERVAL,
      .participant_type = "peer"};

  pthread_t gc_tid;
  if (start_bpf_garbage_collector(&gc_tid, &gc_config) != 0)
  {
    fprintf(stderr, "Failed to create BPF garbage collection thread\n");
    close(global_sockfd);
    return EXIT_FAILURE;
  }

  printf("BPF garbage collection thread started (interval: %d seconds, threshold: %d seconds)\n",
         GC_INTERVAL, GC_THRESHOLD_PEERS);
  printf("RP daemon started - BPF maps pinned and threads running\n");

  if (rpa_address && mesh_address)
  {
    printf("Sending MESH_JOIN to RPA at %s...\n", rpa_address);
    if (send_mcds_message(global_sockfd, &rpa_addr, MESH_JOIN, rpa_address, 1) < 0)
    {
      fprintf(stderr, "Failed to send MESH_JOIN to RPA\n");
    }

    while (!joined_mesh)
    {
      struct sockaddr_in6 src_addr = {};
      char src_ip[INET6_ADDRSTRLEN] = {};
      mcds_i *msg = NULL;

      if (recv_mcds_message(global_sockfd, &msg, &src_addr, src_ip, sizeof(src_ip), 1) == 0)
      {
        if (msg->state == MESH_JOIN_ACK)
        {
          upstream_interface = src_addr.sin6_scope_id;
          printf("MESH_JOIN_ACK received from RPA on interface %u - joining MESH_ADDRESS\n", upstream_interface);

          struct ipv6_mreq mreq = {};
          if (inet_pton(AF_INET6, mesh_address, &mreq.ipv6mr_multiaddr) > 0)
          {
            mreq.ipv6mr_interface = upstream_interface;
            if (setsockopt(global_sockfd, IPPROTO_IPV6, IPV6_ADD_MEMBERSHIP, &mreq, sizeof(mreq)) < 0)
            {
              perror("Failed to join MESH_ADDRESS");
              joined_mesh = 0;
            }
            else
            {
              joined_mesh = 1;
              printf("Successfully joined MESH_ADDRESS on upstream interface %u\n", upstream_interface);

              __u32 key = 0;
              if (bpf_map_update_elem(upstream_iface_fd, &key, &upstream_interface, BPF_ANY) < 0)
              {
                perror("Failed to update upstream_iface_map");
              }
              else
              {
                printf("Upstream interface %u stored in BPF map for TC data plane\n", upstream_interface);
              }
            }
          }
        }
      }
    }
  }

  pthread_join(keepalive_tid, NULL);

  close(global_sockfd);
  if (peer_list_fd >= 0)
    close(peer_list_fd);
  if (interface_counter_fd >= 0)
    close(interface_counter_fd);
  if (multicast_addr_fd >= 0)
    close(multicast_addr_fd);
  if (upstream_iface_fd >= 0)
    close(upstream_iface_fd);

  return EXIT_SUCCESS;
}