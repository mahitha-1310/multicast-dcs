#ifndef TEST_STATISTICS_H
#define TEST_STATISTICS_H

#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <math.h>
#include <string.h>
#include <pthread.h>

typedef struct {
    // Sample storage (dynamic array)
    uint64_t *rtt_samples;        // All RTT samples for distribution analysis
    size_t sample_count;          // Current number of samples
    size_t sample_capacity;       // Allocated capacity
    
    // Basic statistics (calculated during collection)
    uint64_t sum_rtt_ns;          // Sum for mean calculation
    uint64_t sum_squares_ns;      // Sum of squares for variance
    uint64_t min_rtt_ns;
    uint64_t max_rtt_ns;
    
    // Advanced calculated metrics
    double mean_rtt_ns;           // Arithmetic mean
    double variance_ns;           // Sample variance
    double std_deviation_ns;      // Standard deviation
    double coefficient_of_variation; // std_dev / mean (consistency metric)
    
    // Distribution metrics
    uint64_t median_rtt_ns;       // 50th percentile (robust central tendency)
    uint64_t mode_rtt_ns;         // Most frequent RTT value
    uint64_t percentile_90_ns;    // 90th percentile
    uint64_t percentile_95_ns;    // 95th percentile (high-load boundary)
    uint64_t percentile_99_ns;    // 99th percentile (outlier threshold)
    
    // Outlier analysis
    uint32_t outlier_count;       // Samples > 3 standard deviations from mean
    double outlier_percentage;    // Percentage of outliers
    
    // Internal failure tracking (no external dependencies)
    uint32_t timeout_failures;   // Requests with no response
    
    // Performance consistency metrics
    double jitter_ns;             // Mean absolute deviation from median
    uint32_t mode_frequency;      // How often the mode occurs
    
    // Internal state
    int is_calculated;            // Flag indicating if advanced metrics are computed
    pthread_mutex_t stats_mutex;  // Thread-safe updates
} advanced_statistics_t;

// Histogram structure for mode calculation
typedef struct {
    uint64_t bucket_start_ns;     // Bucket range start (inclusive)
    uint64_t bucket_end_ns;       // Bucket range end (exclusive)
    uint32_t frequency;           // Number of samples in this bucket
} histogram_bucket_t;

typedef struct {
    histogram_bucket_t *buckets;
    size_t bucket_count;
    uint64_t bucket_width_ns;     // Width of each bucket
} histogram_t;

// Function declarations

/**
 * Initialize advanced statistics structure
 * @param stats Pointer to statistics structure
 * @param initial_capacity Initial capacity for sample storage
 * @return 0 on success, -1 on failure
 */
int init_advanced_statistics(advanced_statistics_t *stats, size_t initial_capacity);

/**
 * Clean up and free advanced statistics structure
 * @param stats Pointer to statistics structure
 */
void cleanup_advanced_statistics(advanced_statistics_t *stats);

/**
 * Add a new RTT sample (thread-safe)
 * @param stats Pointer to statistics structure
 * @param rtt_ns RTT sample in nanoseconds
 * @return 0 on success, -1 on failure
 */
int add_rtt_sample(advanced_statistics_t *stats, uint64_t rtt_ns);

/**
 * Record a timeout failure (thread-safe)
 * @param stats Pointer to statistics structure
 */
void record_timeout_failure(advanced_statistics_t *stats);

/**
 * Calculate all advanced statistics (call after data collection complete)
 * This function performs sorting and intensive calculations
 * @param stats Pointer to statistics structure
 * @return 0 on success, -1 on failure
 */
int calculate_advanced_statistics(advanced_statistics_t *stats);

/**
 * Calculate percentile from sorted array
 * @param sorted_samples Sorted array of RTT samples
 * @param count Number of samples
 * @param percentile Percentile to calculate (0.0 to 1.0)
 * @return Percentile value in nanoseconds
 */
uint64_t calculate_percentile(const uint64_t *sorted_samples, size_t count, double percentile);

/**
 * Calculate mode using histogram approach
 * @param samples Array of RTT samples
 * @param count Number of samples
 * @param bucket_width_ns Width of histogram buckets in nanoseconds
 * @return Mode value (midpoint of most frequent bucket)
 */
uint64_t calculate_mode_histogram(const uint64_t *samples, size_t count, uint64_t bucket_width_ns);

/**
 * Print comprehensive statistics to console
 * @param stats Pointer to calculated statistics structure
 * @param baseline_rtt_ns Baseline RTT for adjustment (0 for no adjustment)
 */
void print_advanced_statistics(const advanced_statistics_t *stats, uint64_t baseline_rtt_ns);

