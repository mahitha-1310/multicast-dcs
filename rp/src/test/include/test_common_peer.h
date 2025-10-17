#ifndef TEST_COMMON_PEER_H
#define TEST_COMMON_PEER_H

#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <string.h>
#include <netinet/in.h>
#include <netinet/ip6.h>
#include <sys/select.h>
#include <sys/time.h>
#include <sys/stat.h>
#include <time.h>
#include <errno.h>
#include <pthread.h>
#include <getopt.h>
#include <math.h>

#define INTER_TEST_DELAY 2

typedef struct
{
    const char *config_file;
    int num_joins;
    const char *test_type;
    int delay_ms;
    uint64_t baseline_rtt;
    int no_file_output;
    const char *rp_addr;
    const char *joins_list;
    int repetitions;
    int use_list_mode;
    int inter_test_delay;
    int inter_rep_delay;
    const char *interface;
} test_config_t;

typedef struct
{
    int total_sent;
    int total_received;
    double success_rate;
    double total_test_time_ms;
    uint64_t mean_response_time;
    uint64_t min_response_time;
    uint64_t max_response_time;
    uint64_t baseline_rtt;
} test_results_t;

typedef struct
{
    int num_joins;
    int repetitions;
    double mean_success_rate;
    double success_rate_variance;
    uint64_t mean_rtt;
    uint64_t rtt_variance;
    uint64_t mean_min_rtt;
    uint64_t mean_max_rtt;
    uint64_t overall_min_rtt;
    uint64_t overall_max_rtt;
} aggregated_results_t;

static const int TEST_SUITE_SIZES[] = {10, 100, 1000, 10000, 100000};
static const int TEST_SUITE_COUNT = 5;

// Common function declarations
void print_usage_common(const char *program_name, const char *variant);
int parse_common_args(int argc, char *argv[], test_config_t *config);
int validate_config(const test_config_t *config);
void print_config(const test_config_t *config, const char *variant);
char *generate_results_filename(const test_config_t *config, const char *variant);
FILE *create_results_file(const char *filename, const test_config_t *config, const char *variant);
void write_test_results_header(FILE *file, const test_config_t *config, const char *variant);
void write_test_results_footer(FILE *file);
void print_test_results_console(const test_results_t *results, const test_config_t *config);
void write_test_results_file(FILE *file, const test_results_t *results, const test_config_t *config, int is_suite);
void calculate_baseline_adjusted_times(uint64_t baseline_rtt, uint64_t mean, uint64_t min, uint64_t max,
                                       uint64_t *adj_mean, uint64_t *adj_min, uint64_t *adj_max);

// Baseline RTT calculation utilities
static inline void apply_baseline_rtt_console(uint64_t baseline_rtt, uint64_t mean, uint64_t min, uint64_t max)
{
    if (baseline_rtt > 0)
    {
        uint64_t adjusted_mean = mean > baseline_rtt ? mean - baseline_rtt : 0;
        uint64_t adjusted_min = min > baseline_rtt ? min - baseline_rtt : 0;
        uint64_t adjusted_max = max > baseline_rtt ? max - baseline_rtt : 0;
        printf("Baseline RTT: %lu ns\n", baseline_rtt);
        printf("Adjusted mean processing time: %lu ns\n", adjusted_mean);
        printf("Adjusted min processing time: %lu ns\n", adjusted_min);
        printf("Adjusted max processing time: %lu ns\n", adjusted_max);
    }
}

static inline void apply_baseline_rtt_file(FILE *file, uint64_t baseline_rtt, uint64_t mean, uint64_t min, uint64_t max)
{
    if (baseline_rtt > 0)
    {
        uint64_t adjusted_mean = mean > baseline_rtt ? mean - baseline_rtt : 0;
        uint64_t adjusted_min = min > baseline_rtt ? min - baseline_rtt : 0;
        uint64_t adjusted_max = max > baseline_rtt ? max - baseline_rtt : 0;
        fprintf(file, "Baseline RTT: %lu ns\n", baseline_rtt);
        fprintf(file, "Adjusted mean processing time: %lu ns\n", adjusted_mean);
        fprintf(file, "Adjusted min processing time: %lu ns\n", adjusted_min);
        fprintf(file, "Adjusted max processing time: %lu ns\n", adjusted_max);
    }
}

