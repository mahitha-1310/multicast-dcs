#ifndef BPF_DEFS_H
#define BPF_DEFS_H
#include <linux/if_ether.h>
#include <linux/ipv6.h>
#include <linux/types.h>
#include <uapi/linux/bpf.h>
#include <uapi/linux/pkt_cls.h>
#include <bpf/bpf_helpers.h>
#include <bpf/bpf_endian.h>

// Define constants locally to avoid userspace header conflicts
#define MAX_ENTRIES 1024
#define MAX_IFACES 16
#define MAX_ENTRIES_MESH 15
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


#define DEFINE_BPF_HASH_MAP(map_name, key_type, value_type, max_entries_val) \
  struct                                                                     \
  {                                                                          \
    __uint(type, BPF_MAP_TYPE_HASH);                                         \
    __uint(max_entries, max_entries_val);                                    \
    __type(key, key_type);                                                   \
    __type(value, value_type);                                               \
    __uint(pinning, LIBBPF_PIN_BY_NAME);                                     \
  } map_name SEC(".maps")

DEFINE_BPF_HASH_MAP(peer_list, ip_ifindex_t, __u64, MAX_ENTRIES);
DEFINE_BPF_HASH_MAP(rp_list, ip_ifindex_t, __u64, MAX_ENTRIES_MESH);
DEFINE_BPF_HASH_MAP(iface_counter, __u32, __u32, MAX_IFACES);
DEFINE_BPF_HASH_MAP(iface_counter_rp, __u32, __u32, MAX_IFACES);
DEFINE_BPF_HASH_MAP(multicast_addr_map, __u32, struct in6_addr, 1);

#endif