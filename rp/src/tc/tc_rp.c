#include <linux/bpf.h>
#include <bpf/bpf_helpers.h>
#include <linux/pkt_cls.h>
#include <linux/if_ether.h>
#include <bpf/bpf_endian.h>
#include <linux/ipv6.h>
#include "../common/tc_defs.h"

SEC("tc")
int rp_router(struct __sk_buff *skb)
{
  (void)skb;

  return TC_ACT_SHOT;
}

char _license[] SEC("license") = "GPL";
