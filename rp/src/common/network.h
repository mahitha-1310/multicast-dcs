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

static inline int create_ipv6_raw_socket(int protocol)
{
    int sockfd = socket(AF_INET6, SOCK_RAW, protocol);
    if (sockfd < 0)
    {
        perror("Failed to create IPv6 raw socket");
        return -1;
    }

    int buf_size = 16 * 1024 * 1024;
    if (setsockopt(sockfd, SOL_SOCKET, SO_RCVBUF, &buf_size, sizeof(buf_size)) < 0)
    {
        perror("Failed to set SO_RCVBUF");
    }
    if (setsockopt(sockfd, SOL_SOCKET, SO_SNDBUF, &buf_size, sizeof(buf_size)) < 0)
    {
        perror("Failed to set SO_SNDBUF");
    }

    int loop = 0;
    if (setsockopt(sockfd, IPPROTO_IPV6, IPV6_MULTICAST_LOOP, &loop, sizeof(loop)) < 0)
    {
        perror("Failed to disable IPV6_MULTICAST_LOOP");
    }

    printf("Created IPv6 raw socket with protocol %d (16MB buffers, loopback disabled)\n", protocol);
    return sockfd;
}

static inline int bind_ipv6_raw_socket(int sockfd, const char *local_addr)
{
    if (!local_addr)
    {
        return 0;
    }

    struct sockaddr_in6 local = {0};
    local.sin6_family = AF_INET6;
    if (inet_pton(AF_INET6, local_addr, &local.sin6_addr) != 1)
    {
        fprintf(stderr, "Invalid IPv6 bind address: %s\n", local_addr);
        return -1;
    }

    if (bind(sockfd, (const struct sockaddr *)&local, sizeof(local)) < 0)
    {
        if (errno == EADDRNOTAVAIL)
        {
            char cmd[256];
            int n = snprintf(cmd, sizeof(cmd),
                             "ip -6 addr add %s/128 dev lo >/dev/null 2>&1", local_addr);
            if (n > 0 && (size_t)n < sizeof(cmd))
            {
                int rc = system(cmd);
                (void)rc;
                if (bind(sockfd, (const struct sockaddr *)&local, sizeof(local)) == 0)
                {
                    printf("Assigned %s to lo and bound IPv6 raw socket\n", local_addr);
                    return 0;
                }
            }
        }
        perror("Failed to bind IPv6 raw socket");
        return -1;
    }

    printf("Bound IPv6 raw socket to %s\n", local_addr);
    return 0;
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

static inline int create_ipv6_raw_socket_client(int protocol, const char *group_addr)
{
    int sockfd = socket(AF_INET6, SOCK_RAW, protocol);
    if (sockfd < 0)
    {
        perror("Failed to create IPv6 raw socket");
        return -1;
    }

    int buf_size = 16 * 1024 * 1024;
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
        mreq.ipv6mr_interface = 0;

        if (setsockopt(sockfd, IPPROTO_IPV6, IPV6_ADD_MEMBERSHIP, &mreq, sizeof(mreq)) < 0)
        {
            perror("Failed to join multicast group");
            close(sockfd);
            return -1;
        }
    }

    return sockfd;
}

static inline int create_ipv6_raw_socket_bound(int protocol, const char *local_addr)
{
    int sockfd = create_ipv6_raw_socket(protocol);
    if (sockfd < 0)
    {
        return -1;
    }

    if (bind_ipv6_raw_socket(sockfd, local_addr) < 0)
    {
        close(sockfd);
        return -1;
    }

    return sockfd;
}

#endif