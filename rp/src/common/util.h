#ifndef UTIL_H
#define UTIL_H

#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <time.h>
#include <errno.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <string.h>
#include <netinet/in.h>
#include <bpf/bpf.h>
#include <bpf/libbpf.h>
#include "../interface/types.h"
#include "../interface/mdcs.h"
#include "mdcs.h"

#define MAX_LINE_LENGTH 1024
#define MAX_VALUES 64

static inline void trim_whitespace(char *str)
{
  char *end;
  while (isspace((unsigned char)*str))
    str++;
  if (*str == 0)
    return;
  end = str + strlen(str) - 1;
  while (end > str && isspace((unsigned char)*end))
    end--;
  *(end + 1) = '\0';
}

int send_mcds_message(int sockfd, const struct sockaddr_in6 *dest, MCDS_T state, const char *dest_label, int verbose)
{
  // For regular messages, we only need state + data_length (set to 0)
  size_t msg_size = sizeof(MCDS_T) + sizeof(uint32_t);
  char payload[msg_size];
  memset(payload, 0, msg_size);

  mcds_i *mcds_hdr = (mcds_i *)payload;
  mcds_hdr->state = state;
  mcds_hdr->data_length = 0; // No data for regular messages

  ssize_t sent = sendto(sockfd, payload, msg_size, 0,
                        (const struct sockaddr *)dest, sizeof(*dest));
  if (sent < 0)
  {
    perror("Failed to send packet");
    return -1;
  }

  if (verbose)
  {
    printf("Packet sent to %s with state=%d\n", dest_label, mcds_hdr->state);
  }
  return 0;
}

int send_data_plane_message(int sockfd, const struct sockaddr_in6 *dest, const unsigned char *data, uint32_t data_length, const char *dest_label, int verbose)
{
  size_t total_size = sizeof(MCDS_T) + sizeof(uint32_t) + data_length;
  char *payload = malloc(total_size);
  if (!payload)
  {
    perror("Failed to allocate memory for data plane message");
    return -1;
  }

  mcds_i *mcds_hdr = (mcds_i *)payload;
  mcds_hdr->state = (MCDS_T)0xFF; // Data plane message (not in control plane enum)
  mcds_hdr->data_length = data_length;

  // Copy data payload
  if (data && data_length > 0)
  {
    memcpy(mcds_hdr->data, data, data_length);
  }

  ssize_t sent = sendto(sockfd, payload, total_size, 0,
                        (const struct sockaddr *)dest, sizeof(*dest));
  if (sent < 0)
  {
    perror("Failed to send data plane packet");
    free(payload);
    return -1;
  }

  if (verbose)
  {
    printf("Data plane packet sent to %s with %u bytes of data\n", dest_label, data_length);
  }

  free(payload);
  return 0;
}

int recv_mcds_message(int sockfd, mcds_i **out_msg, struct sockaddr_in6 *out_src, char *out_ip, size_t ip_buf_len, int verbose)
{
  static char recv_buf[9000]; // Increased
  socklen_t src_len = sizeof(*out_src);

  unsigned long recv_len = recvfrom(sockfd, recv_buf, sizeof(recv_buf), 0,
                                    (struct sockaddr *)out_src, &src_len);
  if (recv_len < 0)
  {
    perror("recvfrom");
    return -1;
  }

  size_t min_size = sizeof(MCDS_T) + sizeof(uint32_t);
  if (recv_len < min_size)
  {
    if (verbose)
    {
      fprintf(stderr, "Packet too small (%lu bytes)\n", recv_len);
    }
    return -1;
  }

  if (out_ip)
  {
    inet_ntop(AF_INET6, &out_src->sin6_addr, out_ip, ip_buf_len);
  }

  if (out_msg)
  {
    *out_msg = (mcds_i *)recv_buf;
  }

  if (verbose && out_msg && out_ip)
  {
    mcds_i *msg = (mcds_i *)recv_buf;
    if (msg->state == (MCDS_T)0xFF)
    {
      printf("Data plane packet received from %s with %u bytes of data\n", out_ip, msg->data_length);
    }
    else
    {
      printf("Packet received from %s with state=%d\n", out_ip, msg->state);
    }
  }

  return recv_len;
}

