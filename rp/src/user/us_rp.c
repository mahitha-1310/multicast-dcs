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
#include "../common/defs.h"
#include "../common/util.h"
#include "../common/network.h"
#include "../common/constants.h"
#include "../interface/mcds.h"
#include "../interface/types.h"
#include "../common/mcds.h"

static int global_sockfd = -1;
static pthread_mutex_t peer_mutex = PTHREAD_MUTEX_INITIALIZER;

static int peer_list_fd = -1;
static int interface_counter_fd = -1;
static int multicast_addr_fd = -1;

static int initialize_and_pin_bpf_maps()
{
  peer_list_fd = create_bpf_hash_map("peer_list",
                                     sizeof(struct ip_ifindex), sizeof(__u64),
                                     MAX_ENTRIES, PEER_LIST_PIN_PATH, 1);
  if (peer_list_fd < 0)
  {
    printf("Failed to create and pin peer list BPF map\n");
    return -1;
  }

  interface_counter_fd = create_bpf_hash_map("iface_counter",
                                             sizeof(__u32), sizeof(__u32),
                                             MAX_IFACES, IFACE_COUNTER_PIN_PATH, 1);
  if (interface_counter_fd < 0)
  {
    printf("Failed to create and pin interface counter BPF map\n");
    close(peer_list_fd);
    return -1;
  }

  multicast_addr_fd = create_bpf_hash_map("multicast_addr_map",
                                          sizeof(__u32), sizeof(struct in6_addr),
                                          1, MULTICAST_ADDR_PIN_PATH, 1);
  if (multicast_addr_fd < 0)
  {
    printf("Failed to create and pin multicast address BPF map\n");
    close(peer_list_fd);
    close(interface_counter_fd);
    return -1;
  }

  printf("BPF maps created and pinned successfully\n");
  return 0;
}

static int set_multicast_address(const char *multicast_addr_str)
{
  struct sockaddr_in6 multicast_addr = {0};
  if (parse_ipv6_address(multicast_addr_str, &multicast_addr) < 0)
  {
    printf("Failed to parse multicast address: %s\n", multicast_addr_str);
    return -1;
  }

  __u32 key = 0; // Single entry map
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
  const char *rp_group_addr = get_value_from_config(config_file, "RP_GROUP_ADDRESS");

  if (!rp_group_addr)
  {
    fprintf(stderr, "Failed to parse RP_GROUP_ADDRESS from config\n");
    return EXIT_FAILURE;
  }

  printf("Config parsed successfully\nRP_GROUP_ADDRESS: %s\nIP_PORT: %d\n", rp_group_addr, IP_PORT);

  if (initialize_and_pin_bpf_maps() < 0)
  {
    return EXIT_FAILURE;
  }

  if (set_multicast_address(rp_group_addr) < 0)
  {
    return EXIT_FAILURE;
  }

  global_sockfd = create_ipv6_raw_socket(IP_PORT, 1);
  if (global_sockfd < 0)
  {
    return EXIT_FAILURE;
  }

  pthread_t keepalive_tid;
  if (pthread_create(&keepalive_tid, NULL, keepalive_thread, (void *)rp_group_addr) != 0)
  {
    fprintf(stderr, "Failed to create keep-alive thread\n");
    close(global_sockfd);
    return EXIT_FAILURE;
  }

  printf("Keep-alive thread started to %s\n", rp_group_addr);

  // Setup BPF garbage collection thread
  gc_bpf_config_t gc_config = {
      .peer_map_fd = &peer_list_fd,
      .counter_map_fd = &interface_counter_fd,
      .mutex = &peer_mutex,
      .threshold_seconds = GC_THRESHOLD_PEERS,
      .interval_seconds = GC_INTERVAL,
      .participant_type = "peer"
  };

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

  pthread_join(keepalive_tid, NULL);

  close(global_sockfd);
  if (peer_list_fd >= 0)
    close(peer_list_fd);
  if (interface_counter_fd >= 0)
    close(interface_counter_fd);
  if (multicast_addr_fd >= 0)
    close(multicast_addr_fd);

  return EXIT_SUCCESS;
}