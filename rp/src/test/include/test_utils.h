#ifndef TEST_UTILS_H
#define TEST_UTILS_H

#include "mcds_test.h"
#include "statistics.h"
#include <sys/socket.h>
#include <netinet/in.h>
#include <stdint.h>
#include <time.h>
#include <pthread.h>


// Sequence entry status
typedef enum {
    SEQ_STATUS_SENT = 0,        // Packet sent, waiting for response
    SEQ_STATUS_RECEIVED = 1,    // Response received successfully
    SEQ_STATUS_TIMEOUT = 2,     // No response within timeout
    SEQ_STATUS_DUPLICATE = 3,   // Duplicate response received
    SEQ_STATUS_OUT_OF_ORDER = 4 // Response received out of order
} sequence_status_t;

// Individual sequence tracking entry
typedef struct {
    uint32_t sequence;          // Sequence number
    uint64_t send_timestamp;    // When packet was sent
    uint64_t recv_timestamp;    // When response was received (0 if not received)
    sequence_status_t status;   // Current status of this sequence
    uint64_t rtt_ns;           // Calculated RTT (0 if not received)
} sequence_entry_t;

// Enhanced sequence tracking with proper success/failure analysis
typedef struct {
    // Sequence tracking arrays
    sequence_entry_t *entries;  // Dynamic array of sequence entries
    size_t capacity;            // Allocated capacity
    size_t entry_count;         // Current number of entries
    
    // Sequence state
    uint32_t next_send_seq;     // Next sequence number to send  
    uint32_t highest_recv_seq;  // Highest sequence number received
    
    // Success/failure counters
    uint32_t successful_sequences;  // Sequences with successful round-trip
    uint32_t failed_sequences;      // Sequences that timed out
    uint32_t out_of_order_count;    // Responses received out of order
    uint32_t duplicate_count;       // Duplicate responses received
    
    // Gap analysis (filled during finalization)
    uint32_t *missing_sequences;    // Array of missing sequence numbers
    size_t missing_count;           // Number of missing sequences
    
    // Performance metrics (only for successful sequences)
    uint64_t successful_rtt_sum;    // Sum of RTTs for successful sequences
    uint64_t min_successful_rtt;    // Minimum RTT among successful sequences
    uint64_t max_successful_rtt;    // Maximum RTT among successful sequences
    
    // Legacy compatibility fields
    uint32_t sent_sequence;         // Last sent sequence number
    uint32_t received_sequence;     // Last received sequence number
    uint64_t total_sent;            // Total packets sent
    uint64_t total_received;        // Total packets received
    uint64_t total_rtt_ns;          // Total RTT for average calculation
    uint64_t min_rtt_ns;            // Minimum RTT
    uint64_t max_rtt_ns;            // Maximum RTT
    
    // Thread synchronization
    pthread_mutex_t seq_mutex;
} sequence_stats;

typedef struct {
    sequence_stats *seq_stats;
    advanced_statistics_t *advanced_stats;  // Pointer to detailed statistics
    int use_advanced_stats;                 // Flag to enable advanced calculation
    
    // Legacy compatibility fields (duplicated for direct access)
    uint32_t sent_sequence;         // Last sent sequence number
    uint32_t received_sequence;     // Last received sequence number
    uint64_t total_sent;            // Total packets sent
    uint64_t total_received;        // Total packets received
    uint64_t total_rtt_ns;          // Total RTT for average calculation
    uint64_t min_rtt_ns;            // Minimum RTT
    uint64_t max_rtt_ns;            // Maximum RTT
    
    // Thread synchronization
    pthread_mutex_t stats_mutex;
} enhanced_sequence_stats;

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

static inline int init_sequence_stats(sequence_stats *stats) {
    if (!stats) return -1;
    
    memset(stats, 0, sizeof(*stats));
    
    // Initialize sequence tracking arrays
    stats->capacity = 1000;  // Initial capacity
    stats->entries = malloc(stats->capacity * sizeof(sequence_entry_t));
    if (!stats->entries) {
        return -1;
    }
    
    stats->missing_sequences = malloc(stats->capacity * sizeof(uint32_t));
    if (!stats->missing_sequences) {
        free(stats->entries);
        return -1;
    }
    
    // Initialize performance metrics
    stats->min_successful_rtt = UINT64_MAX;
    stats->max_successful_rtt = 0;
    stats->next_send_seq = 1;  // Start sequence numbers at 1
    
    // Initialize legacy compatibility fields
    stats->min_rtt_ns = UINT64_MAX;
    stats->max_rtt_ns = 0;
    
    // Initialize mutex
    if (pthread_mutex_init(&stats->seq_mutex, NULL) != 0) {
        free(stats->entries);
        free(stats->missing_sequences);
        return -1;
    }
    
    return 0;
}

