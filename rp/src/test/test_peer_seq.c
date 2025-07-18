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
#include <float.h>
#include <getopt.h>
#include "../common/util.h"
#include "../common/network.h"
#include "../common/constants.h"
#include "include/mcds_test.h"
#include "include/test_utils.h"
#include "../interface/types.h"

typedef struct
{
  struct timespec send_time;
  int replied;
  uint32_t seq_num;
  uint64_t timestamp;
} join_test_seq_t;

typedef struct
{
  int sockfd;
  struct sockaddr_in6 *dest;
  const char *rp_addr;
  int num_joins;
  join_test_seq_t *tests;
  int *send_complete;
  int delay_ms;
  sequence_stats *stats;
  pthread_mutex_t *stats_mutex;
} send_thread_seq_data_t;

typedef struct
{
  int sockfd;
  int num_joins;
  join_test_seq_t *tests;
  int *replies_received;
  uint64_t *total_response_time_ns;
  uint64_t *min_time_ns;
  uint64_t *max_time_ns;
  int *send_complete;
  sequence_stats *stats;
  pthread_mutex_t *stats_mutex;
} recv_thread_seq_data_t;



int run_test_seq(int num_joins, const char *rp_addr, FILE *results_file, const char *test_type, int delay_ms, uint64_t baseline_rtt_ns);
void *send_thread_seq(void *arg);
void *recv_thread_seq(void *arg);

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
    
    printf("Performance Test Configuration (Sequence Tracking):\n");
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
            mkdir("results", 0755);
            time_t now = time(NULL);
            struct tm *tm_now = localtime(&now);
            char filename[256];
            snprintf(filename, sizeof(filename),
                     "results/performance_test_seq_%04d-%02d-%02d_%02d-%02d-%02d_%d_%s.txt",
                     tm_now->tm_year + 1900, tm_now->tm_mon + 1, tm_now->tm_mday,
                     tm_now->tm_hour, tm_now->tm_min, tm_now->tm_sec, num_joins, test_type);
            
            output_file = fopen(filename, "w");
            if (output_file) {
                printf("Results will be written to: %s\n", filename);
            } else {
                fprintf(stderr, "Warning: Could not create results file: %s\n", filename);
            }
        }
        
        int result = run_test_seq(num_joins, rp_addr, output_file, test_type, delay_ms, baseline_rtt_ns);
        
        if (output_file) {
            fclose(output_file);
        }
        
        return result;
    } else {
        printf("  Mode: Test suite (10, 100, 1K, 10K, 100K messages)\n\n");
        
        FILE *results_file = NULL;
        char filename[256] = "";
        
        if (!no_file_output) {
            mkdir("results", 0755);
            time_t now = time(NULL);
            struct tm *tm_now = localtime(&now);
            snprintf(filename, sizeof(filename),
                     "results/performance_test_seq_%04d-%02d-%02d_%02d-%02d-%02d_%s.txt",
                     tm_now->tm_year + 1900, tm_now->tm_mon + 1, tm_now->tm_mday,
                     tm_now->tm_hour, tm_now->tm_min, tm_now->tm_sec, test_type);
            
            results_file = fopen(filename, "w");
            if (!results_file) {
                fprintf(stderr, "Error: Could not create results file: %s\n", filename);
                return EXIT_FAILURE;
            }
            
            printf("Results will be written to: %s\n", filename);
            
            fprintf(results_file, "=== PERFORMANCE TEST SUITE RESULTS (SEQUENCE TRACKING) ===\n");
            fprintf(results_file, "Test Date: %04d-%02d-%02d %02d:%02d:%02d\n",
                    tm_now->tm_year + 1900, tm_now->tm_mon + 1, tm_now->tm_mday,
                    tm_now->tm_hour, tm_now->tm_min, tm_now->tm_sec);
            fprintf(results_file, "RP Address: %s\n", rp_addr);
            fprintf(results_file, "Test Type: %s\n", test_type);
            fprintf(results_file, "Delay between requests: %d ms\n", delay_ms);
        }
        
        int test_counts[] = {10, 100, 1000, 10000, 100000};
        int num_tests = sizeof(test_counts) / sizeof(test_counts[0]);
        
        if (results_file) {
            fprintf(results_file, "Test Sizes: ");
            for (int i = 0; i < num_tests; i++) {
                fprintf(results_file, "%d%s", test_counts[i], (i < num_tests - 1) ? ", " : "\n");
            }
            fprintf(results_file, "\n");
        }
        
        for (int i = 0; i < num_tests; i++) {
            printf("=== Running test %d/%d: %d JOIN messages ===\n", i + 1, num_tests, test_counts[i]);
            int result = run_test_seq(test_counts[i], rp_addr, results_file, test_type, delay_ms, baseline_rtt_ns);
            if (result != EXIT_SUCCESS) {
                fprintf(stderr, "Test failed with %d JOIN messages\n", test_counts[i]);
                if (results_file) fclose(results_file);
                return result;
            }
            if (i < num_tests - 1) {
                printf("Waiting 2 seconds before next test...\n\n");
                sleep(2);
            }
        }
        
        if (results_file) {
            fprintf(results_file, "=== ALL TESTS COMPLETED SUCCESSFULLY ===\n");
            fclose(results_file);
            printf("Test results saved to %s\n", filename);
        }
        
        printf("=== All tests completed successfully ===\n");
        return EXIT_SUCCESS;
    }
}

