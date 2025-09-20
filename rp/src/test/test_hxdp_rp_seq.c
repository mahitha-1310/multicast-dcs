#include <linux/bpf.h>
#include <linux/if_ether.h>
#include <linux/ipv6.h>
#include <linux/types.h>
#include <linux/pkt_cls.h>

// Missing kernel type definitions (must be before bpf_helpers.h)
typedef __u32 __wsum;

#include <bpf/bpf_helpers.h>
#include <bpf/bpf_endian.h>

// Define constants locally to avoid userspace header conflicts
#define MAX_ENTRIES 1024
#define MAX_IFACES 16
#define IP_PORT 222

// XDP action codes
#define XDP_ABORTED 0
#define XDP_DROP 1
#define XDP_PASS 2
#define XDP_TX 3
#define XDP_REDIRECT 4

// XDP metadata structure
struct xdp_md {
    __u32 data;
    __u32 data_end;
    __u32 data_meta;
    __u32 ingress_ifindex;
    __u32 rx_queue_index;
    __u32 egress_ifindex;
};

// Define types locally
typedef struct {
    struct in6_addr ip;
    __u32 ifindex;
    __u64 join_time;
} ip_ifindex_t;

typedef enum {
    JOIN = 0,
    JOIN_ACK = 1,
    JOIN_DENIED = 2,
    LEAVE = 3,
    LEAVE_ACK = 4,
    LEAVE_FAIL = 5,
    KEEP_ALIVE = 6,
    KEEP_ALIVE_ACK = 7,
    ERROR = 8,
    MESH_JOIN = 9,
    MESH_JOIN_ACK = 10,
    MESH_JOIN_DENIED = 11,
    MESH_LEAVE = 12,
    MESH_LEAVE_ACK = 13,
    MESH_LEAVE_FAIL = 14,
    MESH_KEEP_ALIVE = 15,
    MESH_KEEP_ALIVE_ACK = 16,
    DATA_PLANE = 17
} MCDS_T;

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
    __u64 ts = bpf_ktime_get_ns();

    // Handle JOIN requests - WORST-CASE TESTING VERSION
    if (msg->state == JOIN) {
        // Create lookup key
        ip_ifindex_t key;
        key.ip = ip6h->saddr;
        key.ifindex = ctx->ingress_ifindex;
        key.join_time = ts;

        // EXPENSIVE OP 1: Always do map lookup (simulate search work)
        __u64 *existing_ts = bpf_map_lookup_elem(&peer_list, &key);
        (void)existing_ts; // Suppress unused variable warning

        // EXPENSIVE OP 2: Always update/add peer (no early exit for duplicates)
        int ret = bpf_map_update_elem(&peer_list, &key, &ts, BPF_ANY);
        (void)ret; // Always proceed regardless of result for worst-case testing

        // EXPENSIVE OP 3: Always do interface counter operations
        __u32 ifindex = ctx->ingress_ifindex;
        __u32 *count = bpf_map_lookup_elem(&iface_counter, &ifindex);
        if (count) {
            __u32 new_count = *count + 1;
            bpf_map_update_elem(&iface_counter, &ifindex, &new_count, BPF_EXIST);
        } else {
            __u32 new_count = 1;
            bpf_map_update_elem(&iface_counter, &ifindex, &new_count, BPF_NOEXIST);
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

        // Always send JOIN_ACK for consistent testing
        msg->state = JOIN_ACK;
        msg->timestamp = ts;
        // Keep original sequence number for tracking

        return bpf_redirect(ctx->ingress_ifindex, 0);
    }

    // Handle DATA_PLANE requests
    if (msg->state == DATA_PLANE) {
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