#include <linux/bpf.h>
#include <bpf/bpf_helpers.h>
#include <linux/if_ether.h>
#include <bpf/bpf_endian.h>
#include <linux/ipv6.h>
#include <linux/icmpv6.h>

#define MAX_DESTS 15

struct
{
  __uint(type, BPF_MAP_TYPE_DEVMAP);
  __uint(key_size, sizeof(__u32));
  __uint(value_size, sizeof(__u32));
  __uint(max_entries, MAX_DESTS);
} forward_ifaces SEC(".maps");

SEC("xdp")
int rp_router(struct xdp_md *ctx)
{
  void *data_end = (void *)(long)ctx->data_end;
  void *data = (void *)(long)ctx->data;
  struct ethhdr *eth = data;
  struct ipv6hdr *ip6h;
  struct icmp6hdr *icmp6h;
  __u32 key = 0;
  __u32 *out_ifindex;
  int i;

  bpf_printk("debug");
  // if (data + sizeof(*eth) > data_end)
  //   return XDP_DROP;

  // if (eth->h_proto != bpf_htons(ETH_P_IPV6))
  //   return XDP_PASS;

  // ip6h = data + sizeof(*eth);
  // if ((void *)(ip6h + 1) > data_end)
  //   return XDP_DROP;

  // // Check if its ping
  // if (ip6h->nexthdr == IPPROTO_ICMPV6)
  // {
  //   icmp6h = (void *)(ip6h + 1);
  //   if ((void *)(icmp6h + 1) > data_end)
  //     return XDP_DROP;

  //   if (icmp6h->icmp6_type != ICMPV6_ECHO_REQUEST)
  //     return XDP_DROP; // Not a ping -> drop it
  // }
  // else
  // {
  //   return XDP_DROP; // Not ICMPv6 -> drop it
  // }

#pragma unroll
  for (i = 0; i < MAX_DESTS; i++)
  {
    key = i;
    out_ifindex = bpf_map_lookup_elem(&forward_ifaces, &key);
    if (out_ifindex && *out_ifindex > 0)
    {
      bpf_redirect(*out_ifindex, 0);
    }
  }

  return XDP_DROP; // Drop original packet after multicasting
}

char _license[] SEC("license") = "GPL";