// Common usage printing
static inline void print_usage_base(const char *program_name)
{
    printf("Usage: %s [OPTIONS]\n", program_name);
    printf("\nOptions:\n");
    printf("  --config FILE          Configuration file path (required)\n");
    printf("  --interface IFACE      Network interface to bind to (e.g., eth0)\n");
    printf("  --num-joins N          Number of JOIN messages to send (default: run test suite)\n");
    printf("  --joins-list LIST      Comma-separated list of join counts (e.g., \"10,1000,10000\")\n");
    printf("  --repetitions N        Number of repetitions for statistical consistency (default: 1)\n");
    printf("  --test-type TYPE       Test type: XDP, TC, or US (default: US)\n");
    printf("  --delay MS             Delay in milliseconds between requests (default: 0)\n");
    printf("  --baseline-rtt NS      Baseline RTT in nanoseconds to subtract (default: 0)\n");
    printf("  --inter-test-delay S   Delay in seconds between test sizes (default: 2)\n");
    printf("  --inter-rep-delay S    Delay in seconds between repetitions (default: 1)\n");
    printf("  --no-file             Disable file output (for isolated testing)\n");
    printf("  --help                Show this help message\n");
    printf("\nExamples:\n");
    printf("  %s --config peer.conf --test-type XDP --delay 2\n", program_name);
    printf("  %s --config peer.conf --interface eth0 --num-joins 1000\n", program_name);
    printf("  %s --config peer.conf --joins-list \"10,1000,10000\" --repetitions 10\n", program_name);
    printf("  %s --config peer.conf --joins-list \"100000\" --repetitions 5 --no-file\n", program_name);
    printf("  %s --config peer.conf --test-type XDP --baseline-rtt 1500000 --interface eth1\n", program_name);
}

// Common argument parsing
static inline int parse_args_common(int argc, char *argv[], test_config_t *config)
{
    config->config_file = NULL;
    config->num_joins = -1; // -1 means run test suite
    config->test_type = "US";
    config->delay_ms = 0;
    config->baseline_rtt = 0;
    config->no_file_output = 0;
    config->rp_addr = NULL;
    config->joins_list = NULL;
    config->repetitions = 1;
    config->use_list_mode = 0;
    config->inter_test_delay = INTER_TEST_DELAY;
    config->inter_rep_delay = 1;
    config->interface = NULL;

    static struct option long_options[] = {
        {"config", required_argument, 0, 'c'},
        {"interface", required_argument, 0, 'i'},
        {"num-joins", required_argument, 0, 'n'},
        {"joins-list", required_argument, 0, 'l'},
        {"repetitions", required_argument, 0, 'r'},
        {"test-type", required_argument, 0, 't'},
        {"delay", required_argument, 0, 'd'},
        {"baseline-rtt", required_argument, 0, 'b'},
        {"inter-test-delay", required_argument, 0, 'T'},
        {"inter-rep-delay", required_argument, 0, 'R'},
        {"no-file", no_argument, 0, 'f'},
        {"help", no_argument, 0, 'h'},
        {0, 0, 0, 0}};

    int opt;
    int option_index = 0;

    while ((opt = getopt_long(argc, argv, "c:i:n:l:r:t:d:b:T:R:fh", long_options, &option_index)) != -1)
    {
        switch (opt)
        {
        case 'c':
            config->config_file = optarg;
            break;
        case 'i':
            config->interface = optarg;
            break;
        case 'n':
            config->num_joins = atoi(optarg);
            if (config->num_joins <= 0)
            {
                fprintf(stderr, "Error: num-joins must be positive\n");
                return -1;
            }
            break;
        case 'l':
            config->joins_list = optarg;
            config->use_list_mode = 1;
            break;
        case 'r':
            config->repetitions = atoi(optarg);
            if (config->repetitions <= 0)
            {
                fprintf(stderr, "Error: repetitions must be positive\n");
                return -1;
            }
            break;
        case 't':
            config->test_type = optarg;
            if (strcmp(config->test_type, "XDP") != 0 && strcmp(config->test_type, "TC") != 0 && strcmp(config->test_type, "US") != 0)
            {
                fprintf(stderr, "Error: test-type must be XDP, TC, or US\n");
                return -1;
            }
            break;
        case 'd':
            config->delay_ms = atoi(optarg);
            if (config->delay_ms < 0)
            {
                fprintf(stderr, "Error: delay must be non-negative\n");
                return -1;
            }
            break;
        case 'b':
            config->baseline_rtt = strtoull(optarg, NULL, 10);
            if (config->baseline_rtt == 0 && strcmp(optarg, "0") != 0)
            {
                fprintf(stderr, "Error: baseline-rtt must be a valid number\n");
                return -1;
            }
            break;
        case 'T':
            config->inter_test_delay = atoi(optarg);
            if (config->inter_test_delay < 0)
            {
                fprintf(stderr, "Error: inter-test-delay must be non-negative\n");
                return -1;
            }
            break;
        case 'R':
            config->inter_rep_delay = atoi(optarg);
            if (config->inter_rep_delay < 0)
            {
                fprintf(stderr, "Error: inter-rep-delay must be non-negative\n");
                return -1;
            }
            break;
        case 'f':
            config->no_file_output = 1;
            break;
        case 'h':
            return 1; // Help requested
        case '?':
            return -1; // Error
        default:
            abort();
        }
    }

    return 0; // Success
}

