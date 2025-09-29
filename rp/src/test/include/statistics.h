#ifndef TEST_STATISTICS_H
#define TEST_STATISTICS_H

#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <math.h>
#include <string.h>
#include <pthread.h>

typedef struct
{
    // Sample storage (dynamic array)
    uint64_t *rtt_samples;  // All RTT samples for distribution analysis
    size_t sample_count;    // Current number of samples
    size_t sample_capacity; // Allocated capacity

    // Basic statistics (calculated during collection)
    uint64_t sum_rtt;     // Sum for mean calculation
    uint64_t sum_squares; // Sum of squares for variance
    uint64_t min_rtt;
    uint64_t max_rtt;

    // Advanced calculated metrics
    double mean_rtt;                 // Arithmetic mean
    double variance;                 // Sample variance
    double std_deviation;            // Standard deviation
    double coefficient_of_variation; // std_dev / mean (consistency metric)

    // Distribution metrics
    uint64_t median_rtt;    // 50th percentile (robust central tendency)
    uint64_t mode_rtt;      // Most frequent RTT value
    uint64_t percentile_90; // 90th percentile
    uint64_t percentile_95; // 95th percentile (high-load boundary)
    uint64_t percentile_99; // 99th percentile (outlier threshold)

    // Outlier analysis
    uint32_t outlier_count;    // Samples > 3 standard deviations from mean
    double outlier_percentage; // Percentage of outliers

    // Internal failure tracking (no external dependencies)
    uint32_t timeout_failures; // Requests with no response

    // Performance consistency metrics
    double jitter;           // Mean absolute deviation from median
    uint32_t mode_frequency; // How often the mode occurs

    // Internal state
    int is_calculated;           // Flag indicating if advanced metrics are computed
    pthread_mutex_t stats_mutex; // Thread-safe updates
} advanced_statistics_t;

// Simple RP processing time statistics
typedef struct
{
    uint64_t *rp_processing_samples;
    size_t sample_count;
    size_t sample_capacity;
    uint64_t sum_rp_processing;
    uint64_t min_rp_processing;
    uint64_t max_rp_processing;
    double mean_rp_processing;
    double median_rp_processing;
    int is_calculated;
} rp_processing_stats_t;


// Histogram structure for mode calculation
typedef struct
{
    uint64_t bucket_start; // Bucket range start (inclusive)
    uint64_t bucket_end;   // Bucket range end (exclusive)
    uint32_t frequency;    // Number of samples in this bucket
} histogram_bucket_t;

typedef struct
{
    histogram_bucket_t *buckets;
    size_t bucket_count;
    uint64_t bucket_width; // Width of each bucket
} histogram_t;

// All functions implemented as static inline below

// Utility macros for common statistical calculations

#define CALCULATE_MEAN(sum, count) ((count) > 0 ? (double)(sum) / (count) : 0.0)

#define CALCULATE_VARIANCE(sum_squares, sum, count) \
    ((count) > 1 ? ((double)(sum_squares) - ((double)(sum) * (sum)) / (count)) / ((count) - 1) : 0.0)

#define CALCULATE_STD_DEV(variance) (sqrt(variance))

#define CALCULATE_COEFFICIENT_OF_VARIATION(std_dev, mean) \
    ((mean) > 0.0 ? (std_dev) / (mean) : 0.0)

// Common constants for statistical analysis
#define DEFAULT_INITIAL_CAPACITY 1000
#define DEFAULT_HISTOGRAM_BUCKET_WIDTH 1000 // 1 microsecond buckets
#define OUTLIER_THRESHOLD_STD_DEVS 3.0      // 3-sigma rule for outliers
#define MIN_SAMPLES_FOR_STATISTICS 10       // Minimum samples for meaningful statistics

// Static inline implementations

// Comparison function for qsort
static inline int compare_uint64(const void *a, const void *b)
{
    uint64_t ua = *(const uint64_t *)a;
    uint64_t ub = *(const uint64_t *)b;
    if (ua < ub)
        return -1;
    if (ua > ub)
        return 1;
    return 0;
}

// Basic RP processing statistics functions
static inline int init_rp_processing_stats(rp_processing_stats_t *stats, size_t capacity) {
    if (!stats) return -1;

    memset(stats, 0, sizeof(rp_processing_stats_t));

    stats->rp_processing_samples = malloc(capacity * sizeof(uint64_t));
    if (!stats->rp_processing_samples) return -1;

    stats->sample_capacity = capacity;
    stats->min_rp_processing = UINT64_MAX;
    stats->max_rp_processing = 0;

    return 0;
}

