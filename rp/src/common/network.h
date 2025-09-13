#ifndef NETWORK_H
#define NETWORK_H

#define _GNU_SOURCE
#undef __USE_KERNEL_IPV6_DEFS
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <errno.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <netinet/icmp6.h>
#include <sys/types.h>
#include <linux/sockios.h>

static inline int create_ipv6_raw_socket(int protocol, int verbose)
{
    int sockfd = socket(AF_INET6, SOCK_RAW, protocol);
    if (sockfd < 0)
    {
        perror("Failed to create IPv6 raw socket");
        return -1;
    }

    int buf_size = 16 * 1024 * 1024; // 16MB
    if (setsockopt(sockfd, SOL_SOCKET, SO_RCVBUF, &buf_size, sizeof(buf_size)) < 0)
    {
        perror("Failed to set SO_RCVBUF");
    }
    if (setsockopt(sockfd, SOL_SOCKET, SO_SNDBUF, &buf_size, sizeof(buf_size)) < 0)
    {
        perror("Failed to set SO_SNDBUF");
    }


    if (verbose)
    {
        printf("Created IPv6 raw socket with protocol %d (16MB buffers)\n", protocol);
    }
    return sockfd;
}

static inline int parse_ipv6_address(const char *addr_str, struct sockaddr_in6 *dest)
{
    if (!addr_str || !dest)
    {
        return -1;
    }

    dest->sin6_family = AF_INET6;
    int ret = inet_pton(AF_INET6, addr_str, &dest->sin6_addr);
    if (ret != 1)
    {
        if (ret == 0)
        {
            fprintf(stderr, "Invalid IPv6 address format: %s\n", addr_str);
        }
        else
        {
            perror("inet_pton IPv6");
        }
        return -1;
    }
    return 0;
}

static inline int is_ipv6(const char *ip_str)
{
    return strchr(ip_str, ':') != NULL;
}

static inline int create_ipv6_raw_socket_client(int protocol, const char *group_addr, int verbose)
{
    int sockfd = socket(AF_INET6, SOCK_RAW, protocol);
    if (sockfd < 0)
    {
        perror("Failed to create IPv6 raw socket");
        return -1;
    }

    int buf_size = 16 * 1024 * 1024; // 16MB
    if (setsockopt(sockfd, SOL_SOCKET, SO_RCVBUF, &buf_size, sizeof(buf_size)) < 0)
    {
        perror("Failed to set SO_RCVBUF");
    }
    if (setsockopt(sockfd, SOL_SOCKET, SO_SNDBUF, &buf_size, sizeof(buf_size)) < 0)
    {
        perror("Failed to set SO_SNDBUF");
    }

    if (group_addr)
    {
        struct ipv6_mreq mreq;
        if (inet_pton(AF_INET6, group_addr, &mreq.ipv6mr_multiaddr) != 1)
        {
            fprintf(stderr, "Invalid IPv6 multicast address: %s\n", group_addr);
            close(sockfd);
            return -1;
        }
        mreq.ipv6mr_interface = 0; // Automatic interface selection

        if (setsockopt(sockfd, IPPROTO_IPV6, IPV6_ADD_MEMBERSHIP, &mreq, sizeof(mreq)) < 0)
        {
            perror("Failed to join multicast group");
            close(sockfd);
            return -1;
        }

        if (verbose)
        {
            printf("Created IPv6 raw socket with protocol %d (16MB buffers, joined multicast %s)\n",
                   protocol, group_addr);
        }
    }
    else
    {
        if (verbose)
        {
            printf("Created IPv6 raw socket with protocol %d (16MB buffers, no multicast join)\n", protocol);
        }
    }

    return sockfd;
}



#define create_ipv6_raw_socket_default(protocol) \
    create_ipv6_raw_socket(protocol, 1)

#define create_ipv6_raw_socket_client_default(protocol, group_addr) \
    create_ipv6_raw_socket_client(protocol, group_addr, 1)

#define create_ipv6_raw_socket_test(protocol) \
    create_ipv6_raw_socket(protocol, 0)

#define create_ipv6_raw_socket_client_test(protocol, group_addr) \
    create_ipv6_raw_socket_client(protocol, group_addr, 0)


#endif