int run_test_seq(int num_joins, const char *rp_addr, FILE *results_file, const char *test_type, int delay_ms, uint64_t baseline_rtt_ns)
{
  struct sockaddr_in6 dest_addr;
  int sockfd;

  // Create socket
  sockfd = socket(AF_INET6, SOCK_RAW, IP_PORT);
  if (sockfd < 0)
  {
    perror("Socket creation failed");
    return EXIT_FAILURE;
  }

  // Setup destination address
  memset(&dest_addr, 0, sizeof(dest_addr));
  dest_addr.sin6_family = AF_INET6;
  if (inet_pton(AF_INET6, rp_addr, &dest_addr.sin6_addr) <= 0)
  {
    perror("Invalid RP address");
    close(sockfd);
    return EXIT_FAILURE;
  }

  // Allocate test data
  join_test_seq_t *tests = calloc(num_joins, sizeof(join_test_seq_t));
  if (!tests)
  {
    perror("Memory allocation failed");
    close(sockfd);
    return EXIT_FAILURE;
  }

  // Initialize sequence tracking
  sequence_stats stats;
  init_sequence_stats(&stats);

  // Thread synchronization
  pthread_mutex_t stats_mutex = PTHREAD_MUTEX_INITIALIZER;
  int send_complete = 0;
  int replies_received = 0;
  uint64_t total_response_time_ns = 0;
  uint64_t min_time_ns = UINT64_MAX;
  uint64_t max_time_ns = 0;

  // Setup thread data
  send_thread_seq_data_t send_data = {
      .sockfd = sockfd,
      .dest = &dest_addr,
      .rp_addr = rp_addr,
      .num_joins = num_joins,
      .tests = tests,
      .send_complete = &send_complete,
      .delay_ms = delay_ms,
      .stats = &stats,
      .stats_mutex = &stats_mutex};

  recv_thread_seq_data_t recv_data = {
      .sockfd = sockfd,
      .num_joins = num_joins,
      .tests = tests,
      .replies_received = &replies_received,
      .total_response_time_ns = &total_response_time_ns,
      .min_time_ns = &min_time_ns,
      .max_time_ns = &max_time_ns,
      .send_complete = &send_complete,
      .stats = &stats,
      .stats_mutex = &stats_mutex};

  pthread_t send_tid, recv_tid;
  pthread_create(&send_tid, NULL, send_thread_seq, &send_data);
  pthread_create(&recv_tid, NULL, recv_thread_seq, &recv_data);

  pthread_join(send_tid, NULL);
  pthread_join(recv_tid, NULL);

  printf("\n=== Test Results (%s) ===\n", test_type);
  printf("Joins sent: %d\n", num_joins);
  printf("Replies received: %d\n", replies_received);
  printf("Success rate: %.2f%%\n", (double)replies_received / num_joins * 100.0);

  if (replies_received > 0)
  {
    uint64_t avg_response_time_ns = total_response_time_ns / replies_received;
    printf("Average response time: %lu ns\n", avg_response_time_ns);
    printf("Min response time: %lu ns\n", min_time_ns);
    printf("Max response time: %lu ns\n", max_time_ns);
    
    if (baseline_rtt_ns > 0) {
      uint64_t adjusted_avg_ns = avg_response_time_ns > baseline_rtt_ns ? avg_response_time_ns - baseline_rtt_ns : 0;
      uint64_t adjusted_min_ns = min_time_ns > baseline_rtt_ns ? min_time_ns - baseline_rtt_ns : 0;
      uint64_t adjusted_max_ns = max_time_ns > baseline_rtt_ns ? max_time_ns - baseline_rtt_ns : 0;
      printf("Baseline RTT: %lu ns\n", baseline_rtt_ns);
      printf("Adjusted average processing time: %lu ns\n", adjusted_avg_ns);
      printf("Adjusted min processing time: %lu ns\n", adjusted_min_ns);
      printf("Adjusted max processing time: %lu ns\n", adjusted_max_ns);
    }
  }

  if (results_file)
  {
    fprintf(results_file, "--- Test with %d JOIN messages ---\n", num_joins);
    fprintf(results_file, "Total JOIN messages sent: %d\n", num_joins);
    fprintf(results_file, "Total replies received: %d\n", replies_received);
    fprintf(results_file, "Success rate: %.2f%%\n", (double)replies_received / num_joins * 100.0);
    fprintf(results_file, "Delay between requests: %d ms\n", delay_ms);
    
    if (replies_received > 0)
    {
      uint64_t avg_response_time_ns = total_response_time_ns / replies_received;
      fprintf(results_file, "Mean response time: %lu ns\n", avg_response_time_ns);
      fprintf(results_file, "Min response time: %lu ns\n", min_time_ns == UINT64_MAX ? 0 : min_time_ns);
      fprintf(results_file, "Max response time: %lu ns\n", max_time_ns);
      
      if (baseline_rtt_ns > 0) {
        uint64_t adjusted_avg_ns = avg_response_time_ns > baseline_rtt_ns ? avg_response_time_ns - baseline_rtt_ns : 0;
        uint64_t adjusted_min_ns = min_time_ns > baseline_rtt_ns ? min_time_ns - baseline_rtt_ns : 0;
        uint64_t adjusted_max_ns = max_time_ns > baseline_rtt_ns ? max_time_ns - baseline_rtt_ns : 0;
        fprintf(results_file, "Baseline RTT: %lu ns\n", baseline_rtt_ns);
        fprintf(results_file, "Adjusted mean processing time: %lu ns\n", adjusted_avg_ns);
        fprintf(results_file, "Adjusted min processing time: %lu ns\n", adjusted_min_ns);
        fprintf(results_file, "Adjusted max processing time: %lu ns\n", adjusted_max_ns);
      }
    }
    
    
    fprintf(results_file, "\n");
  }

  free(tests);
  close(sockfd);
  pthread_mutex_destroy(&stats_mutex);

  return EXIT_SUCCESS;
}

