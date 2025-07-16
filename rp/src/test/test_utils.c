#include "include/test_utils.h"
#include "../common/constants.h"
#include <string.h>
#include <unistd.h>
#include <time.h>
#include <stdio.h>
#include <limits.h>
#include <stdint.h>

int send_mcds_test_packet(int sockfd, const struct sockaddr_in6 *dest_addr, 
                         MCDS_T state, uint32_t sequence, uint64_t timestamp) {
    mcds_test packet = {
        .state = state,
        .sequence = sequence,
        .timestamp = timestamp
    };
    
    return sendto(sockfd, &packet, sizeof(packet), 0,
                  (const struct sockaddr *)dest_addr, sizeof(*dest_addr));
}

int recv_mcds_test_packet(int sockfd, struct sockaddr_in6 *src_addr,
                         mcds_test *packet) {
    socklen_t addr_len = sizeof(*src_addr);
    return recvfrom(sockfd, packet, sizeof(*packet), 0,
                    (struct sockaddr *)src_addr, &addr_len);
}

void init_sequence_stats(sequence_stats *stats) {
    memset(stats, 0, sizeof(*stats));
    stats->min_rtt_ns = UINT64_MAX;
    stats->max_rtt_ns = 0;
}

void update_sequence_stats(sequence_stats *stats, uint32_t sent_seq, uint32_t recv_seq, uint64_t rtt_ns) {
    if (recv_seq == 0) {
        // This is a send operation
        stats->total_sent++;
    } else {
        // This is a receive operation
        stats->total_received++;
        stats->total_rtt_ns += rtt_ns;
        
        if (rtt_ns < stats->min_rtt_ns) {
            stats->min_rtt_ns = rtt_ns;
        }
        if (rtt_ns > stats->max_rtt_ns) {
            stats->max_rtt_ns = rtt_ns;
        }
    }
    
    stats->sent_sequence = sent_seq;
    stats->received_sequence = recv_seq;
}

void print_sequence_stats(const sequence_stats *stats) {
    printf("=== Sequence Statistics ===\n");
    printf("Total sent: %lu\n", stats->total_sent);
    printf("Total received: %lu\n", stats->total_received);
    printf("Loss rate: %.2f%%\n", 
           stats->total_sent > 0 ? 
           ((double)(stats->total_sent - stats->total_received) / stats->total_sent) * 100.0 : 0.0);
    
    if (stats->total_received > 0) {
        printf("Average RTT: %.2f μs\n", 
               (double)stats->total_rtt_ns / stats->total_received / 1000.0);
        printf("Min RTT: %.2f μs\n", (double)stats->min_rtt_ns / 1000.0);
        printf("Max RTT: %.2f μs\n", (double)stats->max_rtt_ns / 1000.0);
    }
    
    printf("Last sent sequence: %u\n", stats->sent_sequence);
    printf("Last received sequence: %u\n", stats->received_sequence);
}