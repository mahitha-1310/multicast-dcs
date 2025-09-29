#include "include/test_common.h"
#include "include/mdcs_test.h"
#include "include/test_utils.h"
#include <errno.h>
#include <time.h>

DEFINE_PARTICIPANT_TYPE(peer_t)

static peer_t peers[MAX_ENTRIES];
static int peer_count = 0;

int send_mcds_test_response(int sockfd, const struct sockaddr_in6 *dest_addr,
                            MCDS_T response, uint32_t sequence, uint64_t timestamp)
{
    mcds_test packet = {
        .state = response,
        .sequence = sequence,
        .timestamp = timestamp};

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
    test_config_t config;
    if (init_test_config(&config, argc, argv, "RP_GROUP_ADDRESS") < 0)
    {
        return EXIT_FAILURE;
    }

    while (1)
    {
        struct sockaddr_in6 src_addr = {};
        char src_ip[INET6_ADDRSTRLEN] = {};
        mcds_test msg = {};

        if (recv_mcds_test_message(config.sockfd, &msg, &src_addr, src_ip, sizeof(src_ip)) < 0)
        {
            continue;
        }

        if (msg.state == JOIN)
        {
            MCDS_T response = process_worst_case_join_userspace(
                peers, &peer_count, sizeof(peer_t), &src_addr, src_ip, MAX_ENTRIES);

            // Get timestamp after expensive operations
            struct timespec ts;
            clock_gettime(CLOCK_MONOTONIC, &ts);
            uint64_t response_timestamp = (uint64_t)ts.tv_sec * 1000000000ULL + (uint64_t)ts.tv_nsec;

            send_mcds_test_response(config.sockfd, &src_addr, response,
                                    msg.sequence, response_timestamp);
        }
    }

    close(config.sockfd);
    return EXIT_SUCCESS;
}