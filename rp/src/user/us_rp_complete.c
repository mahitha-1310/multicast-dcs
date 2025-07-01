#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <errno.h>
#include <unistd.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <pthread.h>
#include "../common/util.h"
#include "../common/network.h"
#include "../common/constants.h"
#include "../interface/mcds.h"
#include "../interface/types.h"

typedef struct
{
  struct in6_addr ip;
  uint32_t ifindex;
  time_t join_time;
} peer_t;

typedef struct
{
  uint32_t ifindex;
  uint32_t peer_count;
} iface_counter_t;

static peer_t peers[MAX_ENTRIES];
static int peer_count = 0;

static iface_counter_t interface_counters[MAX_IFACES];
static int iface_counter_count = 0;

static int global_sockfd = -1;
static pthread_mutex_t peer_mutex = PTHREAD_MUTEX_INITIALIZER;

static int find_peer(const struct in6_addr *ip, uint32_t ifindex)
{
  for (int i = 0; i < peer_count; i++)
  {
    if (memcmp(&peers[i].ip, ip, sizeof(struct in6_addr)) == 0 &&
        peers[i].ifindex == ifindex)
    {
      return i;
    }
  }
  return -1;
}

static int add_peer(const struct in6_addr *ip, uint32_t ifindex, time_t join_time)
{
  if (peer_count >= MAX_ENTRIES)
  {
    errno = E2BIG;
    return -1;
  }

  if (find_peer(ip, ifindex) >= 0)
  {
    return -1;
  }

  peers[peer_count].ip = *ip;
  peers[peer_count].ifindex = ifindex;
  peers[peer_count].join_time = join_time;
  peer_count++;

  return 0;
}

static int remove_peer(const struct in6_addr *ip, uint32_t ifindex)
{
  int idx = find_peer(ip, ifindex);
  if (idx < 0)
  {
    return -1;
  }

  if (idx < peer_count - 1)
  {
    peers[idx] = peers[peer_count - 1];
  }
  peer_count--;

  return 0;
}

static int find_interface_counter(uint32_t ifindex)
{
  for (int i = 0; i < iface_counter_count; i++)
  {
    if (interface_counters[i].ifindex == ifindex)
    {
      return i;
    }
  }
  return -1;
}

static void increment_interface_counter(uint32_t ifindex)
{
  int idx = find_interface_counter(ifindex);
  if (idx >= 0)
  {
    interface_counters[idx].peer_count++;
  }
  else
  {
    if (iface_counter_count < MAX_IFACES)
    {
      interface_counters[iface_counter_count].ifindex = ifindex;
      interface_counters[iface_counter_count].peer_count = 1;
      iface_counter_count++;
    }
  }
}

static void decrement_interface_counter(uint32_t ifindex)
{
  int idx = find_interface_counter(ifindex);
  if (idx >= 0)
  {
    interface_counters[idx].peer_count--;
    if (interface_counters[idx].peer_count == 0)
    {
      if (idx < iface_counter_count - 1)
      {
        interface_counters[idx] = interface_counters[iface_counter_count - 1];
      }
      iface_counter_count--;
    }
  }
}

static uint32_t get_interface_counter(uint32_t ifindex)
{
  int idx = find_interface_counter(ifindex);
  return (idx >= 0) ? interface_counters[idx].peer_count : 0;
}

MCDS_T messgae_callback(mcds_i msg, struct sockaddr_in6 *src_addr, char *src_ip)
{
  struct in6_addr ip = src_addr->sin6_addr;
  uint32_t ifindex = src_addr->sin6_scope_id;
  time_t current_time = time(NULL);

  switch (msg.state)
  {
  case JOIN:
  {
    int ret = add_peer(&ip, ifindex, current_time);
    if (ret < 0)
    {
      if (errno == E2BIG)
      {
        printf("Peer with address %s denied - peer list at capacity (%d entries)\n", src_ip, MAX_ENTRIES);
      }
      else
      {
        printf("Peer with address %s already exists - JOIN denied\n", src_ip);
      }
      return JOIN_DENIED;
    }

    increment_interface_counter(ifindex);
    uint32_t iface_count = get_interface_counter(ifindex);

    printf("Peer with address %s joined successfully on interface %d at %s",
           src_ip, ifindex, ctime(&current_time));
    printf("Interface %d now has %d peers (%d/%d total peers)\n",
           ifindex, iface_count, peer_count, MAX_ENTRIES);

    return JOIN_ACK;
  }
  case LEAVE:
  {
    int ret = remove_peer(&ip, ifindex);
    if (ret < 0)
    {
      printf("Peer with address %s failed to leave - not found in peer list\n", src_ip);
      return LEAVE_FAIL;
    }

    decrement_interface_counter(ifindex);
    uint32_t iface_count = get_interface_counter(ifindex);

    printf("Peer with address %s left successfully from interface %d\n", src_ip, ifindex);
    printf("Interface %d now has %d peers (%d/%d total peers)\n",
           ifindex, iface_count, peer_count, MAX_ENTRIES);

    return LEAVE_ACK;
  }
  case KEEP_ALIVE:
  {
    int peer_idx = find_peer(&ip, ifindex);
    if (peer_idx >= 0)
    {
      printf("Peer with address %s sent keep-alive from correct interface %d\n", src_ip, ifindex);
      return KEEP_ALIVE_ACK;
    }
    else
    {
      printf("Peer with address %s sent keep-alive but not found or wrong interface %d\n", src_ip, ifindex);
      return ERROR;
    }
  }
  default:
    return ERROR;
  }
}

static void print_status()
{
  printf("\n=== Current Status ===\n");
  printf("Total peers: %d/%d\n", peer_count, MAX_ENTRIES);
  printf("Active interfaces: %d\n", iface_counter_count);

  for (int i = 0; i < iface_counter_count; i++)
  {
    printf("  Interface %d: %d peers\n",
           interface_counters[i].ifindex, interface_counters[i].peer_count);
  }
  printf("======================\n\n");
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

    for (int i = 0; i < iface_counter_count; i++)
    {
      uint32_t ifindex = interface_counters[i].ifindex;

      // Set scope_id for the specific interface
      multicast_dest.sin6_scope_id = ifindex;

      printf("Sending keep-alive to interface %d (multicast group %s)\n",
             ifindex, group_addr);

      if (send_mcds_message(global_sockfd, &multicast_dest, KEEP_ALIVE, group_addr) < 0)
      {
        printf("Failed to send keep-alive to interface %d\n", ifindex);
      }
    }

    if (iface_counter_count > 0)
    {
      printf("Sent keep-alive messages to %d active interfaces\n", iface_counter_count);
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

  while (1)
  {
    struct sockaddr_in6 src_addr = {};
    char src_ip[INET6_ADDRSTRLEN] = {};
    mcds_i msg = {};

    if (recv_mcds_message(global_sockfd, &msg, &src_addr, src_ip, sizeof(src_ip)) < 0)
    {
      perror("recv_mdcs_messgae");
      continue;
    }

    pthread_mutex_lock(&peer_mutex);
    MCDS_T response = messgae_callback(msg, &src_addr, src_ip);
    pthread_mutex_unlock(&peer_mutex);

    send_mcds_message(global_sockfd, &src_addr, response, src_ip);

    // Print status every 10 messages
    static int msg_count = 0;
    if (++msg_count % 10 == 0)
    {
      print_status();
    }
  }

  close(global_sockfd);
  return EXIT_SUCCESS;
}