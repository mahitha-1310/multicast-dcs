#include <linux/bpf.h>
#include <linux/if_ether.h>
#include <linux/ipv6.h>
#include <linux/types.h>
#include <linux/pkt_cls.h>
#include <bpf/bpf_helpers.h>
#include <bpf/bpf_endian.h>
#include "hxdp_defs.h"

// Use existing data structures but simplify control flow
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
int rp_router(struct xdp_md *ctx)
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

    // Bounds check for our message
    void *msg_start = ipv6_start + sizeof(struct ipv6hdr);
    if (msg_start + sizeof(mcds_i) > data_end)
        return XDP_PASS;

    mcds_i *msg = msg_start;

    // Handle JOIN requests
    if (msg->state == JOIN) {
        // Create lookup key
        ip_ifindex_t key;
        key.ip = ip6h->saddr;
        key.ifindex = ctx->ingress_ifindex;
        key.join_time = bpf_ktime_get_ns();

        // Try to add to peer list
        __u64 ts = bpf_ktime_get_ns();
        int ret = bpf_map_update_elem(&peer_list, &key, &ts, BPF_NOEXIST);

        if (ret == 0) {
            // Success - send JOIN_ACK
            msg->state = JOIN_ACK;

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
        } else {
            // Failed - send JOIN_DENIED
            msg->state = JOIN_DENIED;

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
    }

    // Handle LEAVE requests
    if (msg->state == LEAVE) {
        // Create lookup key
        ip_ifindex_t key;
        key.ip = ip6h->saddr;
        key.ifindex = ctx->ingress_ifindex;
        key.join_time = 0; // Don't care for lookup

        // Try to remove from peer list
        int ret = bpf_map_delete_elem(&peer_list, &key);

        if (ret == 0) {
            msg->state = LEAVE_ACK;
        } else {
            msg->state = LEAVE_FAIL;
        }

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

    // Handle KEEP_ALIVE_ACK
    if (msg->state == KEEP_ALIVE_ACK) {
        // Update timestamp for existing peer
        ip_ifindex_t key;
        key.ip = ip6h->saddr;
        key.ifindex = ctx->ingress_ifindex;
        key.join_time = 0; // Don't care for lookup

        __u64 ts = bpf_ktime_get_ns();
        bpf_map_update_elem(&peer_list, &key, &ts, BPF_EXIST);

        return XDP_DROP; // No response needed
    }

    // Default: drop unknown messages
    return XDP_DROP;
}

char _license[] SEC("license") = "GPL";