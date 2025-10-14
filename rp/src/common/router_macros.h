#ifndef ROUTER_MACROS_H
#define ROUTER_MACROS_H

// Note: All required headers and definitions are included via bpf_defs.h

#define DEFINE_ROUTER(prog_type, prog_name, peer_map, counter_map,             \
                      join_state, leave_state, keepalive_state,                \
                      join_ack, join_denied, leave_ack, leave_fail)            \
    DEFINE_##prog_type##_ROUTER_IMPL(prog_name, peer_map, counter_map,         \
                                     join_state, leave_state, keepalive_state, \
                                     join_ack, join_denied, leave_ack, leave_fail)

#define DEFINE_ROUTER_WITH_MAPS(prog_type, prog_name,                            \
                                peer_map_name, peer_max_entries,                 \
                                counter_map_name, counter_max_entries,           \
                                join_state, leave_state, keepalive_state,        \
                                join_ack, join_denied, leave_ack, leave_fail)    \
    struct                                                                       \
    {                                                                            \
        __uint(type, BPF_MAP_TYPE_HASH);                                         \
        __uint(max_entries, peer_max_entries);                                   \
        __type(key, ip_ifindex_t);                                               \
        __type(value, __u64);                                                    \
    } peer_map_name SEC(".maps");                                                \
                                                                                 \
    struct                                                                       \
    {                                                                            \
        __uint(type, BPF_MAP_TYPE_HASH);                                         \
        __uint(max_entries, counter_max_entries);                                \
        __type(key, __u32);                                                      \
        __type(value, __u32);                                                    \
    } counter_map_name SEC(".maps");                                             \
                                                                                 \
    DEFINE_##prog_type##_ROUTER_IMPL(prog_name, peer_map_name, counter_map_name, \
                                     join_state, leave_state, keepalive_state,   \
                                     join_ack, join_denied, leave_ack, leave_fail)

