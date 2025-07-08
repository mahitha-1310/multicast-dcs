#ifndef COMMON_MCDS_H
#define COMMON_MCDS_H
#define _GNU_SOURCE
#include <stdint.h>
#include <time.h>
#include <netinet/in.h>
#include <string.h>
#include <errno.h>
#include <pthread.h>
#include <unistd.h>
#include <stdio.h>
#include <arpa/inet.h>
#include <linux/bpf.h>
#include <bpf/bpf.h>
#include "../interface/types.h"
#include "constants.h"
#include "network.h"
#include "defs.h"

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

typedef struct
{
  uint32_t ifindex;
  uint32_t participant_count;
} iface_counter_t;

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
  MCDS_T keep_alive;
} keepalive_args_t;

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
    sleep(args->interval);

    pthread_mutex_lock(args->mutex);

    char *counters = (char *)args->interface_counters;
    for (int i = 0; i < *(args->iface_counter_count); i++)
    {
      // Assume ifindex is the first field in the struct (offset 0)
      uint32_t ifindex = *(uint32_t *)(counters + i * args->counter_struct_size);

      // Set scope_id for the specific interface
      multicast_dest.sin6_scope_id = ifindex;

      printf("Sending keep-alive to interface %d (multicast group %s)\n",
             ifindex, args->group_addr);

      if (send_mcds_message(*(args->global_sockfd), &multicast_dest, args->keep_alive, args->group_addr, 1) < 0)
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

// Garbage collection configuration structure for BPF maps
typedef struct {
    int *peer_map_fd;           // Pointer to BPF map file descriptor for peers/rps
    int *counter_map_fd;        // Pointer to BPF map file descriptor for interface counters
    pthread_mutex_t *mutex;     // Mutex for thread synchronization
    uint64_t threshold_seconds; // Threshold in seconds for expiration
    int interval_seconds;       // Garbage collection interval in seconds
    const char *participant_type; // "peer" or "rp" for logging
} gc_bpf_config_t;

// Garbage collection configuration structure for userspace arrays
typedef struct {
    void *participants_array;   // Pointer to participant array (peer_t* or rp_t*)
    int *participant_count;     // Pointer to participant count
    void *interface_counters;   // Pointer to interface counter array
    int *counter_count;         // Pointer to counter count
    size_t participant_size;    // Size of participant struct
    size_t counter_size;        // Size of interface counter struct
    pthread_mutex_t *mutex;     // Mutex for thread synchronization
    time_t threshold_seconds;   // Threshold in seconds for expiration
    int interval_seconds;       // Garbage collection interval in seconds
    const char *participant_type; // "peer" or "rp" for logging
} gc_userspace_config_t;

// BPF garbage collection thread function
static inline void *bpf_garbage_collection_thread(void *arg)
{
    gc_bpf_config_t *config = (gc_bpf_config_t *)arg;
    
    while (1)
    {
        sleep(config->interval_seconds);
        
        pthread_mutex_lock(config->mutex);
        
        // Get current time in nanoseconds (userspace equivalent)
        struct timespec ts;
        clock_gettime(CLOCK_MONOTONIC, &ts);
        __u64 current_time = (__u64)ts.tv_sec * 1000000000ULL + (__u64)ts.tv_nsec;
        __u64 threshold_ns = config->threshold_seconds * 1000000000ULL;
        
        struct ip_ifindex key = {0};
        struct ip_ifindex next_key;
        int expired_count = 0;
        
        // Iterate through BPF map to find expired entries
        while (bpf_map_get_next_key(*(config->peer_map_fd), &key, &next_key) == 0)
        {
            __u64 timestamp_value;
            if (bpf_map_lookup_elem(*(config->peer_map_fd), &next_key, &timestamp_value) == 0)
            {
                if ((current_time - timestamp_value) > threshold_ns)
                {
                    // Remove expired entry from BPF map
                    if (bpf_map_delete_elem(*(config->peer_map_fd), &next_key) == 0)
                    {
                        // Decrement interface counter
                        __u32 count_value;
                        if (bpf_map_lookup_elem(*(config->counter_map_fd), &next_key.ifindex, &count_value) == 0 && count_value > 0)
                        {
                            __u32 new_count = count_value - 1;
                            if (new_count > 0)
                                bpf_map_update_elem(*(config->counter_map_fd), &next_key.ifindex, &new_count, BPF_ANY);
                            else
                                bpf_map_delete_elem(*(config->counter_map_fd), &next_key.ifindex);
                        }
                        expired_count++;
                        
                        char ip_str[INET6_ADDRSTRLEN];
                        inet_ntop(AF_INET6, &next_key.ip, ip_str, INET6_ADDRSTRLEN);
                        printf("GC: Removed expired %s %s from interface %d (no KEEP_ALIVE_ACK response)\n", 
                               config->participant_type, ip_str, next_key.ifindex);
                    }
                }
            }
            key = next_key;
        }
        
        if (expired_count > 0)
        {
            printf("BPF garbage collection removed %d expired %ss\n", 
                   expired_count, config->participant_type);
        }
        
        pthread_mutex_unlock(config->mutex);
    }
    
    return NULL;
}

// Userspace garbage collection thread function
static inline void *userspace_garbage_collection_thread(void *arg)
{
    gc_userspace_config_t *config = (gc_userspace_config_t *)arg;
    
    while (1)
    {
        sleep(config->interval_seconds);
        
        pthread_mutex_lock(config->mutex);
        
        time_t current_time = time(NULL);
        int expired_count = 0;
        char *participants = (char *)config->participants_array;
        
        // Iterate through userspace participant array
        for (int i = 0; i < *(config->participant_count); i++)
        {
            // Access join_time field (assuming it's at offset sizeof(struct in6_addr) + sizeof(uint32_t))
            time_t *join_time = (time_t *)(participants + i * config->participant_size + 
                                         sizeof(struct in6_addr) + sizeof(uint32_t));
            
            if ((current_time - *join_time) > config->threshold_seconds)
            {
                // Get IP and interface info before removal
                struct in6_addr *ip = (struct in6_addr *)(participants + i * config->participant_size);
                uint32_t *ifindex = (uint32_t *)(participants + i * config->participant_size + sizeof(struct in6_addr));
                
                char ip_str[INET6_ADDRSTRLEN];
                inet_ntop(AF_INET6, ip, ip_str, INET6_ADDRSTRLEN);
                
                // Remove expired participant by shifting array
                if (i < *(config->participant_count) - 1)
                {
                    memmove(participants + i * config->participant_size,
                           participants + (*(config->participant_count) - 1) * config->participant_size,
                           config->participant_size);
                }
                (*(config->participant_count))--;
                
                // Decrement interface counter
                char *counters = (char *)config->interface_counters;
                for (int j = 0; j < *(config->counter_count); j++)
                {
                    uint32_t *counter_ifindex = (uint32_t *)(counters + j * config->counter_size);
                    if (*counter_ifindex == *ifindex)
                    {
                        uint32_t *count_field = (uint32_t *)(counters + j * config->counter_size + sizeof(uint32_t));
                        (*count_field)--;
                        if (*count_field == 0)
                        {
                            // Remove interface counter entry
                            if (j < *(config->counter_count) - 1)
                            {
                                memmove(counters + j * config->counter_size,
                                       counters + (*(config->counter_count) - 1) * config->counter_size,
                                       config->counter_size);
                            }
                            (*(config->counter_count))--;
                        }
                        break;
                    }
                }
                
                expired_count++;
                i--; // Adjust index since we removed an element
                
                printf("GC: Removed expired %s %s from interface %d\n", 
                       config->participant_type, ip_str, *ifindex);
            }
        }
        
        if (expired_count > 0)
        {
            printf("Userspace garbage collection removed %d expired %ss\n", 
                   expired_count, config->participant_type);
        }
        
        pthread_mutex_unlock(config->mutex);
    }
    
    return NULL;
}

// Helper function to start BPF garbage collection thread
static inline int start_bpf_garbage_collector(pthread_t *gc_thread, gc_bpf_config_t *config)
{
    return pthread_create(gc_thread, NULL, bpf_garbage_collection_thread, config);
}

// Helper function to start userspace garbage collection thread
static inline int start_userspace_garbage_collector(pthread_t *gc_thread, gc_userspace_config_t *config)
{
    return pthread_create(gc_thread, NULL, userspace_garbage_collection_thread, config);
}

#endif