static inline void cleanup_rp_processing_stats(rp_processing_stats_t *stats) {
    if (!stats) return;

    free(stats->rp_processing_samples);
    memset(stats, 0, sizeof(rp_processing_stats_t));
}

static inline int add_rp_processing_sample(rp_processing_stats_t *stats, uint64_t rp_processing_time) {
    if (!stats || stats->sample_count >= stats->sample_capacity) return -1;

    stats->rp_processing_samples[stats->sample_count] = rp_processing_time;
    stats->sample_count++;
    stats->sum_rp_processing += rp_processing_time;

    if (rp_processing_time < stats->min_rp_processing) {
        stats->min_rp_processing = rp_processing_time;
    }
    if (rp_processing_time > stats->max_rp_processing) {
        stats->max_rp_processing = rp_processing_time;
    }

    return 0;
}

static inline int calculate_rp_processing_stats(rp_processing_stats_t *stats) {
    if (!stats || stats->sample_count == 0) return -1;

    stats->mean_rp_processing = (double)stats->sum_rp_processing / stats->sample_count;

    // Calculate median
    if (stats->sample_count > 0) {
        // Use temporary array for sorting to avoid modifying original
        uint64_t *sorted_samples = malloc(stats->sample_count * sizeof(uint64_t));
        if (sorted_samples) {
            memcpy(sorted_samples, stats->rp_processing_samples, stats->sample_count * sizeof(uint64_t));
            qsort(sorted_samples, stats->sample_count, sizeof(uint64_t), compare_uint64);

            if (stats->sample_count % 2 == 0) {
                size_t mid = stats->sample_count / 2;
                stats->median_rp_processing = (double)(sorted_samples[mid-1] + sorted_samples[mid]) / 2.0;
            } else {
                stats->median_rp_processing = (double)sorted_samples[stats->sample_count / 2];
            }

            free(sorted_samples);
        }
    }

    stats->is_calculated = 1;
    return 0;
}

static inline int init_advanced_statistics(advanced_statistics_t *stats, size_t initial_capacity)
{
    if (!stats)
        return -1;

    memset(stats, 0, sizeof(advanced_statistics_t));

    if (initial_capacity == 0)
    {
        initial_capacity = DEFAULT_INITIAL_CAPACITY;
    }

    stats->rtt_samples = malloc(initial_capacity * sizeof(uint64_t));
    if (!stats->rtt_samples)
    {
        return -1;
    }

    stats->sample_capacity = initial_capacity;
    stats->sample_count = 0;
    stats->min_rtt = UINT64_MAX;
    stats->max_rtt = 0;
    stats->is_calculated = 0;

    if (pthread_mutex_init(&stats->stats_mutex, NULL) != 0)
    {
        free(stats->rtt_samples);
        return -1;
    }

    return 0;
}

static inline void cleanup_advanced_statistics(advanced_statistics_t *stats)
{
    if (!stats)
        return;

    pthread_mutex_lock(&stats->stats_mutex);

    if (stats->rtt_samples)
    {
        free(stats->rtt_samples);
        stats->rtt_samples = NULL;
    }

    stats->sample_count = 0;
    stats->sample_capacity = 0;

    pthread_mutex_unlock(&stats->stats_mutex);
    pthread_mutex_destroy(&stats->stats_mutex);
}

static inline int add_rtt_sample(advanced_statistics_t *stats, uint64_t rtt)
{
    if (!stats)
        return -1;

    pthread_mutex_lock(&stats->stats_mutex);

    // Expand array if needed
    if (stats->sample_count >= stats->sample_capacity)
    {
        size_t new_capacity = stats->sample_capacity * 2;
        uint64_t *new_samples = realloc(stats->rtt_samples, new_capacity * sizeof(uint64_t));
        if (!new_samples)
        {
            pthread_mutex_unlock(&stats->stats_mutex);
            return -1;
        }
        stats->rtt_samples = new_samples;
        stats->sample_capacity = new_capacity;
    }

    // Add sample
    stats->rtt_samples[stats->sample_count] = rtt;
    stats->sample_count++;

    // Update running statistics
    stats->sum_rtt += rtt;
    stats->sum_squares += (uint64_t)((double)rtt * rtt);

    if (rtt < stats->min_rtt)
    {
        stats->min_rtt = rtt;
    }
    if (rtt > stats->max_rtt)
    {
        stats->max_rtt = rtt;
    }

    stats->is_calculated = 0; // Mark as needing recalculation

    pthread_mutex_unlock(&stats->stats_mutex);
    return 0;
}

