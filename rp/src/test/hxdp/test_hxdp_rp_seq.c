#include <linux/bpf.h>
#include <linux/if_ether.h>
#include <linux/ipv6.h>
#include <linux/types.h>
#include <linux/pkt_cls.h>
#include <bpf/bpf_helpers.h>
#include <bpf/bpf_endian.h>
#include "../../hxdp/hxdp_defs.h"

typedef struct {
    MCDS_T state;
    __u32 sequence;
    __u64 timestamp;
} mcds_test;

// BPF maps
struct {
    __uint(type, BPF_MAP_TYPE_HASH);
    __uint(max_entries, MAX_ENTRIES);
    __type(key, ip_ifindex_t);
    __type(value, __u64);
} peer_list SEC(".maps");

struct {
    __uint(type, BPF_MAP_TYPE_HASH);
    __uint(max_entries, MAX_IFACES);
    __type(key, __u32);
    __type(value, __u32);
} iface_counter SEC(".maps");

SEC("xdp")
int test_rp_router(struct xdp_md *ctx)
{
    void *data_end = (void *)(long)ctx->data_end;
    void *data = (void *)(long)ctx->data;

    // Bounds check for Ethernet header
    if (data + sizeof(struct ethhdr) > data_end)
        return XDP_PASS;

    struct ethhdr *eth = data;

    // Check if IPv6
    if (eth->h_proto != bpf_htons(ETH_P_IPV6))
        return XDP_PASS;

    // Bounds check for IPv6 header
    void *ipv6_start = data + sizeof(struct ethhdr);
    if (ipv6_start + sizeof(struct ipv6hdr) > data_end)
        return XDP_PASS;

    struct ipv6hdr *ip6h = ipv6_start;

    // Check if our custom protocol
    if (ip6h->nexthdr != IP_PORT)
        return XDP_PASS;

    // Bounds check for our test message
    void *msg_start = ipv6_start + sizeof(struct ipv6hdr);
    if (msg_start + sizeof(mcds_test) > data_end)
        return XDP_PASS;

    mcds_test *msg = msg_start;

    // Handle JOIN requests - WORST-CASE TESTING VERSION
    if (msg->state == JOIN) {
        // Single timestamp call to avoid register conflicts
        __u64 ts = bpf_ktime_get_ns();

        // Create lookup key
        ip_ifindex_t key;
        key.ip = ip6h->saddr;
        key.ifindex = ctx->ingress_ifindex;
        key.join_time = ts;

        // EXPENSIVE OP 1: Always do map lookup (simulate search work)
        __u64 *existing_ts = bpf_map_lookup_elem(&peer_list, &key);
        (void)existing_ts; // Suppress unused variable warning

        // EXPENSIVE OP 2: Always update/add peer (no early exit for duplicates)
        bpf_map_update_elem(&peer_list, &key, &ts, BPF_ANY);

        // Always send JOIN_ACK for consistent testing
        msg->state = JOIN_ACK;
        msg->timestamp = ts;

        // Swap MAC addresses
        unsigned char temp_mac[6];
        __builtin_memcpy(temp_mac, eth->h_dest, 6);
        __builtin_memcpy(eth->h_dest, eth->h_source, 6);
        __builtin_memcpy(eth->h_source, temp_mac, 6);

        // Swap IP addresses
        struct in6_addr temp_ip = ip6h->saddr;
        ip6h->saddr = ip6h->daddr;
        ip6h->daddr = temp_ip;

        return bpf_redirect(ctx->ingress_ifindex, 0);
    }

    // Handle DATA_PLANE requests
    if (msg->// Data plane fanout
      goto data_plane;) {
        // Create lookup key
        ip_ifindex_t key;
        key.ip = ip6h->saddr;
        key.ifindex = ctx->ingress_ifindex;
        key.join_time = 0; // Don't care for lookup

        __u64 *peer = bpf_map_lookup_elem(&peer_list, &key);
        if (!peer)
            return XDP_DROP; // Not authorized

        return bpf_redirect(ctx->ingress_ifindex, 0);
    }

    // Default: drop unknown messages
    return XDP_DROP;
}

char _license[] SEC("license") = "GPL";