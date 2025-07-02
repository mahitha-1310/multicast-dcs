#ifndef COMMON_MCDS_H
#define COMMON_MCDS_H
#include <stdint.h>
#include <time.h>
#include <netinet/in.h>
#include <string.h>
#include <errno.h>
#include <pthread.h>
#include <unistd.h>
#include <stdio.h>
#include "../interface/types.h"
#include "constants.h"
#include "network.h"

// Generic participant structure
#define DEFINE_PARTICIPANT_TYPE(type_name) \
  typedef struct                           \
  {                                        \
    struct in6_addr ip;                    \
    uint32_t ifindex;                      \
    time_t join_time;                      \
  } type_name;

// Generic participant management functions
#define DEFINE_PARTICIPANT_FUNCTIONS(type_name, array_name, count_name)                                                   \
  static int find_##type_name(const type_name *array, int count, const struct in6_addr *ip, uint32_t ifindex)             \
  {                                                                                                                       \
    for (int i = 0; i < count; i++)                                                                                       \
    {                                                                                                                     \
      if (memcmp(&array[i].ip, ip, sizeof(struct in6_addr)) == 0 &&                                                       \
          array[i].ifindex == ifindex)                                                                                    \
      {                                                                                                                   \
        return i;                                                                                                         \
      }                                                                                                                   \
    }                                                                                                                     \
    return -1;                                                                                                            \
  }                                                                                                                       \
                                                                                                                          \
  static int add_##type_name(type_name *array, int *count, const struct in6_addr *ip, uint32_t ifindex, time_t join_time) \
  {                                                                                                                       \
    if (*count >= MAX_ENTRIES)                                                                                            \
    {                                                                                                                     \
      errno = E2BIG;                                                                                                      \
      return -1;                                                                                                          \
    }                                                                                                                     \
                                                                                                                          \
    if (find_##type_name(array, *count, ip, ifindex) >= 0)                                                                \
    {                                                                                                                     \
      return -1;                                                                                                          \
    }                                                                                                                     \
                                                                                                                          \
    array[*count].ip = *ip;                                                                                               \
    array[*count].ifindex = ifindex;                                                                                      \
    array[*count].join_time = join_time;                                                                                  \
    (*count)++;                                                                                                           \
                                                                                                                          \
    return 0;                                                                                                             \
  }                                                                                                                       \
                                                                                                                          \
  static int remove_##type_name(type_name *array, int *count, const struct in6_addr *ip, uint32_t ifindex)                \
  {                                                                                                                       \
    int idx = find_##type_name(array, *count, ip, ifindex);                                                               \
    if (idx < 0)                                                                                                          \
    {                                                                                                                     \
      return -1;                                                                                                          \
    }                                                                                                                     \
                                                                                                                          \
    if (idx < *count - 1)                                                                                                 \
    {                                                                                                                     \
      array[idx] = array[*count - 1];                                                                                     \
    }                                                                                                                     \
    (*count)--;                                                                                                           \
                                                                                                                          \
    return 0;                                                                                                             \
  }

// Generic interface counter structure
#define DEFINE_INTERFACE_COUNTER_TYPE(type_name, count_field_name) \
  typedef struct                                                   \
  {                                                                \
    uint32_t ifindex;                                              \
    uint32_t count_field_name;                                     \
  } type_name;

// Generic interface counter management functions
#define DEFINE_INTERFACE_COUNTER_FUNCTIONS(type_name, array_name, count_name, count_field_name) \
  static int find_interface_counter_##type_name(uint32_t ifindex)                               \
  {                                                                                             \
    for (int i = 0; i < count_name; i++)                                                        \
    {                                                                                           \
      if (array_name[i].ifindex == ifindex)                                                     \
      {                                                                                         \
        return i;                                                                               \
      }                                                                                         \
    }                                                                                           \
    return -1;                                                                                  \
  }                                                                                             \
                                                                                                \
  static void increment_interface_counter_##type_name(uint32_t ifindex)                         \
  {                                                                                             \
    int idx = find_interface_counter_##type_name(ifindex);                                      \
    if (idx >= 0)                                                                               \
    {                                                                                           \
      array_name[idx].count_field_name++;                                                       \
    }                                                                                           \
    else                                                                                        \
    {                                                                                           \
      if (count_name < MAX_IFACES)                                                              \
      {                                                                                         \
        array_name[count_name].ifindex = ifindex;                                               \
        array_name[count_name].count_field_name = 1;                                            \
        count_name++;                                                                           \
      }                                                                                         \
    }                                                                                           \
  }                                                                                             \
                                                                                                \
  static void decrement_interface_counter_##type_name(uint32_t ifindex)                         \
  {                                                                                             \
    int idx = find_interface_counter_##type_name(ifindex);                                      \
    if (idx >= 0)                                                                               \
    {                                                                                           \
      array_name[idx].count_field_name--;                                                       \
      if (array_name[idx].count_field_name == 0)                                                \
      {                                                                                         \
        if (idx < count_name - 1)                                                               \
        {                                                                                       \
          array_name[idx] = array_name[count_name - 1];                                         \
        }                                                                                       \
        count_name--;                                                                           \
      }                                                                                         \
    }                                                                                           \
  }                                                                                             \
                                                                                                \
  static uint32_t get_interface_counter_##type_name(uint32_t ifindex)                           \
  {                                                                                             \
    int idx = find_interface_counter_##type_name(ifindex);                                      \
    return (idx >= 0) ? array_name[idx].count_field_name : 0;                                   \
  }

// Legacy typedef for backward compatibility
typedef struct
{
  uint32_t ifindex;
  uint32_t participant_count;
} iface_counter_t;

// Keepalive thread arguments structure
typedef struct
{
  const char *group_addr;
  int *global_sockfd;
  pthread_mutex_t *mutex;
  void *interface_counters;
  int *iface_counter_count;
  size_t counter_struct_size;
  const char *participant_name;
  int interval;
} keepalive_args_t;

// Generic keepalive thread function
static inline void *keepalive_thread(void *arg)
{
  keepalive_args_t *args = (keepalive_args_t *)arg;
  struct sockaddr_in6 multicast_dest = {0};

  multicast_dest.sin6_family = AF_INET6;
  if (parse_ipv6_address(args->group_addr, &multicast_dest) < 0)
  {
    printf("Failed to parse keep-alive multicast address: %s\n", args->group_addr);
    return NULL;
  }

  while (1)
  {
    sleep(KEEP_ALIVE_INTERVAL);

    pthread_mutex_lock(args->mutex);

    // Cast interface_counters to access ifindex field
    char *counters = (char *)args->interface_counters;
    for (int i = 0; i < *(args->iface_counter_count); i++)
    {
      // Assume ifindex is the first field in the struct (offset 0)
      uint32_t ifindex = *(uint32_t *)(counters + i * args->counter_struct_size);

      // Set scope_id for the specific interface
      multicast_dest.sin6_scope_id = ifindex;

      printf("Sending keep-alive to interface %d (multicast group %s)\n",
             ifindex, args->group_addr);

      if (send_mcds_message(*(args->global_sockfd), &multicast_dest, KEEP_ALIVE, args->group_addr) < 0)
      {
        printf("Failed to send keep-alive to interface %d\n", ifindex);
      }
    }

    if (*(args->iface_counter_count) > 0)
    {
      printf("Sent keep-alive messages to %d active interfaces\n", *(args->iface_counter_count));
    }

    pthread_mutex_unlock(args->mutex);
  }

  return NULL;
}

#endif