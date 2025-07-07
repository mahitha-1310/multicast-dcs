#include "../common/bpf_defs.h"
#include <linux/bpf.h>
#include <linux/if_ether.h>
#include <linux/ipv6.h>
#include <linux/pkt_cls.h>
#include <bpf/bpf_helpers.h>
#include <bpf/bpf_endian.h>
#include "../common/defs.h"
#include "../common/constants.h"
#include "../interface/mcds.h"

// TC worst-case test program
SEC("tc")
int test_tc_rp_worst_case(struct __sk_buff *skb)
{
    void *data = (void *)(long)skb->data;
    void *data_end = (void *)(long)skb->data_end;
    struct ethhdr *eth = data;

    // Basic packet validation
    if ((void *)(eth + 1) > data_end)
        return TC_ACT_OK;

    if (eth->h_proto != bpf_htons(ETH_P_IPV6))
        return TC_ACT_OK;

    struct ipv6hdr *ip6h = (void *)(eth + 1);
    if ((void *)(ip6h + 1) > data_end)
        return TC_ACT_OK;

    // Check for our custom protocol 222
    if (ip6h->nexthdr != IP_PORT)
        return TC_ACT_OK;

    // Parse MCDS payload
    mcds_i msg = {};
    void *payload = (void *)(ip6h + 1);
    if ((void *)(payload + sizeof(mcds_i)) > data_end)
        return TC_ACT_OK;

    __builtin_memcpy(&msg, payload, sizeof(mcds_i));

    // Only handle JOIN messages
    if (msg.state != JOIN)
        return TC_ACT_OK;

    struct ip_ifindex key = {
        .ip = ip6h->saddr,
        .ifindex = skb->ifindex
    };

    // WORST CASE: Check if peer exists (work) but add anyway
    __u64 *existing_ts = bpf_map_lookup_elem(&peer_list, &key);
    
    // Always add/update peer regardless of existence (worst case)
    __u64 ts = bpf_ktime_get_ns();
    int ret = bpf_map_update_elem(&peer_list, &key, &ts, BPF_ANY);
    if (ret < 0)
    {
        // Send JOIN_DENIED response
        struct in6_addr temp_addr = ip6h->saddr;
        ip6h->saddr = ip6h->daddr;
        ip6h->daddr = temp_addr;
        
        if ((void *)(payload + sizeof(mcds_i)) <= data_end)
        {
            mcds_i *response = (mcds_i *)payload;
            response->state = JOIN_DENIED;
        }
        return bpf_redirect(skb->ifindex, BPF_F_INGRESS);
    }

    // Update interface counter (only if new peer for realistic counter)
    if (!existing_ts)
    {
        __u32 ifindex = skb->ifindex;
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
    
    if ((void *)(payload + sizeof(mcds_i)) <= data_end)
    {
        mcds_i *response = (mcds_i *)payload;
        response->state = JOIN_ACK;
    }
    
    return bpf_redirect(skb->ifindex, BPF_F_INGRESS);
}

char _license[] SEC("license") = "GPL";