// Common config validation and setup
static inline int setup_config(test_config_t *config)
{
    if (!config->config_file)
    {
        fprintf(stderr, "Error: --config is required\n");
        return -1;
    }

    config->rp_addr = get_value_from_config(config->config_file, "RP_ADDRESS");
    if (!config->rp_addr)
    {
        fprintf(stderr, "Failed to parse RP_ADDRESS from config\n");
        return -1;
    }

    return 0;
}

// Common config printing
static inline void print_config_common(const test_config_t *config, const char *variant)
{
    printf("Performance Test Configuration%s:\n", variant);
    printf("  Config file: %s\n", config->config_file);
    printf("  RP Address: %s\n", config->rp_addr);
    printf("  Interface: %s\n", config->interface ? config->interface : "auto");
    printf("  Test type: %s\n", config->test_type);
    printf("  Delay between requests: %d ms\n", config->delay_ms);
    printf("  Baseline RTT: %lu ns\n", config->baseline_rtt);
    printf("  File output: %s\n", config->no_file_output ? "disabled" : "enabled");
}

// Common filename generation
static inline char *generate_filename_common(const test_config_t *config, const char *variant)
{
    static char filename[256];
    time_t now = time(NULL);
    struct tm *tm_now = localtime(&now);

    // If using list mode, don't add number suffix to filename
    if (config->use_list_mode || config->num_joins <= 0)
    {
        snprintf(filename, sizeof(filename),
                 "results/performance_test%s_%04d-%02d-%02d_%02d-%02d-%02d_%s.txt",
                 variant, tm_now->tm_year + 1900, tm_now->tm_mon + 1, tm_now->tm_mday,
                 tm_now->tm_hour, tm_now->tm_min, tm_now->tm_sec, config->test_type);
    }
    else
    {
        // Single num_joins value - include number in filename
        snprintf(filename, sizeof(filename),
                 "results/performance_test%s_%04d-%02d-%02d_%02d-%02d-%02d_%d_%s.txt",
                 variant, tm_now->tm_year + 1900, tm_now->tm_mon + 1, tm_now->tm_mday,
                 tm_now->tm_hour, tm_now->tm_min, tm_now->tm_sec, config->num_joins, config->test_type);
    }

    return filename;
}

// Common file creation
static inline FILE *create_file_common(const test_config_t *config, const char *variant)
{
    if (config->no_file_output)
    {
        return NULL;
    }

    if (mkdir("results", 0755) != 0 && errno != EEXIST)
    {
        fprintf(stderr, "Warning: Could not create results directory\n");
    }

    char *filename = generate_filename_common(config, variant);
    FILE *file = fopen(filename, "w");

    if (file)
    {
        printf("Results will be written to: %s\n", filename);
    }
    else
    {
        fprintf(stderr, "Warning: Could not create results file: %s\n", filename);
    }

    return file;
}

