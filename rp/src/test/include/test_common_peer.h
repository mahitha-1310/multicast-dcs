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

// Common test configuration structure
typedef struct {
    const char *config_file;
    int num_joins;
    const char *test_type;
    int delay_ms;
    uint64_t baseline_rtt_ns;
    int no_file_output;
    const char *rp_addr;
} test_config_t;

// Test results structure
typedef struct {
    int total_sent;
    int total_received;
    double success_rate;
    double total_test_time_ms;
    uint64_t mean_response_time_ns;
    uint64_t min_response_time_ns;
    uint64_t max_response_time_ns;
    uint64_t baseline_rtt_ns;
} test_results_t;

// Common constants
#define MAX_JOINS 1000000
#define INTER_TEST_DELAY 2

static const int TEST_SUITE_SIZES[] = {10, 100, 1000, 10000, 100000};
static const int TEST_SUITE_COUNT = 5;

// Common function declarations
void print_usage_common(const char *program_name, const char *variant);
int parse_common_args(int argc, char *argv[], test_config_t *config);
int validate_config(const test_config_t *config);
void print_config(const test_config_t *config, const char *variant);
char* generate_results_filename(const test_config_t *config, const char *variant);
FILE* create_results_file(const char *filename, const test_config_t *config, const char *variant);
void write_test_results_header(FILE *file, const test_config_t *config, const char *variant);
void write_test_results_footer(FILE *file);
void print_test_results_console(const test_results_t *results, const test_config_t *config);
void write_test_results_file(FILE *file, const test_results_t *results, const test_config_t *config, int is_suite);
void calculate_baseline_adjusted_times(uint64_t baseline_rtt_ns, uint64_t mean_ns, uint64_t min_ns, uint64_t max_ns,
                                     uint64_t *adj_mean, uint64_t *adj_min, uint64_t *adj_max);

// Baseline RTT calculation utilities
static inline void apply_baseline_rtt_console(uint64_t baseline_rtt_ns, uint64_t mean_ns, uint64_t min_ns, uint64_t max_ns) {
    if (baseline_rtt_ns > 0) {
        uint64_t adjusted_mean_ns = mean_ns > baseline_rtt_ns ? mean_ns - baseline_rtt_ns : 0;
        uint64_t adjusted_min_ns = min_ns > baseline_rtt_ns ? min_ns - baseline_rtt_ns : 0;
        uint64_t adjusted_max_ns = max_ns > baseline_rtt_ns ? max_ns - baseline_rtt_ns : 0;
        printf("Baseline RTT: %lu ns\n", baseline_rtt_ns);
        printf("Adjusted mean processing time: %lu ns\n", adjusted_mean_ns);
        printf("Adjusted min processing time: %lu ns\n", adjusted_min_ns);
        printf("Adjusted max processing time: %lu ns\n", adjusted_max_ns);
    }
}

static inline void apply_baseline_rtt_file(FILE *file, uint64_t baseline_rtt_ns, uint64_t mean_ns, uint64_t min_ns, uint64_t max_ns) {
    if (baseline_rtt_ns > 0) {
        uint64_t adjusted_mean_ns = mean_ns > baseline_rtt_ns ? mean_ns - baseline_rtt_ns : 0;
        uint64_t adjusted_min_ns = min_ns > baseline_rtt_ns ? min_ns - baseline_rtt_ns : 0;
        uint64_t adjusted_max_ns = max_ns > baseline_rtt_ns ? max_ns - baseline_rtt_ns : 0;
        fprintf(file, "Baseline RTT: %lu ns\n", baseline_rtt_ns);
        fprintf(file, "Adjusted mean processing time: %lu ns\n", adjusted_mean_ns);
        fprintf(file, "Adjusted min processing time: %lu ns\n", adjusted_min_ns);
        fprintf(file, "Adjusted max processing time: %lu ns\n", adjusted_max_ns);
    }
}

// Common usage printing
static inline void print_usage_base(const char *program_name) {
    printf("Usage: %s [OPTIONS]\n", program_name);
    printf("\nOptions:\n");
    printf("  --config FILE          Configuration file path (required)\n");
    printf("  --num-joins N          Number of JOIN messages to send (default: run test suite)\n");
    printf("  --test-type TYPE       Test type: XDP, TC, or US (default: US)\n");
    printf("  --delay MS             Delay in milliseconds between requests (default: 0)\n");
    printf("  --baseline-rtt NS      Baseline RTT in nanoseconds to subtract (default: 0)\n");
    printf("  --no-file             Disable file output (for isolated testing)\n");
    printf("  --help                Show this help message\n");
    printf("\nExamples:\n");
    printf("  %s --config peer.conf --test-type XDP --delay 2\n", program_name);
    printf("  %s --config peer.conf --num-joins 1000 --test-type TC\n", program_name);
    printf("  %s --config peer.conf --num-joins 500 --delay 1 --no-file\n", program_name);
    printf("  %s --config peer.conf --test-type XDP --baseline-rtt 1500000\n", program_name);
}