static inline void cleanup_sequence_stats(sequence_stats *stats) {
    if (!stats) return;
    
    pthread_mutex_lock(&stats->seq_mutex);
    
    if (stats->entries) {
        free(stats->entries);
        stats->entries = NULL;
    }
    
    if (stats->missing_sequences) {
        free(stats->missing_sequences);
        stats->missing_sequences = NULL;
    }
    
    stats->capacity = 0;
    stats->entry_count = 0;
    stats->missing_count = 0;
    
    pthread_mutex_unlock(&stats->seq_mutex);
    pthread_mutex_destroy(&stats->seq_mutex);
}

static inline uint32_t get_next_sequence_number(sequence_stats *stats) {
    if (!stats) return 0;
    
    pthread_mutex_lock(&stats->seq_mutex);
    uint32_t seq = stats->next_send_seq++;
    pthread_mutex_unlock(&stats->seq_mutex);
    
    return seq;
}

static inline int track_sent_sequence(sequence_stats *stats, uint32_t seq, uint64_t timestamp) {
    if (!stats) return -1;
    
    pthread_mutex_lock(&stats->seq_mutex);
    
    // Expand array if needed
    if (stats->entry_count >= stats->capacity) {
        size_t new_capacity = stats->capacity * 2;
        sequence_entry_t *new_entries = realloc(stats->entries, new_capacity * sizeof(sequence_entry_t));
        if (!new_entries) {
            pthread_mutex_unlock(&stats->seq_mutex);
            return -1;
        }
        stats->entries = new_entries;
        stats->capacity = new_capacity;
        
        // Also expand missing sequences array
        uint32_t *new_missing = realloc(stats->missing_sequences, new_capacity * sizeof(uint32_t));
        if (!new_missing) {
            pthread_mutex_unlock(&stats->seq_mutex);
            return -1;
        }
        stats->missing_sequences = new_missing;
    }
    
    // Add new entry
    sequence_entry_t *entry = &stats->entries[stats->entry_count++];
    entry->sequence = seq;
    entry->send_timestamp = timestamp;
    entry->recv_timestamp = 0;
    entry->status = SEQ_STATUS_SENT;
    entry->rtt_ns = 0;
    
    pthread_mutex_unlock(&stats->seq_mutex);
    return 0;
}

static inline int track_received_sequence(sequence_stats *stats, uint32_t seq, uint64_t timestamp) {
    if (!stats) return -1;
    
    pthread_mutex_lock(&stats->seq_mutex);
    
    // Find corresponding sent entry
    sequence_entry_t *entry = NULL;
    for (size_t i = 0; i < stats->entry_count; i++) {
        if (stats->entries[i].sequence == seq) {
            entry = &stats->entries[i];
            break;
        }
    }
    
    if (!entry) {
        // Unexpected sequence number (no corresponding send)
        pthread_mutex_unlock(&stats->seq_mutex);
        return -1;
    }
    
    // Check for duplicate
    if (entry->status == SEQ_STATUS_RECEIVED) {
        stats->duplicate_count++;
        entry->status = SEQ_STATUS_DUPLICATE;
        pthread_mutex_unlock(&stats->seq_mutex);
        return 0;
    }
    
    // Check for out-of-order
    if (seq < stats->highest_recv_seq) {
        stats->out_of_order_count++;
        entry->status = SEQ_STATUS_OUT_OF_ORDER;
    } else {
        stats->highest_recv_seq = seq;
        entry->status = SEQ_STATUS_RECEIVED;
    }
    
    // Calculate RTT
    entry->recv_timestamp = timestamp;
    entry->rtt_ns = timestamp - entry->send_timestamp;
    
    // Update success metrics
    if (entry->status == SEQ_STATUS_RECEIVED) {
        stats->successful_sequences++;
        stats->successful_rtt_sum += entry->rtt_ns;
        
        if (entry->rtt_ns < stats->min_successful_rtt) {
            stats->min_successful_rtt = entry->rtt_ns;
        }
        if (entry->rtt_ns > stats->max_successful_rtt) {
            stats->max_successful_rtt = entry->rtt_ns;
        }
    }
    
    pthread_mutex_unlock(&stats->seq_mutex);
    return 0;
}

static inline int finalize_sequence_analysis(sequence_stats *stats) {
    if (!stats) return -1;
    
    pthread_mutex_lock(&stats->seq_mutex);
    
    // Mark timeouts and identify missing sequences
    stats->missing_count = 0;
    for (size_t i = 0; i < stats->entry_count; i++) {
        if (stats->entries[i].status == SEQ_STATUS_SENT) {
            stats->entries[i].status = SEQ_STATUS_TIMEOUT;
            stats->failed_sequences++;
            stats->missing_sequences[stats->missing_count++] = stats->entries[i].sequence;
        }
    }
    
    pthread_mutex_unlock(&stats->seq_mutex);
    return 0;
}