int fanout_data_plane(int sockfd, mcds_i *data_msg, struct sockaddr_in6 *src_addr, const char *src_ip, const char *multicast_addr, int verbose,
                      void *peer_list, int *peer_count, size_t peer_struct_size)
{
  if (!data_msg)
  {
    return -1;
  }

  struct in6_addr sender_ip = src_addr->sin6_addr;
  uint32_t sender_ifindex = src_addr->sin6_scope_id;
  int sender_found = 0;

  if (peer_list && peer_count)
  {
    char *peers = (char *)peer_list;
    for (int i = 0; i < *peer_count; i++)
    {
      struct in6_addr *peer_ip = (struct in6_addr *)(peers + i * peer_struct_size);
      uint32_t *peer_ifindex = (uint32_t *)(peers + i * peer_struct_size + sizeof(struct in6_addr));

      if (memcmp(peer_ip, &sender_ip, sizeof(struct in6_addr)) == 0 &&
          *peer_ifindex == sender_ifindex)
      {
        sender_found = 1;
        break;
      }
    }
  }

  if (!sender_found)
  {
    if (verbose)
    {
      printf("Data plane from %s unauthorized - not in peer list, dropping\n", src_ip);
    }
    return -1;
  }

  struct sockaddr_in6 multicast_dest = {};
  multicast_dest.sin6_family = AF_INET6;
  if (inet_pton(AF_INET6, multicast_addr, &multicast_dest.sin6_addr) <= 0)
  {
    if (verbose)
    {
      printf("Failed to parse multicast address: %s\n", multicast_addr);
    }
    return -1;
  }

  if (verbose)
  {
    printf("Data plane fanout from %s to multicast %s with %u bytes of data\n",
           src_ip, multicast_addr, data_msg->data_length);
  }

  // Send data plane message to multicast address
  if (send_data_plane_message(sockfd, &multicast_dest, data_msg->data,
                              data_msg->data_length, multicast_addr, verbose) < 0)
  {
    if (verbose)
    {
      printf("Failed to fanout data plane message to multicast %s\n", multicast_addr);
    }
    return -1;
  }

  return 0;
}

// Fanout data plane to all active interfaces with multicast
int fanout_data_plane_multiinterface(int sockfd, mcds_i *data_msg, const char *multicast_addr,
                                     void *interface_counters, int *iface_count, size_t counter_struct_size, int verbose)
{
  if (!data_msg || !interface_counters || !iface_count)
  {
    return -1;
  }

  struct sockaddr_in6 multicast_dest = {};
  multicast_dest.sin6_family = AF_INET6;
  if (inet_pton(AF_INET6, multicast_addr, &multicast_dest.sin6_addr) <= 0)
  {
    if (verbose)
    {
      printf("Failed to parse multicast address: %s\n", multicast_addr);
    }
    return -1;
  }

  char *counters = (char *)interface_counters;
  int sent_count = 0;

  for (int i = 0; i < *iface_count; i++)
  {
    uint32_t ifindex = *(uint32_t *)(counters + i * counter_struct_size);

    // Set scope_id for specific interface
    multicast_dest.sin6_scope_id = ifindex;

    if (send_data_plane_message(sockfd, &multicast_dest, data_msg->data,
                                data_msg->data_length, multicast_addr, 0) < 0)
    {
      if (verbose)
      {
        printf("Failed to fanout to interface %d\n", ifindex);
      }
    }
    else
    {
      sent_count++;
    }
  }

  if (verbose && sent_count > 0)
  {
    printf("Data plane fanned out to %d interfaces (multicast %s)\n", sent_count, multicast_addr);
  }

  return sent_count > 0 ? 0 : -1;
}

