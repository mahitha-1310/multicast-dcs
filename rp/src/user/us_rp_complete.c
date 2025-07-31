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
#include "../interface/types.h"
#include "../common/mcds.h"
#include "../interface/mcds.h"

// Define peer_t using the generic participant type
DEFINE_PARTICIPANT_TYPE(peer_t)

// Define interface counter type for peers
DEFINE_INTERFACE_COUNTER_TYPE(peer_iface_counter_t, peer_count)

static peer_t peers[MAX_ENTRIES];
static int peer_count = 0;

static peer_iface_counter_t interface_counters[MAX_IFACES];
static int iface_counter_count = 0;

DEFINE_PARTICIPANT_FUNCTIONS(peer_t, peers, peer_count)

DEFINE_INTERFACE_COUNTER_FUNCTIONS(peer, interface_counters, iface_counter_count, peer_count)

static int global_sockfd = -1;
static pthread_mutex_t peer_mutex = PTHREAD_MUTEX_INITIALIZER;

MCDS_T message_callback(mcds_i msg, struct sockaddr_in6 *src_addr, char *src_ip)
{
  struct in6_addr ip = src_addr->sin6_addr;
  uint32_t ifindex = src_addr->sin6_scope_id;
  time_t current_time = time(NULL);

  switch (msg.state)
  {
  case JOIN:
  {
    int ret = add_peer_t(peers, &peer_count, &ip, ifindex, current_time);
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

    increment_interface_counter_peer(ifindex);
    uint32_t iface_count = get_interface_counter_peer(ifindex);

    printf("Peer with address %s joined successfully on interface %d at %s",
           src_ip, ifindex, ctime(&current_time));
    printf("Interface %d now has %d peers (%d/%d total peers)\n",
           ifindex, iface_count, peer_count, MAX_ENTRIES);

    return JOIN_ACK;
  }
  case LEAVE:
  {
    int ret = remove_peer_t(peers, &peer_count, &ip, ifindex);
    if (ret < 0)
    {
      printf("Peer with address %s failed to leave - not found in peer list\n", src_ip);
      return LEAVE_FAIL;
    }

    decrement_interface_counter_peer(ifindex);
    uint32_t iface_count = get_interface_counter_peer(ifindex);

    printf("Peer with address %s left successfully from interface %d\n", src_ip, ifindex);
    printf("Interface %d now has %d peers (%d/%d total peers)\n",
           ifindex, iface_count, peer_count, MAX_ENTRIES);

    return LEAVE_ACK;
  }
  case KEEP_ALIVE:
  {
    int peer_idx = find_peer_t(peers, peer_count, &ip, ifindex);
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
  case KEEP_ALIVE_ACK:
  {
    int peer_idx = find_peer_t(peers, peer_count, &ip, ifindex);
    if (peer_idx >= 0)
    {
      // Update the timestamp for existing peer
      peers[peer_idx].join_time = current_time;
      printf("Peer with address %s keep-alive ACK processed - timestamp updated\n", src_ip);
      return ERROR; // No response needed for ACK
    }
    else
    {
      printf("Peer with address %s sent keep-alive ACK but not found in peer list\n", src_ip);
      return ERROR;
    }
  }
  default:
    return ERROR;
  }
}

static int handle_data_plane_fanout(mcds_i *data_msg, struct sockaddr_in6 *src_addr, const char *src_ip, const char *multicast_addr)
{
  struct in6_addr sender_ip = src_addr->sin6_addr;
  uint32_t sender_ifindex = src_addr->sin6_scope_id;

  // Check if sender is authorized (in peer list)
  int sender_idx = find_peer_t(peers, peer_count, &sender_ip, sender_ifindex);
  if (sender_idx < 0)
  {
    printf("DATA_PLANE from %s but not found in peer list - dropping\n", src_ip);
    return -1;
  }

  printf("DATA_PLANE from %s - fanout to multicast %s\n", src_ip, multicast_addr);

  // Parse multicast destination address
  struct sockaddr_in6 multicast_dest = {};
  multicast_dest.sin6_family = AF_INET6;
  if (inet_pton(AF_INET6, multicast_addr, &multicast_dest.sin6_addr) <= 0)
  {
    printf("Failed to parse multicast address: %s\n", multicast_addr);
    return -1;
  }

  // Send data plane message to multicast address
  if (send_data_plane_message(global_sockfd, &multicast_dest, data_msg->data,
                             data_msg->data_length, multicast_addr, 1) < 0)
  {
    printf("Failed to fanout DATA_PLANE message to multicast %s\n", multicast_addr);
    return -1;
  }

  printf("Successfully fanned out to multicast %s\n", multicast_addr);
  return 0;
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

  global_sockfd = create_ipv6_raw_socket(IP_PORT, 1);
  if (global_sockfd < 0)
  {
    return EXIT_FAILURE;
  }

  keepalive_args_t keepalive_args = {
      .group_addr = rp_group_addr,
      .global_sockfd = &global_sockfd,
      .mutex = &peer_mutex,
      .interface_counters = interface_counters,
      .iface_counter_count = &iface_counter_count,
      .counter_struct_size = sizeof(peer_iface_counter_t),
      .participant_name = "peer",
      .interval = KEEP_ALIVE_INTERVAL,
      .keep_alive = KEEP_ALIVE

  };

  pthread_t keepalive_tid;
  if (pthread_create(&keepalive_tid, NULL, keepalive_thread, &keepalive_args) != 0)
  {
    fprintf(stderr, "Failed to create keep-alive thread\n");
    close(global_sockfd);
    return EXIT_FAILURE;
  }

  printf("Keep-alive thread started to %s\n", rp_group_addr);

  // Setup garbage collection thread
  gc_userspace_config_t gc_config = {
      .participants_array = peers,
      .participant_count = &peer_count,
      .interface_counters = interface_counters,
      .counter_count = &iface_counter_count,
      .participant_size = sizeof(peer_t),
      .counter_size = sizeof(peer_iface_counter_t),
      .mutex = &peer_mutex,
      .threshold_seconds = GC_THRESHOLD_PEERS,
      .interval_seconds = GC_INTERVAL
  };

  pthread_t gc_tid;
  if (start_userspace_garbage_collector(&gc_tid, &gc_config) != 0)
  {
    fprintf(stderr, "Failed to create garbage collection thread\n");
    close(global_sockfd);
    return EXIT_FAILURE;
  }

  printf("Garbage collection thread started (interval: %d seconds, threshold: %d seconds)\n", 
         GC_INTERVAL, GC_THRESHOLD_PEERS);

  while (1)
  {
    struct sockaddr_in6 src_addr = {};
    char src_ip[INET6_ADDRSTRLEN] = {};
    mcds_i *msg = NULL;

    if (recv_mcds_message(global_sockfd, &msg, &src_addr, src_ip, sizeof(src_ip), 1) < 0)
    {
      perror("recv_mcds_message");
      continue;
    }

    pthread_mutex_lock(&peer_mutex);

    if (msg->state == DATA_PLANE)
    {
      // Handle DATA_PLANE message with fanout function
      handle_data_plane_fanout(msg, &src_addr, src_ip, rp_group_addr);
    }
    else
    {
      // Handle regular MCDS message
      MCDS_T response = message_callback(*msg, &src_addr, src_ip);

      if (response != ERROR)
      {
        send_mcds_message(global_sockfd, &src_addr, response, src_ip, 1);
      }
    }

    pthread_mutex_unlock(&peer_mutex);

    // Print status periodically
    static int msg_count = 0;
    if (++msg_count % STATUS_REPORT_INTERVAL == 0)
    {
      print_status();
    }
  }

  close(global_sockfd);
  return EXIT_SUCCESS;
}