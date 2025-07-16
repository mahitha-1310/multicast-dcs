#include <linux/bpf.h>
#include <linux/if_ether.h>
#include <linux/ipv6.h>
#include <linux/pkt_cls.h>
#include <bpf/bpf_helpers.h>
#include <bpf/bpf_endian.h>
#include "../common/defs.h"
#include "../common/constants.h"
#include "include/mcds_test.h"

// Define local maps for the test program (not pinned)
struct {
    __uint(type, BPF_MAP_TYPE_HASH);
    __uint(max_entries, MAX_ENTRIES);
    __type(key, struct ip_ifindex);
    __type(value, __u64);
} peer_list SEC(".maps");

struct {
    __uint(type, BPF_MAP_TYPE_HASH);
    __uint(max_entries, MAX_IFACES);
    __type(key, __u32);
    __type(value, __u32);
} iface_counter SEC(".maps");

// TC test program with sequence number support
SEC("tc")
int test_rp_router_seq(struct __sk_buff *skb)
{
  void *data = (void *)(long)skb->data;
  void *data_end = (void *)(long)skb->data_end;
  struct ethhdr *eth = data;

  // Basic packet validation
  if ((void *)(eth + 1) > data_end)
    return TC_ACT_OK;

  if (eth->h_proto != bpf_htons(ETH_P_IPV6))
    return TC_ACT_OK;

  struct ipv6hdr *ip6h = (void *)(eth + 1);
  if ((void *)(ip6h + 1) > data_end)
    return TC_ACT_OK;

  // Check for our custom protocol 222
  if (ip6h->nexthdr != IP_PORT)
    return TC_ACT_OK;

  // Parse MCDS_TEST payload
  mcds_test msg = {};
  void *payload = (void *)(ip6h + 1);
  if ((void *)(payload + sizeof(mcds_test)) > data_end)
    return TC_ACT_OK;

  __builtin_memcpy(&msg, payload, sizeof(mcds_test));

  // Only handle JOIN messages
  if (msg.state != JOIN)
    return TC_ACT_OK;

  struct ip_ifindex key = {
      .ip = ip6h->saddr,
      .ifindex = skb->ifindex};

  // Test scenario: Always do read + write operations for consistent testing
  __u64 *existing_ts = bpf_map_lookup_elem(&peer_list, &key);
  int is_existing_peer = (existing_ts != NULL);
  
  __u64 ts = bpf_ktime_get_ns();
  // Always update/replace peer with new timestamp (BPF_ANY allows both insert and update)
  int ret = bpf_map_update_elem(&peer_list, &key, &ts, BPF_ANY);
  if (ret < 0)
  {
    // If map is full, just continue - in a real test scenario this tests
    // the full capacity code path which is what we want to measure
    // The read operation above already provided the test workload
  }

  // Update interface counter only if it's a new peer (not a replacement)
  if (!is_existing_peer)
  {
    __u32 ifindex = skb->ifindex;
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

  // Send JOIN_ACK response
  // Swap Ethernet MAC addresses
  unsigned char temp_mac[ETH_ALEN];
  __builtin_memcpy(temp_mac, eth->h_dest, ETH_ALEN);
  __builtin_memcpy(eth->h_dest, eth->h_source, ETH_ALEN);
  __builtin_memcpy(eth->h_source, temp_mac, ETH_ALEN);
  
  // Swap IPv6 addresses
  struct in6_addr temp_addr = ip6h->saddr;
  ip6h->saddr = ip6h->daddr;
  ip6h->daddr = temp_addr;

  if ((void *)(payload + sizeof(mcds_test)) <= data_end)
  {
    mcds_test *response = (mcds_test *)payload;
    response->state = JOIN_ACK;
    // Keep the same sequence number for response tracking
    response->sequence = msg.sequence;
    response->timestamp = ts;  // Update timestamp to current time
  }

  return bpf_redirect(skb->ifindex, 0);
}

char _license[] SEC("license") = "GPL";