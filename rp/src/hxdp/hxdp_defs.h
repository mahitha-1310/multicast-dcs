#ifndef HXDP_DEFS_H
#define HXDP_DEFS_H

#define MAX_ENTRIES 12000
#define MAX_IFACES 512
#define MAX_ENTRIES_MESH 15
#define IP_PORT 222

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

static void swap_src_dst_mac(void *data)
{
	unsigned short *p = data;
	unsigned short dst[3];

	dst[0] = p[0];
	dst[1] = p[1];
	dst[2] = p[2];
	p[0] = p[3];
	p[1] = p[4];
	p[2] = p[5];
	p[3] = dst[0];
	p[4] = dst[1];
	p[5] = dst[2];
}

static void swap_src_dst_ipv6(struct ipv6hdr *ip6h)
{
	__u32 *saddr = (__u32 *)&ip6h->saddr;
	__u32 *daddr = (__u32 *)&ip6h->daddr;
	__u32 temp[4];

	temp[0] = saddr[0];
	temp[1] = saddr[1];
	temp[2] = saddr[2];
	temp[3] = saddr[3];
	saddr[0] = daddr[0];
	saddr[1] = daddr[1];
	saddr[2] = daddr[2];
	saddr[3] = daddr[3];
	daddr[0] = temp[0];
	daddr[1] = temp[1];
	daddr[2] = temp[2];
	daddr[3] = temp[3];
}

#endif
