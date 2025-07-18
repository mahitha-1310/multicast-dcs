#define _GNU_SOURCE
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
#include "../common/util.h"
#include "../common/network.h"
#include "../common/constants.h"
#include "../interface/mcds.h"
#include "../interface/types.h"
#include "include/test_utils.h"

typedef struct
{
  struct timespec send_time;
  int replied;
  int seq_num;
} join_test_t;

typedef struct
{
  int sockfd;
  struct sockaddr_in6 *dest;
  const char *rp_addr;
  int num_joins;
  join_test_t *tests;
  int *send_complete;
  int delay_ms;
} send_thread_data_t;

typedef struct
{
  int sockfd;
  int num_joins;
  join_test_t *tests;
  int *replies_received;
  uint64_t *total_response_time_ns;
  uint64_t *min_time_ns;
  uint64_t *max_time_ns;
  int *send_complete;
  pthread_mutex_t *stats_mutex;
} recv_thread_data_t;


int run_test(int num_joins, const char *rp_addr, FILE *results_file, const char *test_type, int delay_ms, uint64_t baseline_rtt_ns);
void* send_thread(void* arg);
void* recv_thread(void* arg);

void print_usage(const char *program_name) {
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

int main(int argc, char *argv[])
{
    const char *config_file = NULL;
    int num_joins = -1;  // -1 means run test suite
    const char *test_type = "US";
    int delay_ms = 0;
    uint64_t baseline_rtt_ns = 0;
    int no_file_output = 0;
    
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
                config_file = optarg;
                break;
            case 'n':
                num_joins = atoi(optarg);
                if (num_joins <= 0 || num_joins > 1000000) {
                    fprintf(stderr, "Error: num-joins must be between 1 and 1000000\n");
                    return EXIT_FAILURE;
                }
                break;
            case 't':
                test_type = optarg;
                if (strcmp(test_type, "XDP") != 0 && strcmp(test_type, "TC") != 0 && strcmp(test_type, "US") != 0) {
                    fprintf(stderr, "Error: test-type must be XDP, TC, or US\n");
                    return EXIT_FAILURE;
                }
                break;
            case 'd':
                delay_ms = atoi(optarg);
                if (delay_ms < 0) {
                    fprintf(stderr, "Error: delay must be non-negative\n");
                    return EXIT_FAILURE;
                }
                break;
            case 'b':
                baseline_rtt_ns = strtoull(optarg, NULL, 10);
                if (baseline_rtt_ns == 0 && strcmp(optarg, "0") != 0) {
                    fprintf(stderr, "Error: baseline-rtt must be a valid number\n");
                    return EXIT_FAILURE;
                }
                break;
            case 'f':
                no_file_output = 1;
                break;
            case 'h':
                print_usage(argv[0]);
                return EXIT_SUCCESS;
            case '?':
                print_usage(argv[0]);
                return EXIT_FAILURE;
            default:
                abort();
        }
    }
    
    if (!config_file) {
        fprintf(stderr, "Error: --config is required\n");
        print_usage(argv[0]);
        return EXIT_FAILURE;
    }
    
    const char *rp_addr = get_value_from_config(config_file, "RP_ADDRESS");
    if (!rp_addr) {
        fprintf(stderr, "Failed to parse RP_ADDRESS from config\n");
        return EXIT_FAILURE;
    }
    
    printf("Performance Test Configuration:\n");
    printf("  Config file: %s\n", config_file);
    printf("  RP Address: %s\n", rp_addr);
    printf("  Test type: %s\n", test_type);
    printf("  Delay between requests: %d ms\n", delay_ms);
    printf("  Baseline RTT: %lu ns\n", baseline_rtt_ns);
    printf("  File output: %s\n", no_file_output ? "disabled" : "enabled");
    
    if (num_joins > 0) {
        printf("  Mode: Single test (%d JOIN messages)\n\n", num_joins);
        
        FILE *output_file = NULL;
        if (!no_file_output) {
            if (mkdir("results", 0755) != 0 && errno != EEXIST) {
                fprintf(stderr, "Warning: Could not create results directory\n");
            }
            
            time_t now = time(NULL);
            struct tm *tm_now = localtime(&now);
            char filename[256];
            snprintf(filename, sizeof(filename),
                     "results/performance_test_%04d-%02d-%02d_%02d-%02d-%02d_%d_%s.txt",
                     tm_now->tm_year + 1900, tm_now->tm_mon + 1, tm_now->tm_mday,
                     tm_now->tm_hour, tm_now->tm_min, tm_now->tm_sec, num_joins, test_type);
            
            output_file = fopen(filename, "w");
            if (output_file) {
                printf("Results will be written to: %s\n", filename);
            } else {
                fprintf(stderr, "Warning: Could not create results file: %s\n", filename);
            }
        }
        
        return run_test(num_joins, rp_addr, output_file, test_type, delay_ms, baseline_rtt_ns);
    } else {
        printf("  Mode: Test suite (10, 100, 1K, 10K, 100K messages)\n\n");
        
        FILE *suite_results_file = NULL;
        char filename[256] = "";
        
        if (!no_file_output) {
            if (mkdir("results", 0755) != 0 && errno != EEXIST) {
                fprintf(stderr, "Warning: Could not create results directory\n");
            }
            
            time_t now = time(NULL);
            struct tm *tm_now = localtime(&now);
            snprintf(filename, sizeof(filename),
                     "results/performance_test_%04d-%02d-%02d_%02d-%02d-%02d_%s.txt",
                     tm_now->tm_year + 1900, tm_now->tm_mon + 1, tm_now->tm_mday,
                     tm_now->tm_hour, tm_now->tm_min, tm_now->tm_sec, test_type);
            
            suite_results_file = fopen(filename, "w");
            if (!suite_results_file) {
                fprintf(stderr, "Error: Could not create results file: %s\n", filename);
                return EXIT_FAILURE;
            }
            
            printf("Results will be written to: %s\n", filename);
            
            fprintf(suite_results_file, "=== PERFORMANCE TEST SUITE RESULTS ===\n");
            time_t now2 = time(NULL);
            struct tm *tm_now2 = localtime(&now2);
            fprintf(suite_results_file, "Test Date: %04d-%02d-%02d %02d:%02d:%02d\n",
                    tm_now2->tm_year + 1900, tm_now2->tm_mon + 1, tm_now2->tm_mday,
                    tm_now2->tm_hour, tm_now2->tm_min, tm_now2->tm_sec);
            fprintf(suite_results_file, "RP Address: %s\n", rp_addr);
            fprintf(suite_results_file, "Test Type: %s\n", test_type);
            fprintf(suite_results_file, "Delay between requests: %d ms\n", delay_ms);
        }
        
        int test_sizes[] = {10, 100, 1000, 10000, 100000};
        int num_tests = sizeof(test_sizes) / sizeof(test_sizes[0]);
        
        printf("Test sizes: ");
        for (int i = 0; i < num_tests; i++) {
            printf("%d%s", test_sizes[i], (i < num_tests - 1) ? ", " : "\n");
        }
        printf("\n");
        
        if (suite_results_file) {
            fprintf(suite_results_file, "Test Sizes: ");
            for (int i = 0; i < num_tests; i++) {
                fprintf(suite_results_file, "%d%s", test_sizes[i], (i < num_tests - 1) ? ", " : "\n");
            }
            fprintf(suite_results_file, "\n");
        }
        
        for (int i = 0; i < num_tests; i++) {
            printf("=== Running test %d/%d: %d JOIN messages ===\n", i + 1, num_tests, test_sizes[i]);
            int result = run_test(test_sizes[i], rp_addr, suite_results_file, test_type, delay_ms, baseline_rtt_ns);
            if (result != EXIT_SUCCESS) {
                fprintf(stderr, "Test failed with %d JOIN messages\n", test_sizes[i]);
                if (suite_results_file) fclose(suite_results_file);
                return result;
            }
            if (i < num_tests - 1) {
                printf("Waiting 2 seconds before next test...\n\n");
                sleep(2);
            }
        }
        
        if (suite_results_file) {
            fprintf(suite_results_file, "=== ALL TESTS COMPLETED SUCCESSFULLY ===\n");
            fclose(suite_results_file);
            printf("Results written to: %s\n", filename);
        }
        
        printf("=== All tests completed successfully ===\n");
        return EXIT_SUCCESS;
    }
}

