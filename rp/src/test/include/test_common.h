#ifndef TEST_COMMON_H
#define TEST_COMMON_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <linux/bpf.h>
#include <bpf/bpf.h>
#include "../../common/util.h"
#include "../../common/network.h"
#include "../../common/constants.h"
#include "../../interface/mcds.h"
#include "../../interface/types.h"
#include "../../common/mcds.h"
#include "../../common/defs.h"

typedef struct
{
    const char *config_file;
    const char *group_addr;
    int sockfd;
} test_config_t;

static inline int init_test_config(test_config_t *config, int argc, char *argv[], const char *addr_key)
{
    if (argc < 2)
    {
        fprintf(stderr, "Usage: %s <config_file>\n", argv[0]);
        return -1;
    }

    config->config_file = argv[1];
    config->group_addr = get_value_from_config(config->config_file, addr_key);

    if (!config->group_addr)
    {
        fprintf(stderr, "Failed to parse %s from config\n", addr_key);
        return -1;
    }

    config->sockfd = create_ipv6_raw_socket(IP_PORT);
    if (config->sockfd < 0)
    {
        return -1;
    }

    printf("WORST-CASE TEST: %s (max load simulation)\n", config->group_addr);
    return 0;
}

static inline MCDS_T process_worst_case_join_userspace(
    void *peers_array, int *peer_count, size_t peer_size,
    struct sockaddr_in6 *src_addr, char *src_ip, int max_entries)
{
    struct in6_addr ip = src_addr->sin6_addr;
    uint32_t ifindex = src_addr->sin6_scope_id;
    time_t current_time = time(NULL);

    // Check capacity first
    if (*peer_count >= max_entries)
    {
        printf("Capacity reached (%d/%d) - JOIN_DENIED\n", *peer_count, max_entries);
        return JOIN_DENIED;
    }

    // WORST CASE: Do lookup work but add anyway
    char *peers = (char *)peers_array;
    int existing_idx = -1;

    // Search for existing peer (simulate work)
    for (int i = 0; i < *peer_count; i++)
    {
        struct in6_addr *peer_ip = (struct in6_addr *)(peers + i * peer_size);
        uint32_t *peer_ifindex = (uint32_t *)(peers + i * peer_size + sizeof(struct in6_addr));

        if (memcmp(peer_ip, &ip, sizeof(struct in6_addr)) == 0 && *peer_ifindex == ifindex)
        {
            existing_idx = i;
            break;
        }
    }

    // Always add peer regardless of existence (worst case)
    char *new_peer = peers + (*peer_count) * peer_size;
    memcpy(new_peer, &ip, sizeof(struct in6_addr));
    memcpy(new_peer + sizeof(struct in6_addr), &ifindex, sizeof(uint32_t));
    memcpy(new_peer + sizeof(struct in6_addr) + sizeof(uint32_t), &current_time, sizeof(time_t));

    (*peer_count)++;

    printf("Added peer %s (total: %d/%d, existed: %s)\n",
           src_ip, *peer_count, max_entries, existing_idx >= 0 ? "yes" : "no");

    return JOIN_ACK;
}

static inline MCDS_T process_worst_case_join_bpf(
    int peer_map_fd, int counter_map_fd,
    struct sockaddr_in6 *src_addr, char *src_ip)
{
    struct ip_ifindex key = {
        .ip = src_addr->sin6_addr,
        .ifindex = src_addr->sin6_scope_id};

    __u64 existing_timestamp;
    int exists = (bpf_map_lookup_elem(peer_map_fd, &key, &existing_timestamp) == 0);

    // Always add/update peer regardless of existence (worst case)
    __u64 timestamp = (__u64)time(NULL) * 1000000000ULL; // Convert to nanoseconds
    int ret = bpf_map_update_elem(peer_map_fd, &key, &timestamp, BPF_ANY);

    if (ret < 0)
    {
        printf("BPF map update failed for %s\n", src_ip);
        return JOIN_DENIED;
    }

    // Update interface counter (only increment if new peer)
    if (!exists)
    {
        __u32 count_value;
        if (bpf_map_lookup_elem(counter_map_fd, &key.ifindex, &count_value) == 0)
        {
            __u32 new_count = count_value + 1;
            bpf_map_update_elem(counter_map_fd, &key.ifindex, &new_count, BPF_ANY);
        }
        else
        {
            __u32 new_count = 1;
            bpf_map_update_elem(counter_map_fd, &key.ifindex, &new_count, BPF_ANY);
        }
    }

    printf("Added peer %s to BPF map (existed: %s)\n",
           src_ip, exists ? "yes" : "no");

    return JOIN_ACK;
}

#endif