int create_bpf_hash_map(const char *map_name, size_t key_size, size_t value_size,
                        __u32 max_entries, const char *pin_path, int verbose)
{
  int map_fd = -1;

  // Check if pinned map already exists
  if (pin_path != NULL)
  {
    map_fd = bpf_obj_get(pin_path);
    if (map_fd >= 0)
    {
      if (verbose)
      {
        printf("%s map already exists at %s - reusing existing map\n", map_name, pin_path);
      }
      return map_fd;
    }
  }

  struct bpf_map_create_opts opts = {
      .sz = sizeof(opts),
  };

  map_fd = bpf_map_create(BPF_MAP_TYPE_HASH,
                          map_name,
                          key_size,
                          value_size,
                          max_entries,
                          &opts);

  if (map_fd < 0)
  {
    fprintf(stderr, "Failed to create %s map: %s\n", map_name, strerror(errno));
    return -1;
  }

  if (pin_path != NULL)
  {
    if (bpf_obj_pin(map_fd, pin_path) != 0)
    {
      fprintf(stderr, "Failed to pin %s map to %s: %s\n",
              map_name, pin_path, strerror(errno));
      close(map_fd);
      return -1;
    }
    if (verbose)
    {
      printf("%s map created and pinned to %s\n", map_name, pin_path);
    }
  }

  return map_fd;
}

static inline char *get_value_from_config(const char *filename, const char *key)
{
  FILE *file = fopen(filename, "r");
  if (!file)
  {
    perror("Failed to open config file");
    return NULL;
  }

  char line[MAX_LINE_LENGTH];
  while (fgets(line, sizeof(line), file))
  {
    char *eq = strchr(line, '=');
    if (!eq)
      continue;

    *eq = '\0';
    trim_whitespace(line);
    trim_whitespace(eq + 1);

    if (strcmp(line, key) == 0)
    {
      char *value = strdup(eq + 1);
      fclose(file);
      return value;
    }
  }

  fclose(file);
  return NULL;
}

static inline char **get_list_from_config(const char *filename, const char *key)
{
  char *raw_value = get_value_from_config(filename, key);
  if (!raw_value)
    return NULL;

  char **values = malloc(sizeof(char *) * (MAX_VALUES + 1));
  if (!values)
  {
    free(raw_value);
    return NULL;
  }

  int count = 0;
  char *token = strtok(raw_value, ",");
  while (token && count < MAX_VALUES)
  {
    trim_whitespace(token);
    values[count++] = strdup(token);
    token = strtok(NULL, ",");
  }
  values[count] = NULL;

  free(raw_value);
  return values;
}

// Convenience wrappers with default verbosity settings
// For production/user programs - verbose by default
#define send_mcds_message_default(sockfd, dest, state, dest_label) \
  send_mcds_message(sockfd, dest, state, dest_label, 1)

#define recv_mcds_message_default(sockfd, out_msg, out_src, out_ip, ip_buf_len) \
  recv_mcds_message(sockfd, out_msg, out_src, out_ip, ip_buf_len, 1)

#define create_bpf_hash_map_default(map_name, key_size, value_size, max_entries, pin_path) \
  create_bpf_hash_map(map_name, key_size, value_size, max_entries, pin_path, 1)

// For test programs - silent by default (no printf overhead)
#define send_mcds_message_test(sockfd, dest, state, dest_label) \
  send_mcds_message(sockfd, dest, state, dest_label, 0)

#define recv_mcds_message_test(sockfd, out_msg, out_src, out_ip, ip_buf_len) \
  recv_mcds_message(sockfd, out_msg, out_src, out_ip, ip_buf_len, 0)


#define create_bpf_hash_map_test(map_name, key_size, value_size, max_entries, pin_path) \
  create_bpf_hash_map(map_name, key_size, value_size, max_entries, pin_path, 0)

#endif
