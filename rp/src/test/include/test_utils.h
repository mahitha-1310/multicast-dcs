#ifndef TEST_UTILS_H
#define TEST_UTILS_H

#include "mcds_test.h"
#include <sys/socket.h>
#include <netinet/in.h>
#include <stdint.h>
#include <time.h>

// Send functions for sequenced packets
int send_mcds_test_packet(int sockfd, const struct sockaddr_in6 *dest_addr, 
                         MCDS_T state, uint32_t sequence, uint64_t timestamp);

// Receive functions for sequenced packets  
int recv_mcds_test_packet(int sockfd, struct sockaddr_in6 *src_addr,
                         mcds_test *packet);

// Utility functions for sequence tracking
typedef struct {
    uint32_t sent_sequence;
    uint32_t received_sequence;
    uint64_t total_sent;
    uint64_t total_received;
    uint64_t total_rtt_ns;
    uint64_t min_rtt_ns;
    uint64_t max_rtt_ns;
} sequence_stats;

void init_sequence_stats(sequence_stats *stats);
void update_sequence_stats(sequence_stats *stats, uint32_t sent_seq, uint32_t recv_seq, uint64_t rtt_ns);
void print_sequence_stats(const sequence_stats *stats);

// Time calculation utilities for performance testing
static inline double timespec_diff_ms(struct timespec *start, struct timespec *end)
{
  double diff_sec = end->tv_sec - start->tv_sec;
  double diff_nsec = end->tv_nsec - start->tv_nsec;
  return (diff_sec * 1000.0) + (diff_nsec / 1000000.0);
}

static inline uint64_t timespec_diff_ns(struct timespec *start, struct timespec *end)
{
  uint64_t diff_sec = end->tv_sec - start->tv_sec;
  uint64_t diff_nsec = end->tv_nsec - start->tv_nsec;
  return (diff_sec * 1000000000ULL) + diff_nsec;
}

static inline uint64_t timespec_to_ns(struct timespec *ts)
{
  return (uint64_t)ts->tv_sec * 1000000000ULL + (uint64_t)ts->tv_nsec;
}

#endif