// Common argument parsing
static inline int parse_args_common(int argc, char *argv[], test_config_t *config) {
    config->config_file = NULL;
    config->num_joins = -1;  // -1 means run test suite
    config->test_type = "US";
    config->delay_ms = 0;
    config->baseline_rtt_ns = 0;
    config->no_file_output = 0;
    config->rp_addr = NULL;
    
    static struct option long_options[] = {
        {"config", required_argument, 0, 'c'},
        {"num-joins", required_argument, 0, 'n'},
        {"test-type", required_argument, 0, 't'},
        {"delay", required_argument, 0, 'd'},
        {"baseline-rtt", required_argument, 0, 'b'},
        {"no-file", no_argument, 0, 'f'},
        {"help", no_argument, 0, 'h'},
        {0, 0, 0, 0}
    };
    
    int opt;
    int option_index = 0;
    
    while ((opt = getopt_long(argc, argv, "c:n:t:d:b:fh", long_options, &option_index)) != -1) {
        switch (opt) {
            case 'c':
                config->config_file = optarg;
                break;
            case 'n':
                config->num_joins = atoi(optarg);
                if (config->num_joins <= 0 || config->num_joins > MAX_JOINS) {
                    fprintf(stderr, "Error: num-joins must be between 1 and %d\n", MAX_JOINS);
                    return -1;
                }
                break;
            case 't':
                config->test_type = optarg;
                if (strcmp(config->test_type, "XDP") != 0 && strcmp(config->test_type, "TC") != 0 && strcmp(config->test_type, "US") != 0) {
                    fprintf(stderr, "Error: test-type must be XDP, TC, or US\n");
                    return -1;
                }
                break;
            case 'd':
                config->delay_ms = atoi(optarg);
                if (config->delay_ms < 0) {
                    fprintf(stderr, "Error: delay must be non-negative\n");
                    return -1;
                }
                break;
            case 'b':
                config->baseline_rtt_ns = strtoull(optarg, NULL, 10);
                if (config->baseline_rtt_ns == 0 && strcmp(optarg, "0") != 0) {
                    fprintf(stderr, "Error: baseline-rtt must be a valid number\n");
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
static inline int setup_config(test_config_t *config) {
    if (!config->config_file) {
        fprintf(stderr, "Error: --config is required\n");
        return -1;
    }
    
    config->rp_addr = get_value_from_config(config->config_file, "RP_ADDRESS");
    if (!config->rp_addr) {
        fprintf(stderr, "Failed to parse RP_ADDRESS from config\n");
        return -1;
    }
    
    return 0;
}

// Common config printing
static inline void print_config_common(const test_config_t *config, const char *variant) {
    printf("Performance Test Configuration%s:\n", variant);
    printf("  Config file: %s\n", config->config_file);
    printf("  RP Address: %s\n", config->rp_addr);
    printf("  Test type: %s\n", config->test_type);
    printf("  Delay between requests: %d ms\n", config->delay_ms);
    printf("  Baseline RTT: %lu ns\n", config->baseline_rtt_ns);
    printf("  File output: %s\n", config->no_file_output ? "disabled" : "enabled");
}

// Common filename generation
static inline char* generate_filename_common(const test_config_t *config, const char *variant) {
    static char filename[256];
    time_t now = time(NULL);
    struct tm *tm_now = localtime(&now);
    
    if (config->num_joins > 0) {
        snprintf(filename, sizeof(filename),
                 "results/performance_test%s_%04d-%02d-%02d_%02d-%02d-%02d_%d_%s.txt",
                 variant, tm_now->tm_year + 1900, tm_now->tm_mon + 1, tm_now->tm_mday,
                 tm_now->tm_hour, tm_now->tm_min, tm_now->tm_sec, config->num_joins, config->test_type);
    } else {
        snprintf(filename, sizeof(filename),
                 "results/performance_test%s_%04d-%02d-%02d_%02d-%02d-%02d_%s.txt",
                 variant, tm_now->tm_year + 1900, tm_now->tm_mon + 1, tm_now->tm_mday,
                 tm_now->tm_hour, tm_now->tm_min, tm_now->tm_sec, config->test_type);
    }
    
    return filename;
}

// Common file creation
static inline FILE* create_file_common(const test_config_t *config, const char *variant) {
    if (config->no_file_output) {
        return NULL;
    }
    
    if (mkdir("results", 0755) != 0 && errno != EEXIST) {
        fprintf(stderr, "Warning: Could not create results directory\n");
    }
    
    char *filename = generate_filename_common(config, variant);
    FILE *file = fopen(filename, "w");
    
    if (file) {
        printf("Results will be written to: %s\n", filename);
    } else {
        fprintf(stderr, "Warning: Could not create results file: %s\n", filename);
    }
    
    return file;
}

#endif