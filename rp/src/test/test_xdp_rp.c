#include "../common/bpf_defs.h"
#include <linux/bpf.h>
#include <linux/if_ether.h>
#include <linux/ipv6.h>
#include <bpf/bpf_helpers.h>
#include <bpf/bpf_endian.h>
#include "../common/defs.h"
#include "../common/constants.h"
#include "../interface/mcds.h"

// XDP worst-case test program
SEC("xdp")
int test_xdp_rp_worst_case(struct xdp_md *ctx)
{
    void *data_end = (void *)(long)ctx->data_end;
    void *data = (void *)(long)ctx->data;
    struct ethhdr *eth = data;
    struct ipv6hdr *ip6h;
    mcds_i msg = {};
    __u64 ts = bpf_ktime_get_ns();
    struct ip_ifindex lookup_key = {};

    // Basic packet validation
    if ((void *)(eth + 1) > data_end)
        return XDP_PASS;

    if (eth->h_proto != __constant_htons(ETH_P_IPV6))
        return XDP_PASS;

    ip6h = (struct ipv6hdr *)(eth + 1);
    if ((void *)(ip6h + 1) > data_end)
        return XDP_PASS;

    // Check for our custom protocol 222
    if (ip6h->nexthdr != IP_PORT)
        return XDP_PASS;

    // Parse MCDS payload
    void *payload = (void *)(ip6h + 1);
    if ((void *)(payload + sizeof(mcds_i)) > data_end)
        return XDP_PASS;

    __builtin_memcpy(&msg, payload, sizeof(mcds_i));

    // Only handle JOIN messages
    if (msg.state != JOIN)
        return XDP_PASS;

    lookup_key.ip = ip6h->saddr;
    lookup_key.ifindex = ctx->ingress_ifindex;

    // WORST CASE: Check if peer exists (work) but add anyway
    __u64 *existing_ts = bpf_map_lookup_elem(&peer_list, &lookup_key);
    
    // Always add/update peer regardless of existence (worst case)
    int ret = bpf_map_update_elem(&peer_list, &lookup_key, &ts, BPF_ANY);
    if (ret < 0)
    {
        // Send JOIN_DENIED response
        struct in6_addr temp_addr = ip6h->saddr;
        ip6h->saddr = ip6h->daddr;
        ip6h->daddr = temp_addr;
        
        mcds_i *response = (mcds_i *)payload;
        if ((void *)(response + 1) <= data_end)
        {
            response->state = JOIN_DENIED;
        }
        return bpf_redirect(ctx->ingress_ifindex, 0);
    }

    // Update interface counter (only if new peer for realistic counter)
    if (!existing_ts)
    {
        __u32 ifindex = ctx->ingress_ifindex;
        __u32 *count = bpf_map_lookup_elem(&iface_counter, &ifindex);
        if (count)
        {
            __u32 new_count = *count + 1;
            bpf_map_update_elem(&iface_counter, &ifindex, &new_count, BPF_ANY);
        }
        else
        {
            __u32 new_count = 1;
            bpf_map_update_elem(&iface_counter, &ifindex, &new_count, BPF_ANY);
        }
    }

    // Send JOIN_ACK response
    struct in6_addr temp_addr = ip6h->saddr;
    ip6h->saddr = ip6h->daddr;
    ip6h->daddr = temp_addr;
    
    mcds_i *response = (mcds_i *)payload;
    if ((void *)(response + 1) <= data_end)
    {
        response->state = JOIN_ACK;
    }
    
    return bpf_redirect(ctx->ingress_ifindex, 0);
}

char _license[] SEC("license") = "GPL";