static inline void record_timeout_failure(advanced_statistics_t *stats)
{
    if (!stats)
        return;

    pthread_mutex_lock(&stats->stats_mutex);
    stats->timeout_failures++;
    pthread_mutex_unlock(&stats->stats_mutex);
}

static inline uint64_t calculate_percentile(const uint64_t *sorted_samples, size_t count, double percentile)
{
    if (!sorted_samples || count == 0 || percentile < 0.0 || percentile > 1.0)
    {
        return 0;
    }

    if (count == 1)
    {
        return sorted_samples[0];
    }

    double index = percentile * (count - 1);
    size_t lower_index = (size_t)floor(index);
    size_t upper_index = (size_t)ceil(index);

    if (lower_index == upper_index)
    {
        return sorted_samples[lower_index];
    }

    // Linear interpolation
    double weight = index - lower_index;
    return (uint64_t)(sorted_samples[lower_index] * (1.0 - weight) +
                      sorted_samples[upper_index] * weight);
}

static inline uint64_t calculate_mode_histogram(const uint64_t *samples, size_t count, uint64_t bucket_width)
{
    if (!samples || count == 0 || bucket_width == 0)
    {
        return 0;
    }

    // Find range
    uint64_t min_val = samples[0];
    uint64_t max_val = samples[0];
    for (size_t i = 1; i < count; i++)
    {
        if (samples[i] < min_val)
            min_val = samples[i];
        if (samples[i] > max_val)
            max_val = samples[i];
    }

    // Calculate number of buckets
    size_t bucket_count = ((max_val - min_val) / bucket_width) + 1;
    if (bucket_count > 1000)
    { // Limit bucket count for memory
        bucket_width = (max_val - min_val) / 1000;
        bucket_count = 1000;
    }

    // Create histogram
    uint32_t *histogram = calloc(bucket_count, sizeof(uint32_t));
    if (!histogram)
    {
        return 0;
    }

    // Fill histogram
    for (size_t i = 0; i < count; i++)
    {
        size_t bucket_index = (samples[i] - min_val) / bucket_width;
        if (bucket_index < bucket_count)
        {
            histogram[bucket_index]++;
        }
    }

    // Find mode bucket
    uint32_t max_frequency = 0;
    size_t mode_bucket = 0;
    for (size_t i = 0; i < bucket_count; i++)
    {
        if (histogram[i] > max_frequency)
        {
            max_frequency = histogram[i];
            mode_bucket = i;
        }
    }

    free(histogram);

    // Return midpoint of mode bucket
    return min_val + (mode_bucket * bucket_width) + (bucket_width / 2);
}

static inline int calculate_advanced_statistics(advanced_statistics_t *stats)
{
    if (!stats || stats->sample_count < MIN_SAMPLES_FOR_STATISTICS)
    {
        return -1;
    }

    pthread_mutex_lock(&stats->stats_mutex);

    if (stats->is_calculated)
    {
        pthread_mutex_unlock(&stats->stats_mutex);
        return 0; // Already calculated
    }

    stats->mean_rtt = CALCULATE_MEAN(stats->sum_rtt, stats->sample_count);
    stats->variance = CALCULATE_VARIANCE(stats->sum_squares, stats->sum_rtt, stats->sample_count);
    stats->std_deviation = CALCULATE_STD_DEV(stats->variance);
    stats->coefficient_of_variation = CALCULATE_COEFFICIENT_OF_VARIATION(stats->std_deviation, stats->mean_rtt);

    // Sort samples for percentile calculations
    uint64_t *sorted_samples = malloc(stats->sample_count * sizeof(uint64_t));
    if (!sorted_samples)
    {
        pthread_mutex_unlock(&stats->stats_mutex);
        return -1;
    }
    memcpy(sorted_samples, stats->rtt_samples, stats->sample_count * sizeof(uint64_t));
    qsort(sorted_samples, stats->sample_count, sizeof(uint64_t), compare_uint64);

    // Calculate percentiles
    stats->median_rtt = calculate_percentile(sorted_samples, stats->sample_count, 0.50);
    stats->percentile_90 = calculate_percentile(sorted_samples, stats->sample_count, 0.90);
    stats->percentile_95 = calculate_percentile(sorted_samples, stats->sample_count, 0.95);
    stats->percentile_99 = calculate_percentile(sorted_samples, stats->sample_count, 0.99);

    // Calculate mode using histogram
    stats->mode_rtt = calculate_mode_histogram(stats->rtt_samples, stats->sample_count, DEFAULT_HISTOGRAM_BUCKET_WIDTH);

    free(sorted_samples);

    stats->is_calculated = 1;
    pthread_mutex_unlock(&stats->stats_mutex);

    return 0;
}

