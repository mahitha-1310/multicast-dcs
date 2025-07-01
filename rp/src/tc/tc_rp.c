#include <linux/bpf.h>
#include <bpf/bpf_helpers.h>
#include <linux/pkt_cls.h>
#include <linux/if_ether.h>
#include <bpf/bpf_endian.h>
#include <linux/ipv6.h>
#include <linux/ip.h>
#include "../common/tc_defs.h"
#include "../common/defs.h"
#include "../interface/types.h"
#include "../interface/mcds.h"
#include "../common/tc_defs.h"

static inline int parse_ipv6_mcds_packet(void *data_end, struct ipv6hdr *ip6h, mcds_i *msg)
{

  if ((void *)(ip6h + 1) > data_end)
    return -1;

  void *payload = (void *)(ip6h + 1);
  if ((void *)(payload + sizeof(mcds_i)) > data_end)
    return -1;

  __builtin_memcpy(msg, payload, sizeof(mcds_i));
  return 0;
}

static inline int send_response(struct __sk_buff *skb, struct ipv6hdr *ip6h, MCDS_T response_type)
{
  void *data_end = (void *)(long)skb->data_end;

  // Swap source and destination addresses
  struct in6_addr temp_addr = ip6h->saddr;
  ip6h->saddr = ip6h->daddr;
  ip6h->daddr = temp_addr;

  // Update the message payload with response
  void *payload = (void *)(ip6h + 1);
  if ((void *)(payload + sizeof(mcds_i)) <= data_end)
  {
    mcds_i *msg_ptr = (mcds_i *)payload;
    msg_ptr->state = response_type;
  }

  return bpf_redirect(skb->ifindex, BPF_F_INGRESS);
}

SEC("tc")
int rp_router(struct __sk_buff *skb)
{
  void *data = (void *)(long)skb->data;
  void *data_end = (void *)(long)skb->data_end;
  struct ethhdr *eth = data;

  if ((void *)(eth + 1) > data_end)
    return TC_ACT_OK;

  if (eth->h_proto != bpf_htons(ETH_P_IPV6))
    return TC_ACT_OK;

  struct ipv6hdr *ip6h = (void *)(eth + 1);
  if ((void *)(ip6h + 1) > data_end)
    return TC_ACT_OK;

  mcds_i msg = {};
  if (parse_ipv6_mcds_packet(data_end, ip6h, &msg) < 0)
    return TC_ACT_OK;

  if (msg.state == JOIN || msg.state == LEAVE)
  {
    struct ip_ifindex key = {
        .ip = ip6h->saddr,
        .ifindex = skb->ifindex};

    if (msg.state == JOIN)
    {
      __u64 *existing = bpf_map_lookup_elem(&peer_list, &key);
      if (existing)
      {
        return send_response(skb, ip6h, JOIN_DENIED);
      }
      else
      {
        __u64 ts = bpf_ktime_get_ns();
        if (bpf_map_update_elem(&peer_list, &key, &ts, BPF_NOEXIST) == 0)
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
          return send_response(skb, ip6h, JOIN_ACK);
        }
        else
        {
          return send_response(skb, ip6h, JOIN_DENIED);
        }
      }
    }
    else if (msg.state == LEAVE)
    {
      int ret = bpf_map_delete_elem(&peer_list, &key);
      if (ret == 0)
      {
        // Update interface counter
        __u32 ifindex = skb->ifindex;
        __u32 *count = bpf_map_lookup_elem(&iface_counter, &ifindex);
        if (count && *count > 0)
        {
          __u32 new_count = *count - 1;
          if (new_count > 0)
          {
            bpf_map_update_elem(&iface_counter, &ifindex, &new_count, BPF_ANY);
          }
          else
          {
            bpf_map_delete_elem(&iface_counter, &ifindex);
          }
        }
        return send_response(skb, ip6h, LEAVE_ACK);
      }
      else
      {
        return send_response(skb, ip6h, LEAVE_FAIL);
      }
    }

    // JOIN/LEAVE handled above with direct responses
    return TC_ACT_SHOT;
  }

  // For other packet types, check if source is in peer list
  struct ip_ifindex lookup_key = {
      .ip = ip6h->saddr,
      .ifindex = skb->ifindex};

  __u64 *peer_ts = bpf_map_lookup_elem(&peer_list, &lookup_key);
  if (!peer_ts)
  {
    return TC_ACT_SHOT;
  }

  return TC_ACT_OK;
}

char _license[] SEC("license") = "GPL";