#define DEFINE_XDP_ROUTER_IMPL(prog_name, peer_map, counter_map,                      \
                               join_state, leave_state, keepalive_state,              \
                               join_ack, join_denied, leave_ack, leave_fail)          \
    SEC("xdp")                                                                        \
    int prog_name(struct xdp_md *ctx)                                                 \
    {                                                                                 \
        mcds_i msg = {};                                                              \
        __u64 ts = bpf_ktime_get_ns();                                                \
        ip_ifindex_t lookup_key = {};                                                 \
        __u64 *peer_ts;                                                               \
        __u32 *count;                                                                 \
        int ret;                                                                      \
                                                                                      \
        void *data_end = (void *)(long)ctx->data_end;                                 \
        void *data = (void *)(long)ctx->data;                                         \
        struct ethhdr *eth = data;                                                    \
        struct ipv6hdr *ip6h;                                                         \
                                                                                      \
        if ((void *)(eth + 1) > data_end)                                             \
            return XDP_PASS;                                                          \
                                                                                      \
        if (eth->h_proto != __constant_htons(ETH_P_IPV6))                             \
            return XDP_PASS;                                                          \
                                                                                      \
        ip6h = (struct ipv6hdr *)(eth + 1);                                           \
        if ((void *)(ip6h + 1) > data_end)                                            \
            return XDP_PASS;                                                          \
                                                                                      \
        if (ip6h->nexthdr != IP_PORT)                                                 \
            return XDP_PASS;                                                          \
                                                                                      \
        /* Parse MCDS payload */                                                      \
        void *payload = (void *)(ip6h + 1);                                           \
        if ((void *)(payload + sizeof(mcds_i)) > data_end)                            \
            return XDP_PASS;                                                          \
                                                                                      \
        __builtin_memcpy(&msg, payload, sizeof(mcds_i));                              \
                                                                                      \
        lookup_key.ip = ip6h->saddr;                                                  \
        lookup_key.ifindex = ctx->ingress_ifindex;                                    \
                                                                                      \
        switch (msg.state)                                                            \
        {                                                                             \
        case join_state:                                                              \
            peer_ts = bpf_map_lookup_elem(&peer_map, &lookup_key);                    \
            if (peer_ts)                                                              \
                return send_xdp_response(ctx, join_denied);                           \
                                                                                      \
            ret = bpf_map_update_elem(&peer_map, &lookup_key, &ts, BPF_NOEXIST);      \
            if (ret < 0)                                                              \
                return send_xdp_response(ctx, join_denied);                           \
                                                                                      \
            __u32 ifindex = ctx->ingress_ifindex;                                     \
            count = bpf_map_lookup_elem(&counter_map, &ifindex);                      \
            if (count)                                                                \
            {                                                                         \
                __u32 new_count = *count + 1;                                         \
                bpf_map_update_elem(&counter_map, &ifindex, &new_count, BPF_EXIST);   \
            }                                                                         \
            else                                                                      \
            {                                                                         \
                __u32 new_count = 1;                                                  \
                bpf_map_update_elem(&counter_map, &ifindex, &new_count, BPF_NOEXIST); \
            }                                                                         \
            return send_xdp_response(ctx, join_ack);                                  \
                                                                                      \
        case leave_state:                                                             \
            peer_ts = bpf_map_lookup_elem(&peer_map, &lookup_key);                    \
            if (!peer_ts)                                                             \
                return send_xdp_response(ctx, leave_fail);                            \
                                                                                      \
            ret = bpf_map_delete_elem(&peer_map, &lookup_key);                        \
            if (ret < 0)                                                              \
                return send_xdp_response(ctx, leave_fail);                            \
                                                                                      \
            ifindex = ctx->ingress_ifindex;                                           \
            count = bpf_map_lookup_elem(&counter_map, &ifindex);                      \
            if (count && *count > 0)                                                  \
            {                                                                         \
                __u32 new_count = *count - 1;                                         \
                bpf_map_update_elem(&counter_map, &ifindex, &new_count, BPF_EXIST);   \
            }                                                                         \
            return send_xdp_response(ctx, leave_ack);                                 \
                                                                                      \
        case keepalive_state:                                                         \
            peer_ts = bpf_map_lookup_elem(&peer_map, &lookup_key);                    \
            if (peer_ts)                                                              \
                bpf_map_update_elem(&peer_map, &lookup_key, &ts, BPF_EXIST);          \
            return XDP_DROP;                                                          \
                                                                                      \
        default:                                                                      \
            /* Data plane fanout - check if sender is authorized */                 \
            peer_ts = bpf_map_lookup_elem(&peer_map, &lookup_key);                    \
            if (!peer_ts)                                                             \
                return XDP_DROP;                                                      \
                                                                                      \
            __u32 mc_key = 0;                                                         \
            struct in6_addr *multicast_addr = bpf_map_lookup_elem(&multicast_addr_map, &mc_key); \
            if (!multicast_addr)                                                      \
                return XDP_DROP;                                                      \
                                                                                      \
            /* Modify packet destination to multicast address */                     \
            struct ipv6hdr *ip6h_mod = (struct ipv6hdr *)(eth + 1);                  \
            if ((void *)(ip6h_mod + 1) > data_end)                                    \
                return XDP_DROP;                                                      \
                                                                                      \
            ip6h_mod->daddr = *multicast_addr;                                        \
                                                                                      \
            /* Standard redirect for multicast */                                   \
            return bpf_redirect(ctx->ingress_ifindex, 0);                           \
        }                                                                             \
    }

