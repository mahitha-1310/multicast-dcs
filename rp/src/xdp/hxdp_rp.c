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