static inline void print_advanced_statistics(const advanced_statistics_t *stats, uint64_t baseline_rtt)
{
    if (!stats || !stats->is_calculated)
    {
        printf("Statistics not calculated or unavailable\n");
        return;
    }

    printf("\n=== Advanced Performance Statistics ===\n");
    printf("Sample count: %zu\n", stats->sample_count);
    printf("Timeout failures: %u\n", stats->timeout_failures);

    printf("\n--- Central Tendency ---\n");
    printf("Mean RTT: %.2f ns\n", stats->mean_rtt);
    printf("Median RTT: %lu ns\n", stats->median_rtt);
    printf("Mode RTT: %lu ns\n", stats->mode_rtt);

    printf("\n--- Variability ---\n");
    printf("Standard deviation: %.2f ns\n", stats->std_deviation);
    printf("Variance: %.2f ns²\n", stats->variance);
    printf("Coefficient of variation: %.4f\n", stats->coefficient_of_variation);

    printf("\n--- Distribution ---\n");
    printf("Min RTT: %lu ns\n", stats->min_rtt);
    printf("90th percentile: %lu ns\n", stats->percentile_90);
    printf("95th percentile: %lu ns\n", stats->percentile_95);
    printf("99th percentile: %lu ns\n", stats->percentile_99);
    printf("Max RTT: %lu ns\n", stats->max_rtt);

    // Baseline adjustment if provided
    if (baseline_rtt > 0)
    {
        printf("\n--- Baseline Adjusted (-%lu ns) ---\n", baseline_rtt);
        printf("Adjusted mean: %.2f ns\n", stats->mean_rtt - baseline_rtt);
        printf("Adjusted median: %lu ns\n",
               stats->median_rtt > baseline_rtt ? stats->median_rtt - baseline_rtt : 0);
        printf("Adjusted 95th percentile: %lu ns\n",
               stats->percentile_95 > baseline_rtt ? stats->percentile_95 - baseline_rtt : 0);
    }
}

static inline void write_advanced_statistics_file(FILE *file, const advanced_statistics_t *stats, uint64_t baseline_rtt)
{
    if (!file || !stats || !stats->is_calculated)
    {
        return;
    }

    fprintf(file, "\n=== Advanced Performance Statistics ===\n");
    fprintf(file, "Sample count: %zu\n", stats->sample_count);
    fprintf(file, "Timeout failures: %u\n", stats->timeout_failures);

    fprintf(file, "\n--- Central Tendency ---\n");
    fprintf(file, "Mean RTT: %.2f ns\n", stats->mean_rtt);
    fprintf(file, "Median RTT: %lu ns\n", stats->median_rtt);
    fprintf(file, "Mode RTT: %lu ns\n", stats->mode_rtt);

    fprintf(file, "\n--- Variability ---\n");
    fprintf(file, "Standard deviation: %.2f ns\n", stats->std_deviation);
    fprintf(file, "Variance: %.2f ns²\n", stats->variance);
    fprintf(file, "Coefficient of variation: %.4f\n", stats->coefficient_of_variation);

    fprintf(file, "\n--- Distribution ---\n");
    fprintf(file, "Min RTT: %lu ns\n", stats->min_rtt);
    fprintf(file, "90th percentile: %lu ns\n", stats->percentile_90);
    fprintf(file, "95th percentile: %lu ns\n", stats->percentile_95);
    fprintf(file, "99th percentile: %lu ns\n", stats->percentile_99);
    fprintf(file, "Max RTT: %lu ns\n", stats->max_rtt);

    // Baseline adjustment if provided
    if (baseline_rtt > 0)
    {
        fprintf(file, "\n--- Baseline Adjusted (-%lu ns) ---\n", baseline_rtt);
        fprintf(file, "Adjusted mean: %.2f ns\n", stats->mean_rtt - baseline_rtt);
        fprintf(file, "Adjusted median: %lu ns\n",
                stats->median_rtt > baseline_rtt ? stats->median_rtt - baseline_rtt : 0);
        fprintf(file, "Adjusted 95th percentile: %lu ns\n",
                stats->percentile_95 > baseline_rtt ? stats->percentile_95 - baseline_rtt : 0);
    }
}

