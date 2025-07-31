#ifndef NETWORK_H
#define NETWORK_H

#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <errno.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <netinet/icmp6.h>
#include <linux/ipv6.h>
#include <sys/types.h>
#include <netinet/in.h>
#include <linux/sockios.h>

/**
 * Create an IPv6 raw socket with the specified protocol
 * @param protocol Protocol number (usually from config IP_PORT)
 * @return Socket file descriptor on success, -1 on failure
 */
static inline int create_ipv6_raw_socket(int protocol, int verbose)
{
    int sockfd = socket(AF_INET6, SOCK_RAW, protocol);
    if (sockfd < 0) {
        perror("Failed to create IPv6 raw socket");
        return -1;
    }
    
    // Configure large socket buffers for high-throughput testing
    int buf_size = 16 * 1024 * 1024;  // 16MB
    if (setsockopt(sockfd, SOL_SOCKET, SO_RCVBUF, &buf_size, sizeof(buf_size)) < 0) {
        perror("Failed to set SO_RCVBUF");
    }
    if (setsockopt(sockfd, SOL_SOCKET, SO_SNDBUF, &buf_size, sizeof(buf_size)) < 0) {
        perror("Failed to set SO_SNDBUF");
    }
    
    if (verbose) {
        printf("Created IPv6 raw socket with protocol %d (16MB buffers)\n", protocol);
    }
    return sockfd;
}

/**
 * Parse IPv6 address string and populate sockaddr_in6 structure
 * @param addr_str IPv6 address string
 * @param dest Pointer to sockaddr_in6 structure to populate
 * @return 0 on success, -1 on failure
 */
static inline int parse_ipv6_address(const char *addr_str, struct sockaddr_in6 *dest)
{
    if (!addr_str || !dest) {
        return -1;
    }
    
    dest->sin6_family = AF_INET6;
    int ret = inet_pton(AF_INET6, addr_str, &dest->sin6_addr);
    if (ret != 1) {
        if (ret == 0) {
            fprintf(stderr, "Invalid IPv6 address format: %s\n", addr_str);
        } else {
            perror("inet_pton IPv6");
        }
        return -1;
    }
    return 0;
}

/**
 * Check if an IP address string is IPv6 format
 * @param ip_str IP address string
 * @return 1 if IPv6, 0 if not
 */
static inline int is_ipv6(const char *ip_str)
{
    return strchr(ip_str, ':') != NULL;
}

/**
 * Join IPv6 multicast group with optional source address filtering
 * @param sockfd Socket file descriptor
 * @param group_addr Multicast group address string
 * @param interface_index Interface index (0 for default)
 * @param src_addr Optional source address to filter (NULL for any source)
 * @return 0 on success, -1 on failure
 */
static inline int mldv2_join_multicast_group(int sockfd, const char *group_addr, 
                                           unsigned int interface_index,
                                           const char *src_addr, int verbose)
{
    struct ipv6_mreq mreq;

    // Parse the multicast group address
    if (inet_pton(AF_INET6, group_addr, &mreq.ipv6mr_multiaddr) != 1) {
        fprintf(stderr, "Invalid IPv6 multicast address: %s\n", group_addr);
        return -1;
    }
    mreq.ipv6mr_interface = interface_index;

    // Join the multicast group
    if (setsockopt(sockfd, IPPROTO_IPV6, IPV6_ADD_MEMBERSHIP, &mreq, sizeof(mreq)) < 0) {
        perror("Failed to join multicast group");
        return -1;
    }

    if (verbose) {
        if (src_addr) {
            printf("Successfully joined multicast group: %s (interface %u) - filtering from source: %s\n", 
                   group_addr, interface_index, src_addr);
        } else {
            printf("Successfully joined multicast group: %s (interface %u)\n", group_addr, interface_index);
        }
    }
    
    return 0;
}

/**
 * Leave IPv6 multicast group
 * @param sockfd Socket file descriptor
 * @param group_addr Multicast group address string
 * @param interface_index Interface index (0 for default)
 * @return 0 on success, -1 on failure
 */
static inline int mldv2_leave_multicast_group(int sockfd, const char *group_addr, 
                                            unsigned int interface_index, int verbose)
{
    struct ipv6_mreq mreq;

    if (inet_pton(AF_INET6, group_addr, &mreq.ipv6mr_multiaddr) != 1) {
        fprintf(stderr, "Invalid IPv6 multicast address: %s\n", group_addr);
        return -1;
    }
    mreq.ipv6mr_interface = interface_index;

    if (setsockopt(sockfd, IPPROTO_IPV6, IPV6_DROP_MEMBERSHIP, &mreq, sizeof(mreq)) < 0) {
        perror("Failed to leave multicast group");
        return -1;
    }

    if (verbose) {
        printf("Successfully left multicast group: %s (interface %u)\n", group_addr, interface_index);
    }
    return 0;
}


// Convenience wrappers with default verbosity settings
// For production/user programs - verbose by default
#define create_ipv6_raw_socket_default(protocol) \
    create_ipv6_raw_socket(protocol, 1)

#define mldv2_join_multicast_group_default(sockfd, group_addr, interface_index, src_addr) \
    mldv2_join_multicast_group(sockfd, group_addr, interface_index, src_addr, 1)

#define mldv2_leave_multicast_group_default(sockfd, group_addr, interface_index) \
    mldv2_leave_multicast_group(sockfd, group_addr, interface_index, 1)

// For test programs - silent by default (no printf overhead)
#define create_ipv6_raw_socket_test(protocol) \
    create_ipv6_raw_socket(protocol, 0)

#define mldv2_join_multicast_group_test(sockfd, group_addr, interface_index, src_addr) \
    mldv2_join_multicast_group(sockfd, group_addr, interface_index, src_addr, 0)

#define mldv2_leave_multicast_group_test(sockfd, group_addr, interface_index) \
    mldv2_leave_multicast_group(sockfd, group_addr, interface_index, 0)

#endif /* NETWORK_H */