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

static int global_sockfd = -1;
static pthread_mutex_t peer_mutex = PTHREAD_MUTEX_INITIALIZER;

static int peer_list_fd = -1;
static int interface_counter_fd = -1;

static int initialize_and_pin_bpf_maps()
{
  peer_list_fd = create_bpf_hash_map("peer_list",
                                     sizeof(struct ip_ifindex), sizeof(__u64),
                                     MAX_ENTRIES, PEER_LIST_PIN_PATH);
  if (peer_list_fd < 0)
  {
    printf("Failed to create and pin peer list BPF map\n");
    return -1;
  }

  interface_counter_fd = create_bpf_hash_map("iface_counter",
                                             sizeof(__u32), sizeof(__u32),
                                             MAX_IFACES, IFACE_COUNTER_PIN_PATH);
  if (interface_counter_fd < 0)
  {
    printf("Failed to create and pin interface counter BPF map\n");
    close(peer_list_fd);
    return -1;
  }

  printf("BPF maps created and pinned successfully for tc_rp\n");
  return 0;
}

void *keepalive_thread(void *arg)
{
  const char *group_addr = (const char *)arg;
  struct sockaddr_in6 multicast_dest = {0};

  multicast_dest.sin6_family = AF_INET6;
  if (parse_ipv6_address(group_addr, &multicast_dest) < 0)
  {
    printf("Failed to parse keep-alive multicast address: %s\n", group_addr);
    return NULL;
  }

  while (1)
  {
    sleep(KEEP_ALIVE_INTERVAL);

    pthread_mutex_lock(&peer_mutex);

    __u32 ifindex = 0;
    __u32 next_ifindex;
    __u32 peer_count;
    int active_ifaces = 0;

    while (bpf_map_get_next_key(interface_counter_fd, &ifindex, &next_ifindex) == 0)
    {
      if (bpf_map_lookup_elem(interface_counter_fd, &next_ifindex, &peer_count) == 0 && peer_count > 0)
      {
        multicast_dest.sin6_scope_id = next_ifindex;

        printf("Sending keep-alive to interface %d (multicast group %s)\n",
               next_ifindex, group_addr);

        if (send_mcds_message(global_sockfd, &multicast_dest, KEEP_ALIVE, group_addr) < 0)
        {
          printf("Failed to send keep-alive to interface %d\n", next_ifindex);
        }
        active_ifaces++;
      }
      ifindex = next_ifindex;
    }

    if (active_ifaces > 0)
    {
      printf("Sent keep-alive messages to %d active interfaces\n", active_ifaces);
    }

    pthread_mutex_unlock(&peer_mutex);
  }

  return NULL;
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
  const char *ip_port = get_value_from_config(config_file, "IP_PORT");

  if (!rp_group_addr || !ip_port)
  {
    fprintf(stderr, "Failed to parse RP_GROUP_ADDRESS or IP_PORT from config\n");
    return EXIT_FAILURE;
  }

  printf("Config parsed successfully\nRP_GROUP_ADDRESS: %s\nIP_PORT: %s\n", rp_group_addr, ip_port);

  if (initialize_and_pin_bpf_maps() < 0)
  {
    return EXIT_FAILURE;
  }

  global_sockfd = create_ipv6_raw_socket(atoi(ip_port));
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
  printf("RP daemon started - BPF maps pinned and keep-alive thread running\n");
  printf("TC program handles all JOIN/LEAVE packet processing\n");

  pthread_join(keepalive_tid, NULL);

  close(global_sockfd);
  if (peer_list_fd >= 0)
    close(peer_list_fd);
  if (interface_counter_fd >= 0)
    close(interface_counter_fd);

  return EXIT_SUCCESS;
}