/**
 * Write comprehensive statistics to file  
 * @param file File handle for output
 * @param stats Pointer to calculated statistics structure
 * @param baseline_rtt_ns Baseline RTT for adjustment (0 for no adjustment)
 */
void write_advanced_statistics_file(FILE *file, const advanced_statistics_t *stats, uint64_t baseline_rtt_ns);

// Utility macros for common statistical calculations

#define CALCULATE_MEAN(sum, count) ((count) > 0 ? (double)(sum) / (count) : 0.0)

#define CALCULATE_VARIANCE(sum_squares, sum, count) \
    ((count) > 1 ? ((double)(sum_squares) - ((double)(sum) * (sum)) / (count)) / ((count) - 1) : 0.0)

#define CALCULATE_STD_DEV(variance) (sqrt(variance))

#define CALCULATE_COEFFICIENT_OF_VARIATION(std_dev, mean) \
    ((mean) > 0.0 ? (std_dev) / (mean) : 0.0)

// Common constants for statistical analysis
#define DEFAULT_INITIAL_CAPACITY 1000
#define DEFAULT_HISTOGRAM_BUCKET_WIDTH_NS 1000  // 1 microsecond buckets
#define OUTLIER_THRESHOLD_STD_DEVS 3.0          // 3-sigma rule for outliers
#define MIN_SAMPLES_FOR_STATISTICS 10           // Minimum samples for meaningful statistics

// Static inline implementations

// Comparison function for qsort
static inline int compare_uint64(const void *a, const void *b) {
    uint64_t ua = *(const uint64_t*)a;
    uint64_t ub = *(const uint64_t*)b;
    if (ua < ub) return -1;
    if (ua > ub) return 1;
    return 0;
}

static inline int init_advanced_statistics(advanced_statistics_t *stats, size_t initial_capacity) {
    if (!stats) return -1;
    
    memset(stats, 0, sizeof(advanced_statistics_t));
    
    if (initial_capacity == 0) {
        initial_capacity = DEFAULT_INITIAL_CAPACITY;
    }
    
    stats->rtt_samples = malloc(initial_capacity * sizeof(uint64_t));
    if (!stats->rtt_samples) {
        return -1;
    }
    
    stats->sample_capacity = initial_capacity;
    stats->sample_count = 0;
    stats->min_rtt_ns = UINT64_MAX;
    stats->max_rtt_ns = 0;
    stats->is_calculated = 0;
    
    if (pthread_mutex_init(&stats->stats_mutex, NULL) != 0) {
        free(stats->rtt_samples);
        return -1;
    }
    
    return 0;
}

static inline void cleanup_advanced_statistics(advanced_statistics_t *stats) {
    if (!stats) return;
    
    pthread_mutex_lock(&stats->stats_mutex);
    
    if (stats->rtt_samples) {
        free(stats->rtt_samples);
        stats->rtt_samples = NULL;
    }
    
    stats->sample_count = 0;
    stats->sample_capacity = 0;
    
    pthread_mutex_unlock(&stats->stats_mutex);
    pthread_mutex_destroy(&stats->stats_mutex);
}

static inline int add_rtt_sample(advanced_statistics_t *stats, uint64_t rtt_ns) {
    if (!stats) return -1;
    
    pthread_mutex_lock(&stats->stats_mutex);
    
    // Expand array if needed
    if (stats->sample_count >= stats->sample_capacity) {
        size_t new_capacity = stats->sample_capacity * 2;
        uint64_t *new_samples = realloc(stats->rtt_samples, new_capacity * sizeof(uint64_t));
        if (!new_samples) {
            pthread_mutex_unlock(&stats->stats_mutex);
            return -1;
        }
        stats->rtt_samples = new_samples;
        stats->sample_capacity = new_capacity;
    }
    
    // Add sample
    stats->rtt_samples[stats->sample_count] = rtt_ns;
    stats->sample_count++;
    
    // Update running statistics
    stats->sum_rtt_ns += rtt_ns;
    stats->sum_squares_ns += (uint64_t)((double)rtt_ns * rtt_ns);
    
    if (rtt_ns < stats->min_rtt_ns) {
        stats->min_rtt_ns = rtt_ns;
    }
    if (rtt_ns > stats->max_rtt_ns) {
        stats->max_rtt_ns = rtt_ns;
    }
    
    stats->is_calculated = 0;  // Mark as needing recalculation
    
    pthread_mutex_unlock(&stats->stats_mutex);
    return 0;
}

static inline void record_timeout_failure(advanced_statistics_t *stats) {
    if (!stats) return;
    
    pthread_mutex_lock(&stats->stats_mutex);
    stats->timeout_failures++;
    pthread_mutex_unlock(&stats->stats_mutex);
}

