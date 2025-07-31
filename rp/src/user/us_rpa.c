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
static pthread_mutex_t rp_mutex = PTHREAD_MUTEX_INITIALIZER;

static int rp_list_fd = -1;
static int interface_counter_fd = -1;

static int initialize_and_pin_bpf_maps()
{
  rp_list_fd = create_bpf_hash_map("rp_list",
                                   sizeof(struct ip_ifindex), sizeof(__u64),
                                   MAX_ENTRIES, RP_LIST_PIN_PATH, 1);
  if (rp_list_fd < 0)
  {
    printf("Failed to create and pin peer list BPF map\n");
    return -1;
  }

  interface_counter_fd = create_bpf_hash_map("iface_counter_rp",
                                             sizeof(__u32), sizeof(__u32),
                                             MAX_IFACES, IFACE_COUNTER_RP_PIN_PATH, 1);
  if (interface_counter_fd < 0)
  {
    printf("Failed to create and pin interface counter BPF map\n");
    close(rp_list_fd);
    return -1;
  }

  printf("BPF maps created and pinned successfully\n");
  return 0;
}

void *keepalive_thread(void *arg)
{
  const char *mesh = (const char *)arg;
  struct sockaddr_in6 multicast_dest = {0};

  multicast_dest.sin6_family = AF_INET6;
  if (parse_ipv6_address(mesh, &multicast_dest) < 0)
  {
    printf("Failed to parse keep-alive multicast address: %s\n", mesh);
    return NULL;
  }

  while (1)
  {
    sleep(KEEP_ALIVE_INTERVAL_MESH);

    pthread_mutex_lock(&rp_mutex);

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
               next_ifindex, mesh);

        if (send_mcds_message(global_sockfd, &multicast_dest, MESH_KEEP_ALIVE, mesh, 1) < 0)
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
    else
    {
      printf("DEBUG: No active interfaces found - BPF hash map is empty, no keep-alive messages sent\n");
    }

    pthread_mutex_unlock(&rp_mutex);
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
  const char *mesh_address = get_value_from_config(config_file, "MESH_ADDRESS");

  if (!mesh_address)
  {
    fprintf(stderr, "Failed to parse MESH_ADDRESS from config\n");
    return EXIT_FAILURE;
  }

  printf("Config parsed successfully\nMESH_ADDRESS: %s\nIP_PORT: %d\n", mesh_address, IP_PORT);

  if (initialize_and_pin_bpf_maps() < 0)
  {
    return EXIT_FAILURE;
  }

  global_sockfd = create_ipv6_raw_socket(IP_PORT, 1);
  if (global_sockfd < 0)
  {
    return EXIT_FAILURE;
  }

  pthread_t keepalive_tid;
  if (pthread_create(&keepalive_tid, NULL, keepalive_thread, (void *)mesh_address) != 0)
  {
    fprintf(stderr, "Failed to create keep-alive thread\n");
    close(global_sockfd);
    return EXIT_FAILURE;
  }

  printf("Keep-alive thread started to %s\n", mesh_address);

  // Setup BPF garbage collection thread
  gc_bpf_config_t gc_config = {
      .peer_list_fd = rp_list_fd,
      .interface_counter_fd = interface_counter_fd,
      .mutex = &rp_mutex,
      .threshold_seconds = GC_THRESHOLD_MESH,
      .interval_seconds = GC_INTERVAL
  };

  pthread_t gc_tid;
  if (start_bpf_garbage_collector(&gc_tid, &gc_config) != 0)
  {
    fprintf(stderr, "Failed to create BPF garbage collection thread\n");
    close(global_sockfd);
    return EXIT_FAILURE;
  }

  printf("BPF garbage collection thread started (interval: %d seconds, threshold: %d seconds)\n", 
         GC_INTERVAL, GC_THRESHOLD_MESH);
  printf("RPA daemon started - BPF maps pinned and threads running\n");

  pthread_join(keepalive_tid, NULL);

  close(global_sockfd);
  if (rp_list_fd >= 0)
    close(rp_list_fd);
  if (interface_counter_fd >= 0)
    close(interface_counter_fd);

  return EXIT_SUCCESS;
}