#define DEFINE_TC_ROUTER_IMPL(prog_name, peer_map, counter_map,                                  \
                              join_state, leave_state, keepalive_state,                          \
                              join_ack, join_denied, leave_ack, leave_fail)                      \
    SEC("tc")                                                                                    \
    int prog_name(struct __sk_buff *skb)                                                         \
    {                                                                                            \
        void *data = (void *)(long)skb->data;                                                    \
        void *data_end = (void *)(long)skb->data_end;                                            \
        struct ethhdr *eth = data;                                                               \
                                                                                                 \
        if ((void *)(eth + 1) > data_end)                                                        \
            return TC_ACT_OK;                                                                    \
                                                                                                 \
        if (eth->h_proto != bpf_htons(ETH_P_IPV6))                                               \
            return TC_ACT_OK;                                                                    \
                                                                                                 \
        struct ipv6hdr *ip6h = (void *)(eth + 1);                                                \
        if ((void *)(ip6h + 1) > data_end)                                                       \
            return TC_ACT_OK;                                                                    \
                                                                                                 \
        if (ip6h->nexthdr != IP_PORT)                                                            \
            return TC_ACT_OK;                                                                    \
                                                                                                 \
        mcds_i msg = {};                                                                         \
        void *payload = (void *)(ip6h + 1);                                                      \
        if ((void *)(payload + sizeof(mcds_i)) > data_end)                                       \
            return TC_ACT_OK;                                                                    \
                                                                                                 \
        __builtin_memcpy(&msg, payload, sizeof(mcds_i));                                         \
                                                                                                 \
        ip_ifindex_t key = {                                                                     \
            .ip = ip6h->saddr,                                                                   \
            .ifindex = skb->ifindex};                                                            \
                                                                                                 \
        if (msg.state == join_state)                                                             \
        {                                                                                        \
            __u64 *existing = bpf_map_lookup_elem(&peer_map, &key);                              \
            if (existing)                                                                        \
                return send_tc_response(skb, ip6h, join_denied);                                 \
                                                                                                 \
            __u64 ts = bpf_ktime_get_ns();                                                       \
            if (bpf_map_update_elem(&peer_map, &key, &ts, BPF_NOEXIST) == 0)                     \
            {                                                                                    \
                __u32 ifindex = skb->ifindex;                                                    \
                __u32 *count = bpf_map_lookup_elem(&counter_map, &ifindex);                      \
                if (count)                                                                       \
                {                                                                                \
                    __u32 new_count = *count + 1;                                                \
                    bpf_map_update_elem(&counter_map, &ifindex, &new_count, BPF_ANY);            \
                }                                                                                \
                else                                                                             \
                {                                                                                \
                    __u32 new_count = 1;                                                         \
                    bpf_map_update_elem(&counter_map, &ifindex, &new_count, BPF_ANY);            \
                }                                                                                \
                return send_tc_response(skb, ip6h, join_ack);                                    \
            }                                                                                    \
            else                                                                                 \
                return send_tc_response(skb, ip6h, join_denied);                                 \
        }                                                                                        \
        else if (msg.state == leave_state)                                                       \
        {                                                                                        \
            int ret = bpf_map_delete_elem(&peer_map, &key);                                      \
            if (ret == 0)                                                                        \
            {                                                                                    \
                __u32 ifindex = skb->ifindex;                                                    \
                __u32 *count = bpf_map_lookup_elem(&counter_map, &ifindex);                      \
                if (count && *count > 0)                                                         \
                {                                                                                \
                    __u32 new_count = *count - 1;                                                \
                    if (new_count > 0)                                                           \
                        bpf_map_update_elem(&counter_map, &ifindex, &new_count, BPF_ANY);        \
                    else                                                                         \
                        bpf_map_delete_elem(&counter_map, &ifindex);                             \
                }                                                                                \
                return send_tc_response(skb, ip6h, leave_ack);                                   \
            }                                                                                    \
            else                                                                                 \
                return send_tc_response(skb, ip6h, leave_fail);                                  \
        }                                                                                        \
        else if (msg.state == keepalive_state)                                                   \
        {                                                                                        \
            __u64 *existing = bpf_map_lookup_elem(&peer_map, &key);                              \
            if (existing)                                                                        \
            {                                                                                    \
                __u64 ts = bpf_ktime_get_ns();                                                   \
                bpf_map_update_elem(&peer_map, &key, &ts, BPF_EXIST);                            \
            }                                                                                    \
            return TC_ACT_SHOT;                                                                  \
        }                                                                                        \
        else                                                                                     \
        {                                                                                        \
            __u64 *peer_ts = bpf_map_lookup_elem(&peer_map, &key);                               \
            if (!peer_ts)                                                                        \
                return TC_ACT_SHOT;                                                              \
                                                                                                 \
            __u32 mc_key = 0;                                                                    \
            struct in6_addr *multicast_addr = bpf_map_lookup_elem(&multicast_addr_map, &mc_key); \
            if (!multicast_addr)                                                                 \
                return TC_ACT_SHOT;                                                              \
                                                                                                 \
            ip6h->daddr = *multicast_addr;                                                       \
                                                                                                 \
            for (__u32 i = 1; i <= MAX_IFACES && i < 64; i++)                                    \
            {                                                                                    \
                __u32 *count = bpf_map_lookup_elem(&counter_map, &i);                            \
                if (count && *count > 0)                                                         \
                {                                                                                \
                    bpf_clone_redirect(skb, i, 0);                                               \
                }                                                                                \
            }                                                                                    \
                                                                                                 \
            __u32 upstream_key = 0;                                                              \
            __u32 *upstream_if = bpf_map_lookup_elem(&upstream_iface_map, &upstream_key);        \
            if (upstream_if && *upstream_if > 0)                                                 \
            {                                                                                    \
                return bpf_redirect(*upstream_if, 0);                                            \
            }                                                                                    \
                                                                                                 \
            return TC_ACT_SHOT;                                                                  \
        }                                                                                        \
    }