void* send_thread(void* arg)
{
  send_thread_data_t *data = (send_thread_data_t*)arg;
  
  printf("Starting to send %d JOIN messages...\n", data->num_joins);
  
  for (int i = 0; i < data->num_joins; i++)
  {
    clock_gettime(CLOCK_MONOTONIC, &data->tests[i].send_time);
    data->tests[i].seq_num = i;
    data->tests[i].replied = 0;

    if (send_mcds_message_test(data->sockfd, data->dest, JOIN, data->rp_addr) < 0)
    {
      printf("Failed to send JOIN message %d\n", i + 1);
      continue;
    }

    // User-configurable delay between messages
    if (data->delay_ms > 0)
    {
      usleep(data->delay_ms * 1000); // Convert ms to microseconds
    }
  }
  
  printf("Finished sending %d JOIN messages\n", data->num_joins);
  *data->send_complete = 1;
  return NULL;
}

void* recv_thread(void* arg)
{
  recv_thread_data_t *data = (recv_thread_data_t*)arg;
  
  struct timespec timeout_start;
  clock_gettime(CLOCK_MONOTONIC, &timeout_start);
  
  printf("Starting to receive replies...\n");
  
  while (*data->replies_received < data->num_joins)
  {
    fd_set readfds;
    FD_ZERO(&readfds);
    FD_SET(data->sockfd, &readfds);

    struct timeval tv = {.tv_sec = 0, .tv_usec = 10000}; // 10ms timeout

    int ret = select(data->sockfd + 1, &readfds, NULL, NULL, &tv);
    if (ret < 0)
    {
      perror("select");
      break;
    }

    if (ret == 0)
    {
      // Check overall timeout (10 seconds after sending is complete)
      struct timespec now;
      clock_gettime(CLOCK_MONOTONIC, &now);
      if (*data->send_complete && timespec_diff_ms(&timeout_start, &now) > 10000.0)
      {
        printf("Timeout waiting for replies after 10 seconds\n");
        break;
      }
      continue;
    }

    if (FD_ISSET(data->sockfd, &readfds))
    {
      struct sockaddr_in6 src_addr = {};
      char src_ip[INET6_ADDRSTRLEN];
      mcds_i msg;
      struct timespec recv_time;

      clock_gettime(CLOCK_MONOTONIC, &recv_time);

      if (recv_mcds_message_test(data->sockfd, &msg, &src_addr, src_ip, sizeof(src_ip)) == 0)
      {
        if (msg.state == JOIN_ACK)
        {
          pthread_mutex_lock(data->stats_mutex);
          
          // Since RP processes requests in sequence and responses are in order,
          // match this response to the next expected reply
          if (*data->replies_received < data->num_joins)
          {
            int matched_idx = *data->replies_received;
            uint64_t response_time_ns = timespec_diff_ns(&data->tests[matched_idx].send_time, &recv_time);
            data->tests[matched_idx].replied = 1;

            *data->total_response_time_ns += response_time_ns;
            if (response_time_ns < *data->min_time_ns)
              *data->min_time_ns = response_time_ns;
            if (response_time_ns > *data->max_time_ns)
              *data->max_time_ns = response_time_ns;

            (*data->replies_received)++;

            if (*data->replies_received % 1000 == 0 || *data->replies_received == data->num_joins)
            {
              printf("Received %d/%d replies (last RTT: %lu ns)\n", *data->replies_received, data->num_joins, response_time_ns);
            }
          }
          
          pthread_mutex_unlock(data->stats_mutex);
        }
      }
    }
  }
  
  printf("Finished receiving replies\n");
  return NULL;
}

