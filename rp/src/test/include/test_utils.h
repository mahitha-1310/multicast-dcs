#ifndef TEST_UTILS_H
#define TEST_UTILS_H

#include "mcds_test.h"
#include "statistics.h"
#include <sys/socket.h>
#include <netinet/in.h>
#include <stdint.h>
#include <time.h>
#include <pthread.h>

// Send functions for sequenced packets
int send_mcds_test_packet(int sockfd, const struct sockaddr_in6 *dest_addr, 
                         MCDS_T state, uint32_t sequence, uint64_t timestamp);

// Receive functions for sequenced packets  
int recv_mcds_test_packet(int sockfd, struct sockaddr_in6 *src_addr,
                         mcds_test *packet);

// Legacy sequence tracking structure
typedef struct {
    uint32_t sent_sequence;
    uint32_t received_sequence;
    uint64_t total_sent;
    uint64_t total_received;
    uint64_t total_rtt_ns;
    uint64_t min_rtt_ns;
    uint64_t max_rtt_ns;
} sequence_stats;

typedef struct {
    uint32_t sent_sequence;
    uint32_t received_sequence;
    uint64_t total_sent;
    uint64_t total_received;
    uint64_t total_rtt_ns;
    uint64_t min_rtt_ns;
    uint64_t max_rtt_ns;
    
    advanced_statistics_t *advanced_stats;  // Pointer to detailed statistics
    int use_advanced_stats;                 // Flag to enable advanced calculation
    
    pthread_mutex_t stats_mutex;
} enhanced_sequence_stats;

// Legacy function declarations
void init_sequence_stats(sequence_stats *stats);
void update_sequence_stats(sequence_stats *stats, uint32_t sent_seq, uint32_t recv_seq, uint64_t rtt_ns);
void print_sequence_stats(const sequence_stats *stats);

// Enhanced function declarations
int init_enhanced_sequence_stats(enhanced_sequence_stats *stats, int enable_advanced);
void cleanup_enhanced_sequence_stats(enhanced_sequence_stats *stats);
int update_enhanced_sequence_stats(enhanced_sequence_stats *stats, uint32_t sent_seq, uint32_t recv_seq, uint64_t rtt_ns);
void record_enhanced_timeout(enhanced_sequence_stats *stats);
int finalize_enhanced_statistics(enhanced_sequence_stats *stats);
void print_enhanced_sequence_stats(const enhanced_sequence_stats *stats, uint64_t baseline_rtt_ns);
void write_enhanced_sequence_stats_file(FILE *file, const enhanced_sequence_stats *stats, uint64_t baseline_rtt_ns);

// Conversion functions between legacy and enhanced structures
void convert_to_enhanced_stats(const sequence_stats *legacy, enhanced_sequence_stats *enhanced);
void convert_from_enhanced_stats(const enhanced_sequence_stats *enhanced, sequence_stats *legacy);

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

// Static inline implementations

static inline int send_mcds_test_packet(int sockfd, const struct sockaddr_in6 *dest_addr, 
                                       MCDS_T state, uint32_t sequence, uint64_t timestamp) {
    mcds_test packet = {
        .state = state,
        .sequence = sequence,
        .timestamp = timestamp
    };
    
    return sendto(sockfd, &packet, sizeof(packet), 0,
                  (const struct sockaddr *)dest_addr, sizeof(*dest_addr));
}

static inline int recv_mcds_test_packet(int sockfd, struct sockaddr_in6 *src_addr,
                                       mcds_test *packet) {
    socklen_t addr_len = sizeof(*src_addr);
    return recvfrom(sockfd, packet, sizeof(*packet), 0,
                    (struct sockaddr *)src_addr, &addr_len);
}

static inline void init_sequence_stats(sequence_stats *stats) {
    memset(stats, 0, sizeof(*stats));
    stats->min_rtt_ns = UINT64_MAX;
    stats->max_rtt_ns = 0;
}

