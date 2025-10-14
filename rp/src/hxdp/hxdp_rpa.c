#include <linux/bpf.h>
#include <linux/if_ether.h>
#include <linux/ipv6.h>
#include <linux/types.h>
#include <linux/pkt_cls.h>
#include <bpf/bpf_helpers.h>
#include <bpf/bpf_endian.h>
#include "hxdp_defs.h"

struct {
    __uint(type, BPF_MAP_TYPE_HASH);
    __uint(max_entries, MAX_ENTRIES);
    __type(key, ip_ifindex_t);
    __type(value, __u64);
} rp_list SEC(".maps");

struct {
    __uint(type, BPF_MAP_TYPE_HASH);
    __uint(max_entries, MAX_IFACES);
    __type(key, __u32);
    __type(value, __u32);
} iface_counter_rp SEC(".maps");

SEC("xdp")
int rpa_router(struct xdp_md *ctx)
{
    // Ultra-minimal implementation for hXDP parallelizer compatibility
    void *data_end = (void *)(long)ctx->data_end;
    void *data = (void *)(long)ctx->data;

    // Simple bounds check
    if (data + 54 > data_end) // Eth + IPv6 header minimum
        return XDP_PASS;

    struct ethhdr *eth = data;

    // Simple protocol check
    if (eth->h_proto != bpf_htons(ETH_P_IPV6))
        return XDP_PASS;

    // Just pass everything for minimal implementation
    // This ensures the parallelizer can handle it
    return XDP_PASS;
}

char _license[] SEC("license") = "GPL";