// Cross-repetition aggregation structure
typedef struct {
    // RTT aggregated metrics across repetitions
    double *mean_rtts;           // Mean RTT for each repetition
    double *median_rtts;         // Median RTT for each repetition
    double *percentile_95s;      // 95th percentile for each repetition
    uint64_t *min_rtts;          // Min RTT for each repetition
    uint64_t *max_rtts;          // Max RTT for each repetition

    // RP processing time aggregated metrics across repetitions
    double *mean_rp_processing;     // Mean RP processing time for each repetition
    double *median_rp_processing;   // Median RP processing time for each repetition
    double *percentile_95_rp_processing; // 95th percentile RP processing for each repetition
    uint64_t *min_rp_processing;    // Min RP processing for each repetition
    uint64_t *max_rp_processing;    // Max RP processing for each repetition

    size_t repetition_count;     // Number of repetitions
    size_t sample_capacity;      // Allocated capacity

    // Cross-repetition RTT summary statistics
    double cross_mean_avg;       // Average of means across repetitions
    double cross_mean_std;       // Std deviation of means across repetitions
    double cross_median_avg;     // Average of medians across repetitions
    uint64_t cross_min_rtt;      // Minimum across all repetitions
    uint64_t cross_max_rtt;      // Maximum across all repetitions
    double cross_95p_avg;        // Average of 95th percentiles
    double cross_min_avg;        // Average of minimum RTTs across repetitions
    double cross_max_avg;        // Average of maximum RTTs across repetitions

    // Cross-repetition RP processing summary statistics
    double cross_rp_processing_mean_avg;  // Average of RP processing means
    double cross_rp_processing_mean_std;  // Std deviation of RP processing means
    double cross_rp_processing_median_avg; // Average of RP processing medians
    uint64_t cross_rp_processing_min;     // Minimum RP processing across all reps
    uint64_t cross_rp_processing_max;     // Maximum RP processing across all reps
    double cross_rp_processing_95p_avg;   // Average of RP processing 95th percentiles
    double cross_rp_processing_min_avg;   // Average of minimum RP processing times
    double cross_rp_processing_max_avg;   // Average of maximum RP processing times

    // Success rate metrics
    double *success_rates;       // Success rate for each repetition
    double avg_success_rate;     // Average success rate across repetitions

    // Consistency metrics
    double consistency_score;    // Lower = more consistent (CV of RTT means)
    double rp_processing_consistency_score; // Consistency of RP processing times
    uint32_t successful_reps;    // Number of successful repetitions
} cross_repetition_stats_t;

static inline int init_cross_repetition_stats(cross_repetition_stats_t *stats, size_t max_repetitions) {
    if (!stats) return -1;

    memset(stats, 0, sizeof(cross_repetition_stats_t));

    // Allocate RTT arrays
    stats->mean_rtts = malloc(max_repetitions * sizeof(double));
    stats->median_rtts = malloc(max_repetitions * sizeof(double));
    stats->percentile_95s = malloc(max_repetitions * sizeof(double));
    stats->min_rtts = malloc(max_repetitions * sizeof(uint64_t));
    stats->max_rtts = malloc(max_repetitions * sizeof(uint64_t));

    // Allocate RP processing arrays
    stats->mean_rp_processing = malloc(max_repetitions * sizeof(double));
    stats->median_rp_processing = malloc(max_repetitions * sizeof(double));
    stats->percentile_95_rp_processing = malloc(max_repetitions * sizeof(double));
    stats->min_rp_processing = malloc(max_repetitions * sizeof(uint64_t));
    stats->max_rp_processing = malloc(max_repetitions * sizeof(uint64_t));

    stats->success_rates = malloc(max_repetitions * sizeof(double));

    if (!stats->mean_rtts || !stats->median_rtts || !stats->percentile_95s ||
        !stats->min_rtts || !stats->max_rtts || !stats->success_rates ||
        !stats->mean_rp_processing || !stats->median_rp_processing ||
        !stats->percentile_95_rp_processing || !stats->min_rp_processing ||
        !stats->max_rp_processing) {
        // Cleanup on failure
        free(stats->mean_rtts);
        free(stats->median_rtts);
        free(stats->percentile_95s);
        free(stats->min_rtts);
        free(stats->max_rtts);
        free(stats->mean_rp_processing);
        free(stats->median_rp_processing);
        free(stats->percentile_95_rp_processing);
        free(stats->min_rp_processing);
        free(stats->max_rp_processing);
        free(stats->success_rates);
        return -1;
    }

    stats->sample_capacity = max_repetitions;
    stats->cross_min_rtt = UINT64_MAX;
    stats->cross_max_rtt = 0;
    stats->cross_rp_processing_min = UINT64_MAX;
    stats->cross_rp_processing_max = 0;

    return 0;
}