static inline uint64_t calculate_percentile(const uint64_t *sorted_samples, size_t count, double percentile) {
    if (!sorted_samples || count == 0 || percentile < 0.0 || percentile > 1.0) {
        return 0;
    }
    
    if (count == 1) {
        return sorted_samples[0];
    }
    
    double index = percentile * (count - 1);
    size_t lower_index = (size_t)floor(index);
    size_t upper_index = (size_t)ceil(index);
    
    if (lower_index == upper_index) {
        return sorted_samples[lower_index];
    }
    
    // Linear interpolation
    double weight = index - lower_index;
    return (uint64_t)(sorted_samples[lower_index] * (1.0 - weight) + 
                      sorted_samples[upper_index] * weight);
}

static inline uint64_t calculate_mode_histogram(const uint64_t *samples, size_t count, uint64_t bucket_width_ns) {
    if (!samples || count == 0 || bucket_width_ns == 0) {
        return 0;
    }
    
    // Find range
    uint64_t min_val = samples[0];
    uint64_t max_val = samples[0];
    for (size_t i = 1; i < count; i++) {
        if (samples[i] < min_val) min_val = samples[i];
        if (samples[i] > max_val) max_val = samples[i];
    }
    
    // Calculate number of buckets
    size_t bucket_count = ((max_val - min_val) / bucket_width_ns) + 1;
    if (bucket_count > 1000) {  // Limit bucket count for memory
        bucket_width_ns = (max_val - min_val) / 1000;
        bucket_count = 1000;
    }
    
    // Create histogram
    uint32_t *histogram = calloc(bucket_count, sizeof(uint32_t));
    if (!histogram) {
        return 0;
    }
    
    // Fill histogram
    for (size_t i = 0; i < count; i++) {
        size_t bucket_index = (samples[i] - min_val) / bucket_width_ns;
        if (bucket_index < bucket_count) {
            histogram[bucket_index]++;
        }
    }
    
    // Find mode bucket
    uint32_t max_frequency = 0;
    size_t mode_bucket = 0;
    for (size_t i = 0; i < bucket_count; i++) {
        if (histogram[i] > max_frequency) {
            max_frequency = histogram[i];
            mode_bucket = i;
        }
    }
    
    free(histogram);
    
    // Return midpoint of mode bucket
    return min_val + (mode_bucket * bucket_width_ns) + (bucket_width_ns / 2);
}

static inline int calculate_advanced_statistics(advanced_statistics_t *stats) {
    if (!stats || stats->sample_count < MIN_SAMPLES_FOR_STATISTICS) {
        return -1;
    }
    
    pthread_mutex_lock(&stats->stats_mutex);
    
    if (stats->is_calculated) {
        pthread_mutex_unlock(&stats->stats_mutex);
        return 0;  // Already calculated
    }
    
    // Calculate basic statistics
    stats->mean_rtt_ns = CALCULATE_MEAN(stats->sum_rtt_ns, stats->sample_count);
    stats->variance_ns = CALCULATE_VARIANCE(stats->sum_squares_ns, stats->sum_rtt_ns, stats->sample_count);
    stats->std_deviation_ns = CALCULATE_STD_DEV(stats->variance_ns);
    stats->coefficient_of_variation = CALCULATE_COEFFICIENT_OF_VARIATION(stats->std_deviation_ns, stats->mean_rtt_ns);
    
    // Sort samples for percentile calculations
    uint64_t *sorted_samples = malloc(stats->sample_count * sizeof(uint64_t));
    if (!sorted_samples) {
        pthread_mutex_unlock(&stats->stats_mutex);
        return -1;
    }
    memcpy(sorted_samples, stats->rtt_samples, stats->sample_count * sizeof(uint64_t));
    qsort(sorted_samples, stats->sample_count, sizeof(uint64_t), compare_uint64);
    
    // Calculate percentiles
    stats->median_rtt_ns = calculate_percentile(sorted_samples, stats->sample_count, 0.50);
    stats->percentile_90_ns = calculate_percentile(sorted_samples, stats->sample_count, 0.90);
    stats->percentile_95_ns = calculate_percentile(sorted_samples, stats->sample_count, 0.95);
    stats->percentile_99_ns = calculate_percentile(sorted_samples, stats->sample_count, 0.99);
    
    // Calculate mode using histogram
    stats->mode_rtt_ns = calculate_mode_histogram(stats->rtt_samples, stats->sample_count, DEFAULT_HISTOGRAM_BUCKET_WIDTH_NS);
    
    free(sorted_samples);
    
    stats->is_calculated = 1;
    pthread_mutex_unlock(&stats->stats_mutex);
    
    return 0;
}

