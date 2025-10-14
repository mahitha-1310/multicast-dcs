#ifndef HXDP_DEFS_H
#define HXDP_DEFS_H

#define MAX_ENTRIES 12000
#define MAX_IFACES 512
#define MAX_ENTRIES_MESH 15
#define IP_PORT 222

#define XDP_ABORTED 0
#define XDP_DROP 1
#define XDP_PASS 2
#define XDP_TX 3
#define XDP_REDIRECT 4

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
    MESH_JOIN = 8,
    MESH_JOIN_ACK = 9,
    MESH_JOIN_DENIED = 10,
    MESH_LEAVE = 11,
    MESH_LEAVE_ACK = 12,
    MESH_LEAVE_FAIL = 13,
    MESH_KEEP_ALIVE = 14,
    MESH_KEEP_ALIVE_ACK = 15,
    ERROR = 16
} MCDS_T;

typedef struct {
    MCDS_T state;
    __u32 data_length;
    unsigned char data[];
} mcds_i;

#endif
