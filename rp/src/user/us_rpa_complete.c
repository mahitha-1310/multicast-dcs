#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <pthread.h>
#include "../common/constants.h"
#include "../common/util.h"
#include "../common/network.h"
#include "../interface/mcds.h"
#include "../common/mcds.h"
#include "../interface/types.h"

DEFINE_PARTICIPANT_TYPE(rp_t)

DEFINE_INTERFACE_COUNTER_TYPE(rp_iface_counter_t, rp_count)

static rp_t rps[MAX_ENTRIES_MESH];
static int rp_count = 0;

static rp_iface_counter_t interface_counters[MAX_IFACES];
static int iface_counter_count = 0;

DEFINE_PARTICIPANT_FUNCTIONS(rp_t, rps, rp_count)

DEFINE_INTERFACE_COUNTER_FUNCTIONS(rp, interface_counters, iface_counter_count, rp_count)

static int global_sockfd = -1;
static pthread_mutex_t rp_mutex = PTHREAD_MUTEX_INITIALIZER;

MCDS_T message_callback(mcds_i msg, struct sockaddr_in6 *src_addr, char *src_ip)
{
  struct in6_addr ip = src_addr->sin6_addr;
  uint32_t ifindex = src_addr->sin6_scope_id;
  time_t current_time = time(NULL);

  switch (msg.state)
  {
  case MESH_JOIN:
  {
    int ret = add_rp_t(rps, &rp_count, &ip, ifindex, current_time);
    if (ret < 0)
    {
      if (errno == E2BIG)
      {
        printf("RP with address %s denied - RP list at capacity (%d entries)\n", src_ip, MAX_ENTRIES_MESH);
      }
      else
      {
        printf("RP with address %s already exists - JOIN denied\n", src_ip);
      }
      return MESH_JOIN_DENIED;
    }

    increment_interface_counter_rp(ifindex);
    uint32_t iface_count = get_interface_counter_rp(ifindex);

    printf("RP with address %s joined successfully on interface %d at %s",
           src_ip, ifindex, ctime(&current_time));
    printf("Interface %d now has %d rps (%d/%d total rps)\n",
           ifindex, iface_count, rp_count, MAX_ENTRIES_MESH);

    return MESH_JOIN_ACK;
  }
  case MESH_LEAVE:
  {
    int ret = remove_rp_t(rps, &rp_count, &ip, ifindex);
    if (ret < 0)
    {
      printf("Peer with address %s failed to leave - not found in peer list\n", src_ip);
      return MESH_LEAVE_FAIL;
    }

    decrement_interface_counter_rp(ifindex);
    uint32_t iface_count = get_interface_counter_rp(ifindex);

    printf("RP with address %s left successfully from interface %d\n", src_ip, ifindex);
    printf("Interface %d now has %d rps (%d/%d total rps)\n",
           ifindex, iface_count, rp_count, MAX_ENTRIES);

    return MESH_LEAVE_ACK;
  }
  case MESH_KEEP_ALIVE:
  {
    int rp_idx = find_rp_t(rps, rp_count, &ip, ifindex);
    if (rp_idx >= 0)
    {
      printf("RP with address %s sent keep-alive from correct interface %d\n", src_ip, ifindex);
      return MESH_KEEP_ALIVE_ACK;
    }
    else
    {
      printf("RP with address %s sent keep-alive but not found or wrong interface %d\n", src_ip, ifindex);
      return ERROR;
    }
  }
  case MESH_KEEP_ALIVE_ACK:
  {
    int rp_idx = find_rp_t(rps, rp_count, &ip, ifindex);
    if (rp_idx >= 0)
    {
      // Update the timestamp for existing RP
      rps[rp_idx].join_time = current_time;
      printf("RP with address %s keep-alive ACK processed - timestamp updated\n", src_ip);
      return ERROR; // No response needed for ACK
    }
    else
    {
      printf("RP with address %s sent keep-alive ACK but not found in RP list\n", src_ip);
      return ERROR;
    }
  }
  default:
    return ERROR;
  }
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

  global_sockfd = create_ipv6_raw_socket(IP_PORT, 1);
  if (global_sockfd < 0)
  {
    return EXIT_FAILURE;
  }

  keepalive_args_t keepalive_args = {
      .group_addr = mesh_address,
      .global_sockfd = &global_sockfd,
      .mutex = &rp_mutex,
      .interface_counters = interface_counters,
      .iface_counter_count = &iface_counter_count,
      .counter_struct_size = sizeof(rp_iface_counter_t),
      .participant_name = "rp",
      .interval = KEEP_ALIVE_INTERVAL_MESH,
      .keep_alive = MESH_KEEP_ALIVE};

  pthread_t keepalive_tid;
  if (pthread_create(&keepalive_tid, NULL, keepalive_thread, &keepalive_args) != 0)
  {
    fprintf(stderr, "Failed to create keep-alive thread\n");
    close(global_sockfd);
    return EXIT_FAILURE;
  }

  printf("Keep-alive thread started to %s\n", mesh_address);

  // Setup garbage collection thread
  gc_userspace_config_t gc_config = {
      .participants_array = rps,
      .participant_count = &rp_count,
      .interface_counters = interface_counters,
      .counter_count = &iface_counter_count,
      .participant_size = sizeof(rp_t),
      .counter_size = sizeof(rp_iface_counter_t),
      .mutex = &rp_mutex,
      .threshold_seconds = GC_THRESHOLD_MESH,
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
         GC_INTERVAL, GC_THRESHOLD_MESH);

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

    pthread_mutex_lock(&rp_mutex);
    MCDS_T response = message_callback(*msg, &src_addr, src_ip);
    pthread_mutex_unlock(&rp_mutex);

    send_mcds_message(global_sockfd, &src_addr, response, src_ip, 1);
  }

  close(global_sockfd);
  return EXIT_SUCCESS;
}