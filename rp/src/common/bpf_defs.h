#ifndef BPF_DEFS_H
#define BPF_DEFS_H
#include <linux/bpf.h>
#include <errno.h>
#include <string.h>
#include <bpf/bpf_helpers.h>
#include "defs.h"

#define DEFINE_BPF_HASH_MAP(map_name, key_type, value_type, max_entries_val) \
  struct                                                                     \
  {                                                                          \
    __uint(type, BPF_MAP_TYPE_HASH);                                         \
    __uint(max_entries, max_entries_val);                                    \
    __type(key, key_type);                                                   \
    __type(value, value_type);                                               \
    __uint(pinning, LIBBPF_PIN_BY_NAME);                                     \
  } map_name SEC(".maps")

// Maps with pinning paths to match userspace pinned maps
DEFINE_BPF_HASH_MAP(peer_list, struct ip_ifindex, __u64, MAX_ENTRIES);
DEFINE_BPF_HASH_MAP(rp_list, struct ip_ifindex, __u64, MAX_ENTRIES_MESH);
DEFINE_BPF_HASH_MAP(iface_counter, __u32, __u32, MAX_IFACES);
DEFINE_BPF_HASH_MAP(iface_counter_rp, __u32, __u32, MAX_IFACES);
DEFINE_BPF_HASH_MAP(multicast_addr_map, __u32, struct in6_addr, 1);

#endif