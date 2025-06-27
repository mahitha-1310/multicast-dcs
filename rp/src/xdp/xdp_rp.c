#include <linux/bpf.h>
#include <bpf/bpf_helpers.h>
#include <linux/if_ether.h>
#include <bpf/bpf_endian.h>
#include <linux/ipv6.h>
#include "../common/xdp_defs.h"

SEC("xdp")
int rp_router(struct xdp_md *ctx)
{

  (void)ctx;

  return XDP_DROP;
}

char _license[] SEC("license") = "GPL";