static inline void print_advanced_statistics(const advanced_statistics_t *stats, uint64_t baseline_rtt_ns) {
    if (!stats || !stats->is_calculated) {
        printf("Statistics not calculated or unavailable\n");
        return;
    }
    
    printf("\n=== Advanced Performance Statistics ===\n");
    printf("Sample count: %zu\n", stats->sample_count);
    printf("Timeout failures: %u\n", stats->timeout_failures);
    
    printf("\n--- Central Tendency ---\n");
    printf("Mean RTT: %.2f ns\n", stats->mean_rtt_ns);
    printf("Median RTT: %lu ns\n", stats->median_rtt_ns);
    printf("Mode RTT: %lu ns\n", stats->mode_rtt_ns);
    
    printf("\n--- Variability ---\n");
    printf("Standard deviation: %.2f ns\n", stats->std_deviation_ns);
    printf("Variance: %.2f ns²\n", stats->variance_ns);
    printf("Coefficient of variation: %.4f\n", stats->coefficient_of_variation);
    
    printf("\n--- Distribution ---\n");
    printf("Min RTT: %lu ns\n", stats->min_rtt_ns);
    printf("90th percentile: %lu ns\n", stats->percentile_90_ns);
    printf("95th percentile: %lu ns\n", stats->percentile_95_ns);
    printf("99th percentile: %lu ns\n", stats->percentile_99_ns);
    printf("Max RTT: %lu ns\n", stats->max_rtt_ns);
    
    // Baseline adjustment if provided
    if (baseline_rtt_ns > 0) {
        printf("\n--- Baseline Adjusted (-%lu ns) ---\n", baseline_rtt_ns);
        printf("Adjusted mean: %.2f ns\n", stats->mean_rtt_ns - baseline_rtt_ns);
        printf("Adjusted median: %lu ns\n", 
               stats->median_rtt_ns > baseline_rtt_ns ? stats->median_rtt_ns - baseline_rtt_ns : 0);
        printf("Adjusted 95th percentile: %lu ns\n", 
               stats->percentile_95_ns > baseline_rtt_ns ? stats->percentile_95_ns - baseline_rtt_ns : 0);
    }
}

static inline void write_advanced_statistics_file(FILE *file, const advanced_statistics_t *stats, uint64_t baseline_rtt_ns) {
    if (!file || !stats || !stats->is_calculated) {
        return;
    }
    
    fprintf(file, "\n=== Advanced Performance Statistics ===\n");
    fprintf(file, "Sample count: %zu\n", stats->sample_count);
    fprintf(file, "Timeout failures: %u\n", stats->timeout_failures);
    
    fprintf(file, "\n--- Central Tendency ---\n");
    fprintf(file, "Mean RTT: %.2f ns\n", stats->mean_rtt_ns);
    fprintf(file, "Median RTT: %lu ns\n", stats->median_rtt_ns);
    fprintf(file, "Mode RTT: %lu ns\n", stats->mode_rtt_ns);
    
    fprintf(file, "\n--- Variability ---\n");
    fprintf(file, "Standard deviation: %.2f ns\n", stats->std_deviation_ns);
    fprintf(file, "Variance: %.2f ns²\n", stats->variance_ns);
    fprintf(file, "Coefficient of variation: %.4f\n", stats->coefficient_of_variation);
    
    fprintf(file, "\n--- Distribution ---\n");
    fprintf(file, "Min RTT: %lu ns\n", stats->min_rtt_ns);
    fprintf(file, "90th percentile: %lu ns\n", stats->percentile_90_ns);
    fprintf(file, "95th percentile: %lu ns\n", stats->percentile_95_ns);
    fprintf(file, "99th percentile: %lu ns\n", stats->percentile_99_ns);
    fprintf(file, "Max RTT: %lu ns\n", stats->max_rtt_ns);
    
    // Baseline adjustment if provided
    if (baseline_rtt_ns > 0) {
        fprintf(file, "\n--- Baseline Adjusted (-%lu ns) ---\n", baseline_rtt_ns);
        fprintf(file, "Adjusted mean: %.2f ns\n", stats->mean_rtt_ns - baseline_rtt_ns);
        fprintf(file, "Adjusted median: %lu ns\n", 
                stats->median_rtt_ns > baseline_rtt_ns ? stats->median_rtt_ns - baseline_rtt_ns : 0);
        fprintf(file, "Adjusted 95th percentile: %lu ns\n", 
                stats->percentile_95_ns > baseline_rtt_ns ? stats->percentile_95_ns - baseline_rtt_ns : 0);
    }
}

#endif