static inline void cleanup_cross_repetition_stats(cross_repetition_stats_t *stats) {
    if (!stats) return;

    // Free RTT arrays
    free(stats->mean_rtts);
    free(stats->median_rtts);
    free(stats->percentile_95s);
    free(stats->min_rtts);
    free(stats->max_rtts);

    // Free RP processing arrays
    free(stats->mean_rp_processing);
    free(stats->median_rp_processing);
    free(stats->percentile_95_rp_processing);
    free(stats->min_rp_processing);
    free(stats->max_rp_processing);

    free(stats->success_rates);

    memset(stats, 0, sizeof(cross_repetition_stats_t));
}

static inline int add_repetition_result(cross_repetition_stats_t *cross_stats, const advanced_statistics_t *rep_stats, double success_rate, const rp_processing_stats_t *rp_stats) {
    if (!cross_stats || !rep_stats || !rep_stats->is_calculated) return -1;
    if (cross_stats->repetition_count >= cross_stats->sample_capacity) return -1;

    size_t idx = cross_stats->repetition_count;

    // Store RTT data
    cross_stats->mean_rtts[idx] = rep_stats->mean_rtt;
    cross_stats->median_rtts[idx] = (double)rep_stats->median_rtt;
    cross_stats->percentile_95s[idx] = (double)rep_stats->percentile_95;
    cross_stats->min_rtts[idx] = rep_stats->min_rtt;
    cross_stats->max_rtts[idx] = rep_stats->max_rtt;
    cross_stats->success_rates[idx] = success_rate;

    // Store RP processing data (if available)
    if (rp_stats && rp_stats->is_calculated) {
        cross_stats->mean_rp_processing[idx] = rp_stats->mean_rp_processing;
        cross_stats->median_rp_processing[idx] = rp_stats->median_rp_processing;
        cross_stats->percentile_95_rp_processing[idx] = 0.0; // No percentile calc yet
        cross_stats->min_rp_processing[idx] = rp_stats->min_rp_processing;
        cross_stats->max_rp_processing[idx] = rp_stats->max_rp_processing;

        // Update cross-repetition RP processing min/max
        if (rp_stats->min_rp_processing < cross_stats->cross_rp_processing_min) {
            cross_stats->cross_rp_processing_min = rp_stats->min_rp_processing;
        }
        if (rp_stats->max_rp_processing > cross_stats->cross_rp_processing_max) {
            cross_stats->cross_rp_processing_max = rp_stats->max_rp_processing;
        }
    } else {
        // No RP processing data available
        cross_stats->mean_rp_processing[idx] = 0.0;
        cross_stats->median_rp_processing[idx] = 0.0;
        cross_stats->percentile_95_rp_processing[idx] = 0.0;
        cross_stats->min_rp_processing[idx] = 0;
        cross_stats->max_rp_processing[idx] = 0;
    }

    // Update cross-repetition RTT min/max
    if (rep_stats->min_rtt < cross_stats->cross_min_rtt) {
        cross_stats->cross_min_rtt = rep_stats->min_rtt;
    }
    if (rep_stats->max_rtt > cross_stats->cross_max_rtt) {
        cross_stats->cross_max_rtt = rep_stats->max_rtt;
    }

    cross_stats->repetition_count++;
    cross_stats->successful_reps++;

    return 0;
}

