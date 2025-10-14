#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <pthread.h>
#include "../common/constants.h"
#include "../common/util.h"
#include "../common/network.h"
#include "mdcs.h"
#include "mdcs.h"
#include "../interface/types.h"

DEFINE_PARTICIPANT_TYPE(rp_t)

DEFINE_INTERFACE_COUNTER_TYPE(rp_iface_counter_t, rp_count)

static rp_t rps[MAX_ENTRIES_MESH];
static int rp_count = 0;

static rp_iface_counter_t interface_counters[MAX_IFACES];
static int iface_count = 0;

DEFINE_PARTICIPANT_FUNCTIONS(rp_t, rps, rp_count)

DEFINE_INTERFACE_COUNTER_FUNCTIONS(rp, interface_counters, iface_count, rp_count)

static int global_sockfd = -1;
static pthread_mutex_t rp_mutex = PTHREAD_MUTEX_INITIALIZER;

DEFINE_MESSAGE_CALLBACK(rp_t, rps, rp_count,
                        MESH_JOIN, MESH_JOIN_ACK, MESH_JOIN_DENIED,
                        MESH_LEAVE, MESH_LEAVE_ACK, MESH_LEAVE_FAIL,
                        MESH_KEEP_ALIVE, MESH_KEEP_ALIVE_ACK,
                        MAX_ENTRIES_MESH, "RP",
                        add_rp_t, remove_rp_t, find_rp_t,
                        increment_interface_counter_rp, decrement_interface_counter_rp, get_interface_counter_rp)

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

  global_sockfd = create_ipv6_raw_socket(IP_PORT);
  if (global_sockfd < 0)
  {
    return EXIT_FAILURE;
  }

  keepalive_args_t keepalive_args = {
      .group_addr = mesh_address,
      .global_sockfd = &global_sockfd,
      .mutex = &rp_mutex,
      .interface_counters = interface_counters,
      .iface_count = &iface_count,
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
      .counter_count = &iface_count,
      .participant_size = sizeof(rp_t),
      .counter_size = sizeof(rp_iface_counter_t),
      .mutex = &rp_mutex,
      .treshold = GC_THRESHOLD_MESH,
      .interval = GC_INTERVAL};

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

    if (msg->state < 0 || msg->state > ERROR)
    {
      struct in6_addr ip = src_addr.sin6_addr;
      uint32_t ifindex = src_addr.sin6_scope_id;
      int rp_idx = find_rp_t(rps, rp_count, &ip, ifindex);
      if (rp_idx >= 0)
      {
        printf("Data plane from authorized RP %s - fanout to all RPs via MESH_ADDRESS\n", src_ip);
        fanout_data_plane_multiinterface(global_sockfd, msg, mesh_address,
                                         interface_counters, &iface_count,
                                         sizeof(rp_iface_counter_t), 1);
      }
    }
    else
    {
      MCDS_T response = message_callback(*msg, &src_addr, src_ip);
      if (response != ERROR)
      {
        send_mcds_message(global_sockfd, &src_addr, response, src_ip, 1);
      }
    }

    pthread_mutex_unlock(&rp_mutex);
  }

  close(global_sockfd);
  return EXIT_SUCCESS;
}