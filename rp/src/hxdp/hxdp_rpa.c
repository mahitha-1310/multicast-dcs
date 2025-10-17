#include <uapi/linux/bpf.h>
#include <linux/if_ether.h>
#include <linux/ipv6.h>
#include <linux/pkt_cls.h>
#include <bpf/bpf_helpers.h>
#include <bpf/bpf_endian.h>
#include "hxdp_defs.h"

struct {
    __uint(type, BPF_MAP_TYPE_HASH);
    __uint(max_entries, MAX_ENTRIES_MESH);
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

    // Handle MESH_JOIN requests
    if (msg->state == MESH_JOIN) {
        // Create lookup key
        ip_ifindex_t key;
        key.ip = ip6h->saddr;
        key.ifindex = ctx->ingress_ifindex;
        key.join_time = 0;

        // Check if peer already exists
        __u64 *existing = bpf_map_lookup_elem(&rp_list, &key);
        if (existing) {
            msg->state = MESH_JOIN_DENIED;
            swap_src_dst_mac(data);
            swap_src_dst_ipv6(ip6h);
            return bpf_redirect(ctx->ingress_ifindex, 0);
        }

        // Try to add peer
        __u64 ts = bpf_ktime_get_ns();
        int ret = bpf_map_update_elem(&rp_list, &key, &ts, BPF_NOEXIST);

        if (ret == 0) {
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

            msg->state = MESH_JOIN_ACK;
            swap_src_dst_mac(data);
            swap_src_dst_ipv6(ip6h);
            return bpf_redirect(ctx->ingress_ifindex, 0);
        } else {
            msg->state = MESH_JOIN_DENIED;
            swap_src_dst_mac(data);
            swap_src_dst_ipv6(ip6h);
            return bpf_redirect(ctx->ingress_ifindex, 0);
        }
    }

    // Handle MESH_LEAVE requests
    if (msg->state == MESH_LEAVE) {
        // Create lookup key
        ip_ifindex_t key;
        key.ip = ip6h->saddr;
        key.ifindex = ctx->ingress_ifindex;
        key.join_time = 0;

        // Check if peer exists
        __u64 *existing = bpf_map_lookup_elem(&rp_list, &key);
        if (!existing) {
            msg->state = MESH_LEAVE_FAIL;
            swap_src_dst_mac(data);
            swap_src_dst_ipv6(ip6h);
            return bpf_redirect(ctx->ingress_ifindex, 0);
        }

        // Try to remove from peer list
        int ret = bpf_map_delete_elem(&rp_list, &key);

        if (ret == 0) {
            // Update interface counter
            __u32 ifindex = ctx->ingress_ifindex;
            __u32 *count = bpf_map_lookup_elem(&iface_counter_rp, &ifindex);
            if (count && *count > 0) {
                __u32 new_count = *count - 1;
                bpf_map_update_elem(&iface_counter_rp, &ifindex, &new_count, BPF_EXIST);
            }

            msg->state = MESH_LEAVE_ACK;
        } else {
            msg->state = MESH_LEAVE_FAIL;
        }

        swap_src_dst_mac(data);
        swap_src_dst_ipv6(ip6h);
        return bpf_redirect(ctx->ingress_ifindex, 0);
    }

    // Handle MESH_KEEP_ALIVE_ACK
    if (msg->state == MESH_KEEP_ALIVE_ACK) {
        // Update timestamp for existing peer
        ip_ifindex_t key;
        key.ip = ip6h->saddr;
        key.ifindex = ctx->ingress_ifindex;
        key.join_time = 0;

        __u64 ts = bpf_ktime_get_ns();
        bpf_map_update_elem(&rp_list, &key, &ts, BPF_EXIST);

        return XDP_DROP;
    }

    // Default: drop unknown messages
    return XDP_DROP;
}

char _license[] SEC("license") = "GPL";