static inline void update_sequence_stats(sequence_stats *stats, uint32_t sent_seq, uint32_t recv_seq, uint64_t rtt_ns) {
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

static inline void print_sequence_stats(const sequence_stats *stats) {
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

// Enhanced sequence stats implementation
static inline int init_enhanced_sequence_stats(enhanced_sequence_stats *stats, int enable_advanced) {
    if (!stats) return -1;
    
    memset(stats, 0, sizeof(*stats));
    stats->min_rtt_ns = UINT64_MAX;
    stats->max_rtt_ns = 0;
    stats->use_advanced_stats = enable_advanced;
    
    if (pthread_mutex_init(&stats->stats_mutex, NULL) != 0) {
        return -1;
    }
    
    if (enable_advanced) {
        stats->advanced_stats = malloc(sizeof(advanced_statistics_t));
        if (!stats->advanced_stats) {
            pthread_mutex_destroy(&stats->stats_mutex);
            return -1;
        }
        
        if (init_advanced_statistics(stats->advanced_stats, DEFAULT_INITIAL_CAPACITY) != 0) {
            free(stats->advanced_stats);
            stats->advanced_stats = NULL;
            pthread_mutex_destroy(&stats->stats_mutex);
            return -1;
        }
    }
    
    return 0;
}

static inline void cleanup_enhanced_sequence_stats(enhanced_sequence_stats *stats) {
    if (!stats) return;
    
    if (stats->advanced_stats) {
        cleanup_advanced_statistics(stats->advanced_stats);
        free(stats->advanced_stats);
        stats->advanced_stats = NULL;
    }
    
    pthread_mutex_destroy(&stats->stats_mutex);
}

static inline int update_enhanced_sequence_stats(enhanced_sequence_stats *stats, uint32_t sent_seq, uint32_t recv_seq, uint64_t rtt_ns) {
    if (!stats) return -1;
    
    pthread_mutex_lock(&stats->stats_mutex);
    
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
        
        // Add to advanced statistics if enabled
        if (stats->use_advanced_stats && stats->advanced_stats) {
            add_rtt_sample(stats->advanced_stats, rtt_ns);
        }
    }
    
    stats->sent_sequence = sent_seq;
    stats->received_sequence = recv_seq;
    
    pthread_mutex_unlock(&stats->stats_mutex);
    return 0;
}

static inline void record_enhanced_timeout(enhanced_sequence_stats *stats) {
    if (!stats) return;
    
    pthread_mutex_lock(&stats->stats_mutex);
    
    if (stats->use_advanced_stats && stats->advanced_stats) {
        record_timeout_failure(stats->advanced_stats);
    }
    
    pthread_mutex_unlock(&stats->stats_mutex);
}

static inline int finalize_enhanced_statistics(enhanced_sequence_stats *stats) {
    if (!stats || !stats->use_advanced_stats || !stats->advanced_stats) {
        return 0;  // No advanced stats to calculate
    }
    
    return calculate_advanced_statistics(stats->advanced_stats);
}

static inline void print_enhanced_sequence_stats(const enhanced_sequence_stats *stats, uint64_t baseline_rtt_ns) {
    if (!stats) return;
    
    printf("=== Enhanced Sequence Statistics ===\n");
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
    
    if (stats->use_advanced_stats && stats->advanced_stats && stats->advanced_stats->is_calculated) {
        print_advanced_statistics(stats->advanced_stats, baseline_rtt_ns);
    }
}

static inline void write_enhanced_sequence_stats_file(FILE *file, const enhanced_sequence_stats *stats, uint64_t baseline_rtt_ns) {
    if (!file || !stats) return;
    
    fprintf(file, "=== Enhanced Sequence Statistics ===\n");
    fprintf(file, "Total sent: %lu\n", stats->total_sent);
    fprintf(file, "Total received: %lu\n", stats->total_received);
    fprintf(file, "Loss rate: %.2f%%\n", 
            stats->total_sent > 0 ? 
            ((double)(stats->total_sent - stats->total_received) / stats->total_sent) * 100.0 : 0.0);
    
    if (stats->total_received > 0) {
        fprintf(file, "Average RTT: %.2f μs\n", 
                (double)stats->total_rtt_ns / stats->total_received / 1000.0);
        fprintf(file, "Min RTT: %.2f μs\n", (double)stats->min_rtt_ns / 1000.0);
        fprintf(file, "Max RTT: %.2f μs\n", (double)stats->max_rtt_ns / 1000.0);
    }
    
    fprintf(file, "Last sent sequence: %u\n", stats->sent_sequence);
    fprintf(file, "Last received sequence: %u\n", stats->received_sequence);
    
    if (stats->use_advanced_stats && stats->advanced_stats && stats->advanced_stats->is_calculated) {
        write_advanced_statistics_file(file, stats->advanced_stats, baseline_rtt_ns);
    }
}

static inline void convert_to_enhanced_stats(const sequence_stats *legacy, enhanced_sequence_stats *enhanced) {
    if (!legacy || !enhanced) return;
    
    enhanced->sent_sequence = legacy->sent_sequence;
    enhanced->received_sequence = legacy->received_sequence;
    enhanced->total_sent = legacy->total_sent;
    enhanced->total_received = legacy->total_received;
    enhanced->total_rtt_ns = legacy->total_rtt_ns;
    enhanced->min_rtt_ns = legacy->min_rtt_ns;
    enhanced->max_rtt_ns = legacy->max_rtt_ns;
    enhanced->use_advanced_stats = 0;  // Disabled by default in conversion
    enhanced->advanced_stats = NULL;
}

static inline void convert_from_enhanced_stats(const enhanced_sequence_stats *enhanced, sequence_stats *legacy) {
    if (!enhanced || !legacy) return;
    
    legacy->sent_sequence = enhanced->sent_sequence;
    legacy->received_sequence = enhanced->received_sequence;
    legacy->total_sent = enhanced->total_sent;
    legacy->total_received = enhanced->total_received;
    legacy->total_rtt_ns = enhanced->total_rtt_ns;
    legacy->min_rtt_ns = enhanced->min_rtt_ns;
    legacy->max_rtt_ns = enhanced->max_rtt_ns;
}

#endif