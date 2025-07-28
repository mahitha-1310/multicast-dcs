#include "include/test_common.h"

DEFINE_PARTICIPANT_TYPE(peer_t)

static peer_t peers[MAX_ENTRIES];
static int peer_count = 0;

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
        mcds_i *msg = NULL;

        if (recv_mcds_message(config.sockfd, &msg, &src_addr, src_ip, sizeof(src_ip), 0) < 0)
        {
            continue;
        }

        if (msg->state == JOIN)
        {
            MCDS_T response = process_worst_case_join_userspace(
                peers, &peer_count, sizeof(peer_t), &src_addr, src_ip, MAX_ENTRIES);
            
            send_mcds_message(config.sockfd, &src_addr, response, src_ip, 0);
        }
        else if (msg->state == DATA_PLANE)
        {
            // Use common fanout function for test RP with peer validation
            fanout_data_plane(config.sockfd, msg, &src_addr, src_ip, config.group_addr, 0,
                             peers, &peer_count, sizeof(peer_t));
        }
    }

    close(config.sockfd);
    return EXIT_SUCCESS;
}