static inline int send_xdp_response(struct xdp_md *ctx, MCDS_T response_type)
{
    void *data_end = (void *)(long)ctx->data_end;
    void *data = (void *)(long)ctx->data;
    struct ethhdr *eth = data;
    struct ipv6hdr *ip6h;
    mcds_i *msg;

    if ((void *)(eth + 1) > data_end)
        return XDP_DROP;

    ip6h = (struct ipv6hdr *)(eth + 1);
    if ((void *)(ip6h + 1) > data_end)
        return XDP_DROP;

    unsigned char temp_mac[ETH_ALEN];
    __builtin_memcpy(temp_mac, eth->h_dest, ETH_ALEN);
    __builtin_memcpy(eth->h_dest, eth->h_source, ETH_ALEN);
    __builtin_memcpy(eth->h_source, temp_mac, ETH_ALEN);

    struct in6_addr temp_addr = ip6h->saddr;
    ip6h->saddr = ip6h->daddr;
    ip6h->daddr = temp_addr;

    msg = (mcds_i *)(ip6h + 1);
    if ((void *)(msg + 1) > data_end)
        return XDP_DROP;

    msg->state = response_type;

    return bpf_redirect(ctx->ingress_ifindex, 0);
}

static inline int send_tc_response(struct __sk_buff *skb, struct ipv6hdr *ip6h, MCDS_T response_type)
{
    void *data = (void *)(long)skb->data;
    void *data_end = (void *)(long)skb->data_end;
    struct ethhdr *eth = data;

    unsigned char temp_mac[ETH_ALEN];
    __builtin_memcpy(temp_mac, eth->h_dest, ETH_ALEN);
    __builtin_memcpy(eth->h_dest, eth->h_source, ETH_ALEN);
    __builtin_memcpy(eth->h_source, temp_mac, ETH_ALEN);

    struct in6_addr temp_addr = ip6h->saddr;
    ip6h->saddr = ip6h->daddr;
    ip6h->daddr = temp_addr;

    void *payload = (void *)(ip6h + 1);
    if ((void *)(payload + sizeof(mcds_i)) <= data_end)
    {
        mcds_i *msg_ptr = (mcds_i *)payload;
        msg_ptr->state = response_type;
    }

    return bpf_redirect(skb->ifindex, BPF_F_INGRESS);
}

#endif