void *send_thread_seq(void *arg)
{
  send_thread_seq_data_t *data = (send_thread_seq_data_t *)arg;

  for (int i = 0; i < data->num_joins; i++)
  {
    struct timespec send_time;
    clock_gettime(CLOCK_MONOTONIC, &send_time);

    data->tests[i].seq_num = i + 1;
    data->tests[i].timestamp = timespec_to_ns(&send_time);
    data->tests[i].send_time = send_time;
    data->tests[i].replied = 0;

    // Send sequenced packet
    if (send_mcds_test_packet(data->sockfd, data->dest, JOIN,
                              data->tests[i].seq_num, data->tests[i].timestamp) < 0)
    {
      perror("Send failed");
      continue;
    }


    if (data->delay_ms > 0)
    {
      usleep(data->delay_ms * 1000);
    }
  }

  *data->send_complete = 1;
  return NULL;
}

void *recv_thread_seq(void *arg)
{
  recv_thread_seq_data_t *data = (recv_thread_seq_data_t *)arg;
  struct sockaddr_in6 src_addr;
  mcds_test packet;

  fd_set read_fds;
  struct timeval timeout;

  while (!*data->send_complete || *data->replies_received < data->num_joins)
  {
    FD_ZERO(&read_fds);
    FD_SET(data->sockfd, &read_fds);

    timeout.tv_sec = 1;
    timeout.tv_usec = 0;

    int activity = select(data->sockfd + 1, &read_fds, NULL, NULL, &timeout);

    if (activity < 0)
    {
      perror("Select failed");
      break;
    }

    if (activity == 0)
    {
      // Timeout - continue if send is not complete
      if (*data->send_complete)
        break;
      continue;
    }

    if (FD_ISSET(data->sockfd, &read_fds))
    {
      if (recv_mcds_test_packet(data->sockfd, &src_addr, &packet) < 0)
      {
        perror("Receive failed");
        continue;
      }

      if (packet.state == JOIN_ACK && packet.sequence > 0 && packet.sequence <= (uint32_t)data->num_joins)
      {
        int index = packet.sequence - 1;

        if (!data->tests[index].replied)
        {
          struct timespec recv_time;
          clock_gettime(CLOCK_MONOTONIC, &recv_time);

          uint64_t response_time_ns = timespec_diff_ns(&data->tests[index].send_time, &recv_time);

          data->tests[index].replied = 1;
          (*data->replies_received)++;
          *data->total_response_time_ns += response_time_ns;

          if (response_time_ns < *data->min_time_ns)
            *data->min_time_ns = response_time_ns;
          if (response_time_ns > *data->max_time_ns)
            *data->max_time_ns = response_time_ns;

        }
      }
    }
  }

  return NULL;
}