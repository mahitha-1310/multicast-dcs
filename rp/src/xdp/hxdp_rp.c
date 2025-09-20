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
    __u32 data_length;
    unsigned char data[];
} mcds_i;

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