static inline void print_detailed_sequence_analysis(const sequence_stats *stats) {
    if (!stats) return;
    
    printf("=== Detailed Sequence Analysis ===\n");
    printf("Total sequences tracked: %zu\n", stats->entry_count);
    printf("Successful sequences: %u\n", stats->successful_sequences);
    printf("Failed sequences (timeout): %u\n", stats->failed_sequences);
    printf("Out-of-order sequences: %u\n", stats->out_of_order_count);
    printf("Duplicate sequences: %u\n", stats->duplicate_count);
    
    double success_rate = stats->entry_count > 0 ? 
        (double)stats->successful_sequences / stats->entry_count * 100.0 : 0.0;
    printf("Success rate: %.2f%%\n", success_rate);
    
    if (stats->successful_sequences > 0) {
        double avg_rtt = (double)stats->successful_rtt_sum / stats->successful_sequences;
        printf("Average successful RTT: %.2f μs\n", avg_rtt / 1000.0);
        printf("Min successful RTT: %.2f μs\n", (double)stats->min_successful_rtt / 1000.0);
        printf("Max successful RTT: %.2f μs\n", (double)stats->max_successful_rtt / 1000.0);
    }
    
    if (stats->missing_count > 0) {
        printf("Missing sequences (%zu): ", stats->missing_count);
        for (size_t i = 0; i < stats->missing_count && i < 10; i++) {
            printf("%u ", stats->missing_sequences[i]);
        }
        if (stats->missing_count > 10) {
            printf("... (and %zu more)", stats->missing_count - 10);
        }
        printf("\n");
    }
}

// Legacy compatibility function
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
    if (!stats) return;
    
    printf("=== Sequence-Based Performance Statistics ===\n");
    printf("Total sequences sent: %zu\n", stats->entry_count);
    printf("Successful sequences: %u\n", stats->successful_sequences);
    printf("Failed sequences: %u\n", stats->failed_sequences);
    printf("Out-of-order: %u\n", stats->out_of_order_count);
    printf("Duplicates: %u\n", stats->duplicate_count);
    
    double success_rate = stats->entry_count > 0 ? 
        (double)stats->successful_sequences / stats->entry_count * 100.0 : 0.0;
    double failure_rate = 100.0 - success_rate;
    printf("Success rate: %.2f%%\n", success_rate);
    printf("Failure rate: %.2f%%\n", failure_rate);
    
    if (stats->successful_sequences > 0) {
        double avg_rtt = (double)stats->successful_rtt_sum / stats->successful_sequences;
        printf("Average RTT (successful only): %.2f μs\n", avg_rtt / 1000.0);
        printf("Min RTT: %.2f μs\n", (double)stats->min_successful_rtt / 1000.0);
        printf("Max RTT: %.2f μs\n", (double)stats->max_successful_rtt / 1000.0);
    } else {
        printf("No successful round-trips recorded\n");
    }
    
    printf("Next sequence to send: %u\n", stats->next_send_seq);
    printf("Highest received sequence: %u\n", stats->highest_recv_seq);
}

// Enhanced sequence stats implementation
static inline int init_enhanced_sequence_stats(enhanced_sequence_stats *stats, int enable_advanced) {
    if (!stats) return -1;
    
    memset(stats, 0, sizeof(*stats));
    stats->use_advanced_stats = enable_advanced;
    
    // Initialize legacy compatibility fields
    stats->min_rtt_ns = UINT64_MAX;
    stats->max_rtt_ns = 0;
    
    // Initialize core sequence tracking
    stats->seq_stats = malloc(sizeof(sequence_stats));
    if (!stats->seq_stats) {
        return -1;
    }
    
    if (init_sequence_stats(stats->seq_stats) != 0) {
        free(stats->seq_stats);
        return -1;
    }
    
    // Initialize advanced statistics if requested
    if (enable_advanced) {
        stats->advanced_stats = malloc(sizeof(advanced_statistics_t));
        if (!stats->advanced_stats) {
            cleanup_sequence_stats(stats->seq_stats);
            free(stats->seq_stats);
            return -1;
        }
        
        if (init_advanced_statistics(stats->advanced_stats, DEFAULT_INITIAL_CAPACITY) != 0) {
            free(stats->advanced_stats);
            cleanup_sequence_stats(stats->seq_stats);
            free(stats->seq_stats);
            return -1;
        }
    }
    
    // Initialize mutex
    if (pthread_mutex_init(&stats->stats_mutex, NULL) != 0) {
        if (stats->advanced_stats) {
            cleanup_advanced_statistics(stats->advanced_stats);
            free(stats->advanced_stats);
        }
        cleanup_sequence_stats(stats->seq_stats);
        free(stats->seq_stats);
        return -1;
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
    
    if (stats->seq_stats) {
        cleanup_sequence_stats(stats->seq_stats);
        free(stats->seq_stats);
        stats->seq_stats = NULL;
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