static inline int calculate_cross_repetition_stats(cross_repetition_stats_t *stats) {
    if (!stats || stats->repetition_count == 0) return -1;

    size_t count = stats->repetition_count;

    // Calculate RTT averages
    double sum_means = 0.0, sum_medians = 0.0, sum_95p = 0.0;
    double sum_mins = 0.0, sum_maxs = 0.0, sum_success = 0.0;

    // Calculate RP processing averages
    double sum_rp_means = 0.0, sum_rp_medians = 0.0;
    double sum_rp_mins = 0.0, sum_rp_maxs = 0.0;
    size_t rp_processing_count = 0;

    for (size_t i = 0; i < count; i++) {
        sum_means += stats->mean_rtts[i];
        sum_medians += stats->median_rtts[i];
        sum_95p += stats->percentile_95s[i];
        sum_mins += (double)stats->min_rtts[i];
        sum_maxs += (double)stats->max_rtts[i];
        sum_success += stats->success_rates[i];

        // Add RP processing data if available
        if (stats->mean_rp_processing[i] > 0.0) {
            sum_rp_means += stats->mean_rp_processing[i];
            sum_rp_medians += stats->median_rp_processing[i];
            sum_rp_mins += (double)stats->min_rp_processing[i];
            sum_rp_maxs += (double)stats->max_rp_processing[i];
            rp_processing_count++;
        }
    }

    // RTT statistics
    stats->cross_mean_avg = sum_means / count;
    stats->cross_median_avg = sum_medians / count;
    stats->cross_95p_avg = sum_95p / count;
    stats->cross_min_avg = sum_mins / count;
    stats->cross_max_avg = sum_maxs / count;
    stats->avg_success_rate = sum_success / count;

    // RP processing statistics
    if (rp_processing_count > 0) {
        stats->cross_rp_processing_mean_avg = sum_rp_means / rp_processing_count;
        stats->cross_rp_processing_median_avg = sum_rp_medians / rp_processing_count;
        stats->cross_rp_processing_min_avg = sum_rp_mins / rp_processing_count;
        stats->cross_rp_processing_max_avg = sum_rp_maxs / rp_processing_count;
        stats->cross_rp_processing_95p_avg = 0.0; // Not calculated yet
    }

    // Calculate standard deviation of RTT means (consistency)
    double sum_squared_diffs = 0.0;
    for (size_t i = 0; i < count; i++) {
        double diff = stats->mean_rtts[i] - stats->cross_mean_avg;
        sum_squared_diffs += diff * diff;
    }
    stats->cross_mean_std = sqrt(sum_squared_diffs / (count > 1 ? count - 1 : 1));

    // Calculate standard deviation of RP processing means
    if (rp_processing_count > 1) {
        double sum_rp_squared_diffs = 0.0;
        for (size_t i = 0; i < count; i++) {
            if (stats->mean_rp_processing[i] > 0.0) {
                double diff = stats->mean_rp_processing[i] - stats->cross_rp_processing_mean_avg;
                sum_rp_squared_diffs += diff * diff;
            }
        }
        stats->cross_rp_processing_mean_std = sqrt(sum_rp_squared_diffs / (rp_processing_count - 1));
    }

    // Consistency scores (coefficient of variation)
    stats->consistency_score = stats->cross_mean_avg > 0 ?
        stats->cross_mean_std / stats->cross_mean_avg : 0.0;
    stats->rp_processing_consistency_score = stats->cross_rp_processing_mean_avg > 0 ?
        stats->cross_rp_processing_mean_std / stats->cross_rp_processing_mean_avg : 0.0;

    return 0;
}

static inline void print_cross_repetition_stats(const cross_repetition_stats_t *stats, const char *test_desc, uint64_t baseline_rtt) {
    if (!stats || stats->repetition_count == 0) {
        printf("No cross-repetition statistics available\n");
        return;
    }

    printf("\n=== Aggregated Results Across %zu Repetitions (%s) ===\n", stats->repetition_count, test_desc);
    printf("Successful repetitions: %u/%zu\n", stats->successful_reps, stats->repetition_count);

    printf("\n--- Cross-Repetition RTT Averages ---\n");
    printf("Average of means: %.2f ns\n", stats->cross_mean_avg);
    printf("Average of medians: %.2f ns\n", stats->cross_median_avg);
    printf("Average of 95th percentiles: %.2f ns\n", stats->cross_95p_avg);
    printf("Average of minimums: %.2f ns\n", stats->cross_min_avg);
    printf("Average of maximums: %.2f ns\n", stats->cross_max_avg);
    printf("Average success rate: %.2f%%\n", stats->avg_success_rate);

    if (stats->cross_rp_processing_mean_avg > 0.0) {
        printf("\n--- Cross-Repetition RP Processing Averages ---\n");
        printf("Average of RP processing means: %.2f ns\n", stats->cross_rp_processing_mean_avg);
        printf("Average of RP processing medians: %.2f ns\n", stats->cross_rp_processing_median_avg);
        printf("Average of RP processing minimums: %.2f ns\n", stats->cross_rp_processing_min_avg);
        printf("Average of RP processing maximums: %.2f ns\n", stats->cross_rp_processing_max_avg);

        double avg_network_overhead = stats->cross_mean_avg - stats->cross_rp_processing_mean_avg;
        double rp_processing_percentage = (stats->cross_rp_processing_mean_avg / stats->cross_mean_avg) * 100.0;
        printf("Average network overhead: %.2f ns\n", avg_network_overhead);
        printf("RP processing percentage: %.2f%%\n", rp_processing_percentage);
    }

    printf("\n--- Cross-Repetition Range ---\n");
    printf("Absolute minimum RTT: %lu ns\n", stats->cross_min_rtt);
    printf("Absolute maximum RTT: %lu ns\n", stats->cross_max_rtt);
    if (stats->cross_rp_processing_min < UINT64_MAX) {
        printf("Absolute minimum RP processing: %lu ns\n", stats->cross_rp_processing_min);
        printf("Absolute maximum RP processing: %lu ns\n", stats->cross_rp_processing_max);
    }

    printf("\n--- Consistency Metrics ---\n");
    printf("Std deviation of RTT means: %.2f ns\n", stats->cross_mean_std);
    printf("RTT consistency score (CV): %.4f\n", stats->consistency_score);
    if (stats->rp_processing_consistency_score > 0.0) {
        printf("Std deviation of RP processing means: %.2f ns\n", stats->cross_rp_processing_mean_std);
        printf("RP processing consistency score (CV): %.4f\n", stats->rp_processing_consistency_score);
    }

    if (baseline_rtt > 0) {
        printf("\n--- Baseline Adjusted Results ---\n");
        printf("Adjusted average of means: %.2f ns\n", stats->cross_mean_avg - baseline_rtt);
        printf("Adjusted average of medians: %.2f ns\n", stats->cross_median_avg - baseline_rtt);
    }
}