static inline int parse_joins_list(const char *list_str, int **joins_array, int *count)
{
    if (!list_str || !joins_array || !count)
        return -1;

    int num_values = 1;
    for (const char *p = list_str; *p; p++)
    {
        if (*p == ',')
            num_values++;
    }

    *joins_array = malloc(num_values * sizeof(int));
    if (!*joins_array)
        return -1;

    char *list_copy = strdup(list_str);
    if (!list_copy)
    {
        free(*joins_array);
        return -1;
    }

    *count = 0;
    char *token = strtok(list_copy, ",");
    while (token && *count < num_values)
    {
        int value = atoi(token);
        if (value <= 0)
        {
            fprintf(stderr, "Error: Invalid join count in list: %s\n", token);
            free(*joins_array);
            free(list_copy);
            return -1;
        }
        (*joins_array)[*count] = value;
        (*count)++;
        token = strtok(NULL, ",");
    }

    free(list_copy);
    return 0;
}

static inline void calculate_aggregated_stats(const test_results_t *results, int num_results,
                                              aggregated_results_t *aggregated)
{
    if (!results || !aggregated || num_results <= 0)
        return;

    aggregated->repetitions = num_results;
    aggregated->mean_success_rate = 0.0;
    aggregated->success_rate_variance = 0.0;
    aggregated->mean_rtt = 0;
    aggregated->rtt_variance = 0;
    aggregated->mean_min_rtt = 0;
    aggregated->mean_max_rtt = 0;
    aggregated->overall_min_rtt = UINT64_MAX;
    aggregated->overall_max_rtt = 0;

    for (int i = 0; i < num_results; i++)
    {
        aggregated->mean_success_rate += results[i].success_rate;
        aggregated->mean_rtt += results[i].mean_response_time;
        aggregated->mean_min_rtt += results[i].min_response_time;
        aggregated->mean_max_rtt += results[i].max_response_time;

        if (results[i].min_response_time < aggregated->overall_min_rtt)
            aggregated->overall_min_rtt = results[i].min_response_time;
        if (results[i].max_response_time > aggregated->overall_max_rtt)
            aggregated->overall_max_rtt = results[i].max_response_time;
    }

    aggregated->mean_success_rate /= num_results;
    aggregated->mean_rtt /= num_results;
    aggregated->mean_min_rtt /= num_results;
    aggregated->mean_max_rtt /= num_results;

    for (int i = 0; i < num_results; i++)
    {
        double success_diff = results[i].success_rate - aggregated->mean_success_rate;
        aggregated->success_rate_variance += success_diff * success_diff;

        uint64_t rtt_diff = results[i].mean_response_time > aggregated->mean_rtt ?
                           results[i].mean_response_time - aggregated->mean_rtt :
                           aggregated->mean_rtt - results[i].mean_response_time;
        aggregated->rtt_variance += rtt_diff * rtt_diff;
    }

    aggregated->success_rate_variance /= num_results;
    aggregated->rtt_variance /= num_results;

    if (aggregated->overall_min_rtt == UINT64_MAX)
        aggregated->overall_min_rtt = 0;
}

static inline void write_aggregated_results(FILE *file, const aggregated_results_t *agg)
{
    if (!file || !agg)
        return;

    fprintf(file, "\n=== AGGREGATED STATISTICS (%d repetitions) ===\n", agg->repetitions);
    fprintf(file, "Mean success rate: %.2f%% (variance: %.4f)\n",
            agg->mean_success_rate, agg->success_rate_variance);
    fprintf(file, "Mean RTT: %lu ns (variance: %lu)\n",
            agg->mean_rtt, agg->rtt_variance);
    fprintf(file, "Mean minimum RTT: %lu ns\n", agg->mean_min_rtt);
    fprintf(file, "Mean maximum RTT: %lu ns\n", agg->mean_max_rtt);
    fprintf(file, "Overall minimum RTT: %lu ns\n", agg->overall_min_rtt);
    fprintf(file, "Overall maximum RTT: %lu ns\n", agg->overall_max_rtt);
    fprintf(file, "Success rate standard deviation: %.2f%%\n",
            sqrt(agg->success_rate_variance));
    fprintf(file, "RTT standard deviation: %.0f ns\n", sqrt((double)agg->rtt_variance));
}

#endif