int run_test(int num_joins, const char *rp_addr, FILE *results_file, const char *test_type, int delay_ms, uint64_t baseline_rtt_ns)
{
  int sockfd;
  int is_suite_test = (results_file != NULL);

  printf("Performance Test Configuration:\n");
  printf("  RP_ADDRESS: %s\n", rp_addr);
  printf("  Number of JOINs: %d\n", num_joins);
  printf("  Delay between requests: %d ms\n", delay_ms);
  printf("  IP_PORT: %d\n\n", IP_PORT);

  sockfd = create_ipv6_raw_socket_test(IP_PORT);
  if (sockfd < 0)
  {
    return EXIT_FAILURE;
  }

  struct sockaddr_in6 dest = {0};
  if (parse_ipv6_address(rp_addr, &dest) < 0)
  {
    close(sockfd);
    return EXIT_FAILURE;
  }

  join_test_t *tests = calloc(num_joins, sizeof(join_test_t));
  if (!tests)
  {
    fprintf(stderr, "Failed to allocate memory for test tracking\n");
    close(sockfd);
    return EXIT_FAILURE;
  }

  printf("Starting performance test with separate send/receive threads...\n");
  struct timespec test_start, test_end;
  clock_gettime(CLOCK_MONOTONIC, &test_start);

  // Thread synchronization variables
  pthread_t send_tid, recv_tid;
  pthread_mutex_t stats_mutex = PTHREAD_MUTEX_INITIALIZER;
  int send_complete = 0;
  int replies_received = 0;
  uint64_t total_response_time_ns = 0;
  uint64_t min_time_ns = UINT64_MAX;
  uint64_t max_time_ns = 0;

  // Setup thread data
  send_thread_data_t send_data = {
    .sockfd = sockfd,
    .dest = &dest,
    .rp_addr = rp_addr,
    .num_joins = num_joins,
    .tests = tests,
    .send_complete = &send_complete,
    .delay_ms = delay_ms
  };

  recv_thread_data_t recv_data = {
    .sockfd = sockfd,
    .num_joins = num_joins,
    .tests = tests,
    .replies_received = &replies_received,
    .total_response_time_ns = &total_response_time_ns,
    .min_time_ns = &min_time_ns,
    .max_time_ns = &max_time_ns,
    .send_complete = &send_complete,
    .stats_mutex = &stats_mutex
  };

  // Start threads
  if (pthread_create(&recv_tid, NULL, recv_thread, &recv_data) != 0)
  {
    fprintf(stderr, "Failed to create receive thread\n");
    free(tests);
    close(sockfd);
    return EXIT_FAILURE;
  }

  if (pthread_create(&send_tid, NULL, send_thread, &send_data) != 0)
  {
    fprintf(stderr, "Failed to create send thread\n");
    pthread_cancel(recv_tid);
    free(tests);
    close(sockfd);
    return EXIT_FAILURE;
  }

  // Wait for threads to complete
  pthread_join(send_tid, NULL);
  pthread_join(recv_tid, NULL);
  
  pthread_mutex_destroy(&stats_mutex);

  clock_gettime(CLOCK_MONOTONIC, &test_end);
  double total_test_time = timespec_diff_ms(&test_start, &test_end);

  FILE *output_file = results_file;
  int should_close_file = 0;

  if (!is_suite_test)
  {
    if (mkdir("results", 0755) != 0 && errno != EEXIST)
    {
      fprintf(stderr, "Warning: Could not create results directory\n");
    }

    time_t now = time(NULL);
    struct tm *tm_now = localtime(&now);
    char filename[256];
    snprintf(filename, sizeof(filename),
             "results/performance_test_%04d-%02d-%02d_%02d-%02d-%02d_%d_%s.txt",
             tm_now->tm_year + 1900, tm_now->tm_mon + 1, tm_now->tm_mday,
             tm_now->tm_hour, tm_now->tm_min, tm_now->tm_sec, num_joins, test_type);

    output_file = fopen(filename, "w");
    should_close_file = 1;

    if (output_file)
    {
      printf("Results written to: %s\n", filename);
    }
    else
    {
      fprintf(stderr, "Warning: Could not write results file: %s\n", filename);
    }
  }

  if (output_file)
  {
    if (is_suite_test)
    {
      fprintf(output_file, "--- Test with %d JOIN messages ---\n", num_joins);
    }
    else
    {
      fprintf(output_file, "=== PERFORMANCE TEST RESULTS ===\n");
      time_t now = time(NULL);
      struct tm *tm_now = localtime(&now);
      fprintf(output_file, "Test Date: %04d-%02d-%02d %02d:%02d:%02d\n",
              tm_now->tm_year + 1900, tm_now->tm_mon + 1, tm_now->tm_mday,
              tm_now->tm_hour, tm_now->tm_min, tm_now->tm_sec);
      fprintf(output_file, "RP Address: %s\n", rp_addr);
      fprintf(output_file, "Test Type: %s\n", test_type);
    }

    fprintf(output_file, "Total JOIN messages sent: %d\n", num_joins);
    fprintf(output_file, "Total replies received: %d\n", replies_received);
    fprintf(output_file, "Success rate: %.2f%%\n", (double)replies_received / num_joins * 100.0);
    fprintf(output_file, "Total test time: %.2f ms\n", total_test_time);

    if (replies_received > 0)
    {
      uint64_t mean_response_time_ns = total_response_time_ns / replies_received;
      fprintf(output_file, "Mean response time: %lu ns\n", mean_response_time_ns);
      fprintf(output_file, "Min response time: %lu ns\n", min_time_ns);
      fprintf(output_file, "Max response time: %lu ns\n", max_time_ns);
      fprintf(output_file, "Throughput: %.2f msgs/sec\n", replies_received / (total_test_time / 1000.0));
      
      if (baseline_rtt_ns > 0) {
        uint64_t adjusted_mean_ns = mean_response_time_ns > baseline_rtt_ns ? mean_response_time_ns - baseline_rtt_ns : 0;
        uint64_t adjusted_min_ns = min_time_ns > baseline_rtt_ns ? min_time_ns - baseline_rtt_ns : 0;
        uint64_t adjusted_max_ns = max_time_ns > baseline_rtt_ns ? max_time_ns - baseline_rtt_ns : 0;
        fprintf(output_file, "Baseline RTT: %lu ns\n", baseline_rtt_ns);
        fprintf(output_file, "Adjusted mean processing time: %lu ns\n", adjusted_mean_ns);
        fprintf(output_file, "Adjusted min processing time: %lu ns\n", adjusted_min_ns);
        fprintf(output_file, "Adjusted max processing time: %lu ns\n", adjusted_max_ns);
      }
    }

    if (is_suite_test)
    {
      fprintf(output_file, "\n");
    }
    else
    {
      fprintf(output_file, "=================================\n");
    }

    if (should_close_file)
    {
      fclose(output_file);
    }
  }

  printf("\n=== PERFORMANCE TEST RESULTS ===\n");
  printf("Total JOIN messages sent: %d\n", num_joins);
  printf("Total replies received: %d\n", replies_received);
  printf("Success rate: %.2f%%\n", (double)replies_received / num_joins * 100.0);
  printf("Total test time: %.2f ms\n", total_test_time);

  if (replies_received > 0)
  {
    uint64_t mean_response_time_ns = total_response_time_ns / replies_received;
    printf("Mean response time: %lu ns\n", mean_response_time_ns);
    printf("Min response time: %lu ns\n", min_time_ns);
    printf("Max response time: %lu ns\n", max_time_ns);
    printf("Throughput: %.2f msgs/sec\n", replies_received / (total_test_time / 1000.0));
    
    if (baseline_rtt_ns > 0) {
      uint64_t adjusted_mean_ns = mean_response_time_ns > baseline_rtt_ns ? mean_response_time_ns - baseline_rtt_ns : 0;
      uint64_t adjusted_min_ns = min_time_ns > baseline_rtt_ns ? min_time_ns - baseline_rtt_ns : 0;
      uint64_t adjusted_max_ns = max_time_ns > baseline_rtt_ns ? max_time_ns - baseline_rtt_ns : 0;
      printf("Baseline RTT: %lu ns\n", baseline_rtt_ns);
      printf("Adjusted mean processing time: %lu ns\n", adjusted_mean_ns);
      printf("Adjusted min processing time: %lu ns\n", adjusted_min_ns);
      printf("Adjusted max processing time: %lu ns\n", adjusted_max_ns);
    }
  }

  printf("=================================\n");

  free(tests);
  close(sockfd);
  return EXIT_SUCCESS;
}