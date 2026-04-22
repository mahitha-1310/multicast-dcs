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
#include "mdcs.h"
#include "mdcs.h"

// Define peer_t using the generic participant type
DEFINE_PARTICIPANT_TYPE(peer_t)

// Define interface counter type for peers
DEFINE_INTERFACE_COUNTER_TYPE(peer_iface_counter_t, peer_count)

static peer_t peers[MAX_ENTRIES];
static int peer_count = 0;

static peer_iface_counter_t interface_counters[MAX_IFACES];
static int iface_count = 0;

DEFINE_PARTICIPANT_FUNCTIONS(peer_t, peers, peer_count)

DEFINE_INTERFACE_COUNTER_FUNCTIONS(peer, interface_counters, iface_count, peer_count)

static int global_sockfd = -1;
static pthread_mutex_t peer_mutex = PTHREAD_MUTEX_INITIALIZER;

// RP mesh variables
static struct sockaddr_in6 rpa_addr = {0};
static uint32_t upstream_interface = 0;
static int joined_mesh = 0;

DEFINE_MESSAGE_CALLBACK(peer_t, peers, peer_count,
                        JOIN, JOIN_ACK, JOIN_DENIED,
                        LEAVE, LEAVE_ACK, LEAVE_FAIL,
                        KEEP_ALIVE, KEEP_ALIVE_ACK,
                        MAX_ENTRIES, "Peer",
                        add_peer_t, remove_peer_t, find_peer_t,
                        increment_interface_counter_peer, decrement_interface_counter_peer, get_interface_counter_peer)

static void print_status()
{
  printf("\n=== Current Status ===\n");
  printf("Total peers: %d/%d\n", peer_count, MAX_ENTRIES);
  printf("Active interfaces: %d\n", iface_count);

  for (int i = 0; i < iface_count; i++)
  {
    printf("  Interface %d: %d peers\n",
           interface_counters[i].ifindex, interface_counters[i].peer_count);
  }
  printf("======================\n\n");
}

static int fanout_local_unicast_excluding_sender(mcds_i *msg, const struct sockaddr_in6 *src_addr)
{
  if (!msg || !src_addr)
  {
    return -1;
  }

  int sent_count = 0;
  for (int i = 0; i < peer_count; i++)
  {
    if (memcmp(&peers[i].ip, &src_addr->sin6_addr, sizeof(struct in6_addr)) == 0 &&
        peers[i].ifindex == src_addr->sin6_scope_id)
    {
      continue;
    }

    struct sockaddr_in6 peer_dest = {0};
    peer_dest.sin6_family = AF_INET6;
    peer_dest.sin6_addr = peers[i].ip;
    peer_dest.sin6_scope_id = peers[i].ifindex;

    if (send_data_plane_message(global_sockfd, &peer_dest, msg->data, msg->data_length, "peer", 0) == 0)
    {
      sent_count++;
    }
  }

  if (sent_count > 0)
  {
    printf("Data plane forwarded to %d local peers (excluding sender)\n", sent_count);
  }
  return sent_count;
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

  printf("IP_PORT: %d\n", IP_PORT);

  global_sockfd = create_ipv6_raw_socket_bound(IP_PORT, rp_address);
  if (global_sockfd < 0)
  {
    return EXIT_FAILURE;
  }

  keepalive_args_t keepalive_args = {
      .group_addr = rp_group_addr,
      .global_sockfd = &global_sockfd,
      .mutex = &peer_mutex,
      .interface_counters = interface_counters,
      .iface_count = &iface_count,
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
      .counter_count = &iface_count,
      .participant_size = sizeof(peer_t),
      .counter_size = sizeof(peer_iface_counter_t),
      .mutex = &peer_mutex,
      .treshold = GC_THRESHOLD_PEERS,
      .interval = GC_INTERVAL};

  pthread_t gc_tid;
  if (start_userspace_garbage_collector(&gc_tid, &gc_config) != 0)
  {
    fprintf(stderr, "Failed to create garbage collection thread\n");
    close(global_sockfd);
    return EXIT_FAILURE;
  }

  printf("Garbage collection thread started (interval: %d seconds, threshold: %d seconds)\n",
         GC_INTERVAL, GC_THRESHOLD_PEERS);

  // Send MESH_JOIN to RPA if configured
  if (rpa_address && mesh_address)
  {
    printf("Sending MESH_JOIN to RPA at %s...\n", rpa_address);
    if (send_mcds_message(global_sockfd, &rpa_addr, MESH_JOIN, rpa_address, 1) < 0)
    {
      fprintf(stderr, "Failed to send MESH_JOIN to RPA\n");
    }
  }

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

    if (msg->state < 0 || msg->state > ERROR)
    {
      // Data plane message
      struct in6_addr ip = src_addr.sin6_addr;
      uint32_t ifindex = src_addr.sin6_scope_id;
      int peer_idx = find_peer_t(peers, peer_count, &ip, ifindex);

      if (peer_idx >= 0)
      {
        // Data from authorized peer - forward locally but never back to sender.
        fanout_local_unicast_excluding_sender(msg, &src_addr);

        // Propagate peer-originated data into mesh multicast once.
        if (joined_mesh && mesh_address)
        {
          struct sockaddr_in6 mesh_dest = {0};
          mesh_dest.sin6_family = AF_INET6;
          if (parse_ipv6_address(mesh_address, &mesh_dest) == 0)
          {
            mesh_dest.sin6_scope_id = upstream_interface;
            send_data_plane_message(global_sockfd, &mesh_dest, msg->data,
                                    msg->data_length, "MESH_ADDRESS", 1);
          }
        }
      }
      else if (joined_mesh)
      {
        // Verify data is from MESH_ADDRESS on upstream_interface
        if (ifindex == upstream_interface)
        {
          printf("Mesh data plane received from %s on upstream interface %d - local forward only\n",
                 src_ip, upstream_interface);
          fanout_local_unicast_excluding_sender(msg, &src_addr);
        }
        else
        {
          printf("Data plane from unauthorized source on interface %d (expected upstream %d) - dropping\n",
                 ifindex, upstream_interface);
        }
      }
    }
    else
    {
      // Control plane message
      if (msg->state == MESH_JOIN_ACK && !joined_mesh)
      {
        // Extract upstream interface from MESH_JOIN_ACK
        upstream_interface = src_addr.sin6_scope_id;
        printf("MESH_JOIN_ACK received from RPA on interface %u - joining MESH_ADDRESS\n", upstream_interface);

        // Join MESH_ADDRESS on upstream_interface only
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
          }
        }
      }
      else if (msg->state == MESH_KEEP_ALIVE && joined_mesh)
      {
        // Received MESH_KEEP_ALIVE from RPA - send ACK
        printf("MESH_KEEP_ALIVE received from RPA - sending ACK\n");
        send_mcds_message(global_sockfd, &src_addr, MESH_KEEP_ALIVE_ACK, src_ip, 1);
      }
      else
      {
        MCDS_T response = message_callback(*msg, &src_addr, src_ip);
        if (response != ERROR)
        {
          send_mcds_message(global_sockfd, &src_addr, response, src_ip, 1);
        }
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