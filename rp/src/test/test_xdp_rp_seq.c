#include <linux/bpf.h>
#include <linux/if_ether.h>
#include <linux/ipv6.h>
#include <bpf/bpf_helpers.h>
#include <bpf/bpf_endian.h>
#include "../common/mdcs.h"

#include "../common/constants.h"
#include "include/mdcs_test.h"

struct
{
  __uint(type, BPF_MAP_TYPE_HASH);
  __uint(max_entries, MAX_ENTRIES);
  __type(key, ip_ifindex_t);
  __type(value, __u64);
} peer_list SEC(".maps");

struct
{
  __uint(type, BPF_MAP_TYPE_HASH);
  __uint(max_entries, MAX_IFACES);
  __type(key, __u32);
  __type(value, __u32);
} iface_counter SEC(".maps");

SEC("xdp")
int rp_router(struct xdp_md *ctx)
{
  void *data_end = (void *)(long)ctx->data_end;
  void *data = (void *)(long)ctx->data;
  struct ethhdr *eth = data;
  struct ipv6hdr *ip6h;
  mcds_test msg = {};
  __u64 ts = bpf_ktime_get_ns();
  ip_ifindex_t lookup_key = {};

  if ((void *)(eth + 1) > data_end)
    return XDP_PASS;

  if (eth->h_proto != bpf_htons(ETH_P_IPV6))
    return XDP_PASS;

  ip6h = (struct ipv6hdr *)(eth + 1);
  if ((void *)(ip6h + 1) > data_end)
    return XDP_PASS;

  if (ip6h->nexthdr != IP_PORT)
    return XDP_PASS;

  if ((void *)(ip6h + 1) + sizeof(mcds_test) > data_end)
    return XDP_PASS;

  void *payload = (void *)(ip6h + 1);
  __builtin_memcpy(&msg, payload, sizeof(mcds_test));

  lookup_key.ip = ip6h->saddr;
  lookup_key.ifindex = ctx->ingress_ifindex;

  if (msg.state == JOIN)
  {

  // Test scenario: Always do read + write operations for consistent testing
  __u64 *existing_ts = bpf_map_lookup_elem(&peer_list, &lookup_key);
  int is_existing_peer = (existing_ts != NULL);

  // Always update/replace peer with new timestamp (BPF_ANY allows both insert and update)
  int ret = bpf_map_update_elem(&peer_list, &lookup_key, &ts, BPF_ANY);
  if (ret < 0)
  {
    // If map is full, just continue - in a real test scenario this tests
    // the full capacity code path which is what we want to measure
  }

  __u32 ifindex = ctx->ingress_ifindex;
  if (!is_existing_peer)
  {
    __u32 *count = bpf_map_lookup_elem(&iface_counter, &ifindex);
    if (count)
    {
      __u32 new_count = *count + 1;
      bpf_map_update_elem(&iface_counter, &ifindex, &new_count, BPF_EXIST);
    }
    else
    {
      __u32 new_count = 1;
      bpf_map_update_elem(&iface_counter, &ifindex, &new_count, BPF_NOEXIST);
    }
  }

  unsigned char temp_mac[ETH_ALEN];
  __builtin_memcpy(temp_mac, eth->h_dest, ETH_ALEN);
  __builtin_memcpy(eth->h_dest, eth->h_source, ETH_ALEN);
  __builtin_memcpy(eth->h_source, temp_mac, ETH_ALEN);

  struct in6_addr temp_addr = ip6h->saddr;
  ip6h->saddr = ip6h->daddr;
  ip6h->daddr = temp_addr;

    if ((void *)(ip6h + 1) + sizeof(mcds_test) <= data_end)
    {
      mcds_test *response = (mcds_test *)payload;
      response->state = JOIN_ACK;
      response->sequence = msg.sequence;
      response->timestamp = ts;
    }

    return bpf_redirect(ctx->ingress_ifindex, 0);
  }
  else if (msg.state == DATA_PLANE)
  {
    __u64 *peer = bpf_map_lookup_elem(&peer_list, &lookup_key);
    if (!peer)
      return XDP_DROP;

    return bpf_redirect_map_multi(&iface_counter, NULL, BPF_F_EXCLUDE_INGRESS);
  }
  else
  {
    return XDP_DROP;
  }
}

char _license[] SEC("license") = "GPL";