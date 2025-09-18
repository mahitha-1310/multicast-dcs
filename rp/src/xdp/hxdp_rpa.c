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
    void *data_end = (void *)(long)ctx->data_end;
    void *data = (void *)(long)ctx->data;
    struct ethhdr *eth = data;

    // Single early return for bounds
    if ((void *)(eth + 1) > data_end)
        return XDP_PASS;

    // Single early return for protocol
    if (eth->h_proto != bpf_htons(ETH_P_IPV6))
        return XDP_PASS;

    struct ipv6hdr *ip6h = (void *)(eth + 1);
    if ((void *)(ip6h + 1) > data_end)
        return XDP_PASS;

    if (ip6h->nexthdr != IP_PORT)
        return XDP_PASS;

    mcds_i msg = {};
    void *payload = (void *)(ip6h + 1);
    if ((void *)(payload + sizeof(mcds_i)) > data_end)
        return XDP_PASS;

    __builtin_memcpy(&msg, payload, sizeof(mcds_i));

    // Create key once
    ip_ifindex_t lookup_key = {};
    lookup_key.ip = ip6h->saddr;
    lookup_key.ifindex = ctx->ingress_ifindex;

    __u64 ts = bpf_ktime_get_ns();

    // Declare reusable variables once to minimize register usage
    unsigned char temp_mac[ETH_ALEN];
    struct in6_addr temp_addr;

    // LINEAR CONTROL FLOW - No nested switches, handle each case separately

    // Handle MESH_JOIN state
    if (msg.state == MESH_JOIN) {
        __u64 *existing_ts = bpf_map_lookup_elem(&rp_list, &lookup_key);
        if (existing_ts) {
            // RP exists - send denial
            goto send_mesh_join_denied;
        }

        // Add new RP
        int ret = bpf_map_update_elem(&rp_list, &lookup_key, &ts, BPF_NOEXIST);
        if (ret < 0) {
            // Failed to add - send denial
            goto send_mesh_join_denied;
        }

        // Update interface counter
        __u32 ifindex = ctx->ingress_ifindex;
        __u32 *count = bpf_map_lookup_elem(&iface_counter_rp, &ifindex);
        if (count) {
            __u32 new_count = *count + 1;
            bpf_map_update_elem(&iface_counter_rp, &ifindex, &new_count, BPF_EXIST);
        } else {
            __u32 new_count = 1;
            bpf_map_update_elem(&iface_counter_rp, &ifindex, &new_count, BPF_NOEXIST);
        }

        // Send MESH_JOIN_ACK
        goto send_mesh_join_ack;

send_mesh_join_denied:
        // Swap addresses and send denial
        __builtin_memcpy(temp_mac, eth->h_dest, ETH_ALEN);
        __builtin_memcpy(eth->h_dest, eth->h_source, ETH_ALEN);
        __builtin_memcpy(eth->h_source, temp_mac, ETH_ALEN);

        temp_addr = ip6h->saddr;
        ip6h->saddr = ip6h->daddr;
        ip6h->daddr = temp_addr;

        if ((void *)(payload + sizeof(mcds_i)) <= data_end) {
            mcds_i *response = (mcds_i *)payload;
            response->state = MESH_JOIN_DENIED;
        }
        return bpf_redirect(ctx->ingress_ifindex, 0);

send_mesh_join_ack:
        // Swap addresses and send ACK
        __builtin_memcpy(temp_mac, eth->h_dest, ETH_ALEN);
        __builtin_memcpy(eth->h_dest, eth->h_source, ETH_ALEN);
        __builtin_memcpy(eth->h_source, temp_mac, ETH_ALEN);

        temp_addr = ip6h->saddr;
        ip6h->saddr = ip6h->daddr;
        ip6h->daddr = temp_addr;

        if ((void *)(payload + sizeof(mcds_i)) <= data_end) {
            mcds_i *response = (mcds_i *)payload;
            response->state = MESH_JOIN_ACK;
        }
        return bpf_redirect(ctx->ingress_ifindex, 0);
    }

    // Handle MESH_LEAVE state
    if (msg.state == MESH_LEAVE) {
        int ret = bpf_map_delete_elem(&rp_list, &lookup_key);
        if (ret < 0) {
            goto send_mesh_leave_fail;
        }

        // Decrement interface counter
        __u32 ifindex = ctx->ingress_ifindex;
        __u32 *count = bpf_map_lookup_elem(&iface_counter_rp, &ifindex);
        if (count && *count > 0) {
            __u32 new_count = *count - 1;
            if (new_count > 0) {
                bpf_map_update_elem(&iface_counter_rp, &ifindex, &new_count, BPF_EXIST);
            } else {
                bpf_map_delete_elem(&iface_counter_rp, &ifindex);
            }
        }

        goto send_mesh_leave_ack;

send_mesh_leave_fail:
        // Swap addresses and send failure
        __builtin_memcpy(temp_mac, eth->h_dest, ETH_ALEN);
        __builtin_memcpy(eth->h_dest, eth->h_source, ETH_ALEN);
        __builtin_memcpy(eth->h_source, temp_mac, ETH_ALEN);

        temp_addr = ip6h->saddr;
        ip6h->saddr = ip6h->daddr;
        ip6h->daddr = temp_addr;

        if ((void *)(payload + sizeof(mcds_i)) <= data_end) {
            mcds_i *response = (mcds_i *)payload;
            response->state = MESH_LEAVE_FAIL;
        }
        return bpf_redirect(ctx->ingress_ifindex, 0);

send_mesh_leave_ack:
        // Swap addresses and send ACK
        __builtin_memcpy(temp_mac, eth->h_dest, ETH_ALEN);
        __builtin_memcpy(eth->h_dest, eth->h_source, ETH_ALEN);
        __builtin_memcpy(eth->h_source, temp_mac, ETH_ALEN);

        temp_addr = ip6h->saddr;
        ip6h->saddr = ip6h->daddr;
        ip6h->daddr = temp_addr;

        if ((void *)(payload + sizeof(mcds_i)) <= data_end) {
            mcds_i *response = (mcds_i *)payload;
            response->state = MESH_LEAVE_ACK;
        }
        return bpf_redirect(ctx->ingress_ifindex, 0);
    }

    // Handle MESH_KEEP_ALIVE_ACK state
    if (msg.state == MESH_KEEP_ALIVE_ACK) {
        __u64 *rp = bpf_map_lookup_elem(&rp_list, &lookup_key);
        if (rp) {
            bpf_map_update_elem(&rp_list, &lookup_key, &ts, BPF_EXIST);
        }
        return XDP_DROP; // No response needed
    }

    // Handle DATA_PLANE state - RPA redistributes to all joined RPs
    if (msg.state == DATA_PLANE) {
        // For RPA, we don't check sender authorization - just redistribute
        // This is a simplified version - full implementation would iterate through rp_list
        // For hXDP compatibility, we just redirect back (basic fanout)
        return bpf_redirect(ctx->ingress_ifindex, 0);
    }

    // Default case
    return XDP_DROP;
}

char _license[] SEC("license") = "GPL";