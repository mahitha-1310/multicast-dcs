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
#include "../interface/mcds.h"
#include "../interface/types.h"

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
  char payload[sizeof(mcds_i)] = {0};
  mcds_i *mcds_hdr = (mcds_i *)payload;
  mcds_hdr->state = state;

  ssize_t sent = sendto(sockfd, payload, sizeof(mcds_i), 0,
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

int recv_mcds_message(int sockfd, mcds_i *out_msg, struct sockaddr_in6 *out_src, char *out_ip, size_t ip_buf_len, int verbose)
{
  char recv_buf[1500];
  socklen_t src_len = sizeof(*out_src);

  unsigned long recv_len = recvfrom(sockfd, recv_buf, sizeof(recv_buf), 0,
                                    (struct sockaddr *)out_src, &src_len);
  if (recv_len < 0)
  {
    perror("recvfrom");
    return -1;
  }

  if (recv_len < sizeof(mcds_i))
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
    memcpy(out_msg, recv_buf, sizeof(mcds_i));
  }

  if (verbose && out_msg && out_ip)
  {
    printf("Packet received from %s with state=%d\n", out_ip, out_msg->state);
  }

  return 0;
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

#define create_ipv6_raw_socket_test(protocol) \
    create_ipv6_raw_socket(protocol, 0)

#define create_bpf_hash_map_test(map_name, key_size, value_size, max_entries, pin_path) \
    create_bpf_hash_map(map_name, key_size, value_size, max_entries, pin_path, 0)

#endif
