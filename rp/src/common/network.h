#ifndef NETWORK_H
#define NETWORK_H

#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <errno.h>
#include <string.h>

/**
 * Create an IPv6 raw socket with the specified protocol
 * @param protocol Protocol number (usually from config IP_PORT)
 * @return Socket file descriptor on success, -1 on failure
 */
static inline int create_ipv6_raw_socket(int protocol)
{
    int sockfd = socket(AF_INET6, SOCK_RAW, protocol);
    if (sockfd < 0) {
        perror("Failed to create IPv6 raw socket");
        return -1;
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

#endif /* NETWORK_H */