static inline void write_cross_repetition_stats_file(FILE *file, const cross_repetition_stats_t *stats, const char *test_desc, uint64_t baseline_rtt) {
    if (!file || !stats || stats->repetition_count == 0) return;

    fprintf(file, "\n=== Aggregated Results Across %zu Repetitions (%s) ===\n", stats->repetition_count, test_desc);
    fprintf(file, "Successful repetitions: %u/%zu\n", stats->successful_reps, stats->repetition_count);

    fprintf(file, "\n--- Cross-Repetition RTT Averages ---\n");
    fprintf(file, "Average of means: %.2f ns\n", stats->cross_mean_avg);
    fprintf(file, "Average of medians: %.2f ns\n", stats->cross_median_avg);
    fprintf(file, "Average of 95th percentiles: %.2f ns\n", stats->cross_95p_avg);
    fprintf(file, "Average of minimums: %.2f ns\n", stats->cross_min_avg);
    fprintf(file, "Average of maximums: %.2f ns\n", stats->cross_max_avg);
    fprintf(file, "Average success rate: %.2f%%\n", stats->avg_success_rate);

    if (stats->cross_rp_processing_mean_avg > 0.0) {
        fprintf(file, "\n--- Cross-Repetition RP Processing Averages ---\n");
        fprintf(file, "Average of RP processing means: %.2f ns\n", stats->cross_rp_processing_mean_avg);
        fprintf(file, "Average of RP processing medians: %.2f ns\n", stats->cross_rp_processing_median_avg);
        fprintf(file, "Average of RP processing minimums: %.2f ns\n", stats->cross_rp_processing_min_avg);
        fprintf(file, "Average of RP processing maximums: %.2f ns\n", stats->cross_rp_processing_max_avg);

        double avg_network_overhead = stats->cross_mean_avg - stats->cross_rp_processing_mean_avg;
        double rp_processing_percentage = (stats->cross_rp_processing_mean_avg / stats->cross_mean_avg) * 100.0;
        fprintf(file, "Average network overhead: %.2f ns\n", avg_network_overhead);
        fprintf(file, "RP processing percentage: %.2f%%\n", rp_processing_percentage);
    }

    fprintf(file, "\n--- Cross-Repetition Range ---\n");
    fprintf(file, "Absolute minimum RTT: %lu ns\n", stats->cross_min_rtt);
    fprintf(file, "Absolute maximum RTT: %lu ns\n", stats->cross_max_rtt);
    if (stats->cross_rp_processing_min < UINT64_MAX) {
        fprintf(file, "Absolute minimum RP processing: %lu ns\n", stats->cross_rp_processing_min);
        fprintf(file, "Absolute maximum RP processing: %lu ns\n", stats->cross_rp_processing_max);
    }

    fprintf(file, "\n--- Consistency Metrics ---\n");
    fprintf(file, "Std deviation of RTT means: %.2f ns\n", stats->cross_mean_std);
    fprintf(file, "RTT consistency score (CV): %.4f\n", stats->consistency_score);
    if (stats->rp_processing_consistency_score > 0.0) {
        fprintf(file, "Std deviation of RP processing means: %.2f ns\n", stats->cross_rp_processing_mean_std);
        fprintf(file, "RP processing consistency score (CV): %.4f\n", stats->rp_processing_consistency_score);
    }

    if (baseline_rtt > 0) {
        fprintf(file, "\n--- Baseline Adjusted Results ---\n");
        fprintf(file, "Adjusted average of means: %.2f ns\n", stats->cross_mean_avg - baseline_rtt);
        fprintf(file, "Adjusted average of medians: %.2f ns\n", stats->cross_median_avg - baseline_rtt);
    }
}

#endif