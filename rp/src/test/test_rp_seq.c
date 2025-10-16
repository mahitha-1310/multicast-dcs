#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <errno.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include "include/mdcs_test.h"
#include "../../common/util.h"
#include "../../common/network.h"
#include "../../common/constants.h"
#include "../../interface/types.h"

DEFINE_PARTICIPANT_TYPE(peer_t)

static peer_t peers[MAX_ENTRIES];
static int peer_count = 0;

static int init_test_config(const char *config_file, const char **group_addr, int *sockfd)
{
    *group_addr = get_value_from_config(config_file, "RP_GROUP_ADDRESS");
    if (!*group_addr)
    {
        fprintf(stderr, "Failed to parse RP_GROUP_ADDRESS from config\n");
        return -1;
    }

    *sockfd = create_ipv6_raw_socket(IP_PORT);
    if (*sockfd < 0)
    {
        return -1;
    }

    printf("TEST RP STARTED: %s (max load simulation)\n", *group_addr);
    return 0;
}

static MCDS_T process_worst_case_join_userspace(
    void *peers_array, int *peer_count, size_t peer_size,
    struct sockaddr_in6 *src_addr, char *src_ip, int max_entries)
{
    struct in6_addr ip = src_addr->sin6_addr;
    uint32_t ifindex = src_addr->sin6_scope_id;
    time_t current_time = time(NULL);

    if (*peer_count >= max_entries)
    {
        return JOIN_DENIED;
    }

    char *peers = (char *)peers_array;
    int existing_idx = -1;

    for (int i = 0; i < *peer_count; i++)
    {
        struct in6_addr *peer_ip = (struct in6_addr *)(peers + i * peer_size);
        uint32_t *peer_ifindex = (uint32_t *)(peers + i * peer_size + sizeof(struct in6_addr));

        if (memcmp(peer_ip, &ip, sizeof(struct in6_addr)) == 0 && *peer_ifindex == ifindex)
        {
            existing_idx = i;
            break;
        }
    }

    char *new_peer = peers + (*peer_count) * peer_size;
    memcpy(new_peer, &ip, sizeof(struct in6_addr));
    memcpy(new_peer + sizeof(struct in6_addr), &ifindex, sizeof(uint32_t));
    memcpy(new_peer + sizeof(struct in6_addr) + sizeof(uint32_t), &current_time, sizeof(time_t));

    (*peer_count)++;

    (void)src_ip;
    (void)existing_idx;

    return JOIN_ACK;
}

int send_mcds_test_response(int sockfd, const struct sockaddr_in6 *dest_addr,
                            MCDS_T response, uint32_t sequence, uint64_t timestamp)
{
    (void)timestamp;

    mcds_test packet = {
        .state = response,
        .sequence = sequence};

    return sendto(sockfd, &packet, sizeof(packet), 0,
                  (const struct sockaddr *)dest_addr, sizeof(*dest_addr));
}

int recv_mcds_test_message(int sockfd, mcds_test *msg, struct sockaddr_in6 *src_addr,
                           char *src_ip, size_t src_ip_len)
{
    socklen_t addr_len = sizeof(*src_addr);
    ssize_t bytes_received = recvfrom(sockfd, msg, sizeof(*msg), 0,
                                      (struct sockaddr *)src_addr, &addr_len);

    if (bytes_received < 0)
    {
        if (errno != EAGAIN && errno != EWOULDBLOCK)
        {
            perror("recvfrom failed");
        }
        return -1;
    }

    if (bytes_received != sizeof(*msg))
    {
        printf("Expected %zu bytes, got %zd bytes\n", sizeof(*msg), bytes_received);
        return -1;
    }

    if (inet_ntop(AF_INET6, &src_addr->sin6_addr, src_ip, src_ip_len) == NULL)
    {
        perror("inet_ntop failed");
        return -1;
    }

    return 0;
}

int main(int argc, char *argv[])
{
    if (argc < 2)
    {
        fprintf(stderr, "Usage: %s <config_file>\n", argv[0]);
        return EXIT_FAILURE;
    }

    const char *group_addr;
    int sockfd;
    if (init_test_config(argv[1], &group_addr, &sockfd) < 0)
    {
        return EXIT_FAILURE;
    }

    while (1)
    {
        struct sockaddr_in6 src_addr = {};
        char src_ip[INET6_ADDRSTRLEN] = {};
        mcds_test msg = {};

        if (recv_mcds_test_message(sockfd, &msg, &src_addr, src_ip, sizeof(src_ip)) < 0)
        {
            continue;
        }

        if (msg.state == JOIN)
        {
            MCDS_T response = process_worst_case_join_userspace(
                peers, &peer_count, sizeof(peer_t), &src_addr, src_ip, MAX_ENTRIES);

            uint64_t response_timestamp = (uint64_t)time(NULL) * 1000000000ULL;
            send_mcds_test_response(sockfd, &src_addr, response,
                                    msg.sequence, response_timestamp);
        }
    }

    close(sockfd);
    return EXIT_SUCCESS;
}