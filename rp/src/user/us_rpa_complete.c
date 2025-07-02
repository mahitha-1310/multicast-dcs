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

static rp_t rps[MAX_ENRTIES_MESH];
static int rp_count = 0;

static rp_iface_counter_t interface_counters[MAX_IFACES];
static int iface_counter_count = 0;

DEFINE_PARTICIPANT_FUNCTIONS(rp_t, rps, rp_count)

DEFINE_INTERFACE_COUNTER_FUNCTIONS(rp, interface_counters, iface_counter_count, rp_count)

static int global_sockfd = -1;
static pthread_mutex_t rp_mutex = PTHREAD_MUTEX_INITIALIZER;

int main(int argc, char *argv[])
{
  if (argc < 2)
  {
    fprintf(stderr, "Usage: %s <config_file>\n", argv[0]);
    return EXIT_FAILURE;
  }

  const char *config_file = argv[1];
  const char *mesh_address = get_value_from_config(config_file, "MESH_ADDRESS");
  const char *ip_port = get_value_from_config(config_file, "IP_PORT");

  if (!mesh_address || !ip_port)
  {
    fprintf(stderr, "Failed to parse MESH_ADDRESS or IP_PORT from config\n");
    return EXIT_FAILURE;
  }

  printf("Config parsed successfully\nMESH_ADDRESS: %s\nIP_PORT: %s\n", mesh_address, ip_port);

  global_sockfd = create_ipv6_raw_socket(atoi(ip_port));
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
      .interval = KEEP_ALIVE_INTERVAL_MESH};

  pthread_t keepalive_tid;
  if (pthread_create(&keepalive_tid, NULL, keepalive_thread, &keepalive_args) != 0)
  {
    fprintf(stderr, "Failed to create keep-alive thread\n");
    close(global_sockfd);
    return EXIT_FAILURE;
  }

  printf("Keep-alive thread started to %s\n", mesh_address);
}