#ifndef XDP_MAPS_H
#define XDP_MAPS_H
#include <linux/bpf.h>
#include <errno.h>
#include <string.h>
#include <bpf/bpf_helpers.h>
#include "defs.h"

struct
{
  __uint(type, BPF_MAP_TYPE_HASH);
  __uint(max_entries, MAX_ENTRIES);
  __type(key, struct ip_ifindex);
  __type(value, __u64);
} peer_list SEC(".maps");

struct
{
  __uint(type, BPF_MAP_TYPE_HASH);
  __uint(max_entries, MAX_ENTRIES);
  __type(key, struct ip_ifindex);
  __type(value, __u64);
} rp_list SEC(".maps");

struct
{
  __uint(type, BPF_MAP_TYPE_HASH);
  __uint(max_entries, 512);
  __type(key, __u32);
  __type(value, __u32);
} iface_counter SEC(".maps");

struct
{
  __uint(type, BPF_MAP_TYPE_HASH);
  __uint(max_entries, 512);
  __type(key, __u32);
  __type(value, __u32);
} iface_counter_rp SEC(".maps");

#endif
