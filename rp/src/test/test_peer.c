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
#include "include/test_common_peer.h"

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


int run_test(int num_joins, const char *rp_addr, FILE *results_file, const char *test_type, int delay_ms, uint64_t baseline_rtt_ns, int no_file_output);
void* send_thread(void* arg);
void* recv_thread(void* arg);

void print_usage(const char *program_name) {
    print_usage_base(program_name);
}

int main(int argc, char *argv[])
{
    test_config_t config;
    
    // Parse command line arguments
    int parse_result = parse_args_common(argc, argv, &config);
    if (parse_result == 1) {
        print_usage(argv[0]);
        return EXIT_SUCCESS;
    }
    if (parse_result == -1) {
        print_usage(argv[0]);
        return EXIT_FAILURE;
    }
    
    // Setup and validate configuration
    if (setup_config(&config) != 0) {
        print_usage(argv[0]);
        return EXIT_FAILURE;
    }
    
    print_config_common(&config, "");
    
    if (config.num_joins > 0) {
        printf("  Mode: Single test (%d JOIN messages)\n\n", config.num_joins);
        
        FILE *output_file = create_file_common(&config, "");
        
        return run_test(config.num_joins, config.rp_addr, output_file, config.test_type, config.delay_ms, config.baseline_rtt_ns, config.no_file_output);
    } else {
        printf("  Mode: Test suite (10, 100, 1K, 10K, 100K messages)\n\n");
        
        FILE *suite_results_file = create_file_common(&config, "");
        
        if (suite_results_file) {
            fprintf(suite_results_file, "=== PERFORMANCE TEST SUITE RESULTS ===\n");
            time_t now = time(NULL);
            struct tm *tm_now = localtime(&now);
            fprintf(suite_results_file, "Test Date: %04d-%02d-%02d %02d:%02d:%02d\n",
                    tm_now->tm_year + 1900, tm_now->tm_mon + 1, tm_now->tm_mday,
                    tm_now->tm_hour, tm_now->tm_min, tm_now->tm_sec);
            fprintf(suite_results_file, "RP Address: %s\n", config.rp_addr);
            fprintf(suite_results_file, "Test Type: %s\n", config.test_type);
            fprintf(suite_results_file, "Delay between requests: %d ms\n", config.delay_ms);
        }
        
        printf("Test sizes: ");
        for (int i = 0; i < TEST_SUITE_COUNT; i++) {
            printf("%d%s", TEST_SUITE_SIZES[i], (i < TEST_SUITE_COUNT - 1) ? ", " : "\n");
        }
        printf("\n");
        
        if (suite_results_file) {
            fprintf(suite_results_file, "Test Sizes: ");
            for (int i = 0; i < TEST_SUITE_COUNT; i++) {
                fprintf(suite_results_file, "%d%s", TEST_SUITE_SIZES[i], (i < TEST_SUITE_COUNT - 1) ? ", " : "\n");
            }
            fprintf(suite_results_file, "\n");
        }
        
        for (int i = 0; i < TEST_SUITE_COUNT; i++) {
            printf("=== Running test %d/%d: %d JOIN messages ===\n", i + 1, TEST_SUITE_COUNT, TEST_SUITE_SIZES[i]);
            int result = run_test(TEST_SUITE_SIZES[i], config.rp_addr, suite_results_file, config.test_type, config.delay_ms, config.baseline_rtt_ns, config.no_file_output);
            if (result != EXIT_SUCCESS) {
                fprintf(stderr, "Test failed with %d JOIN messages\n", TEST_SUITE_SIZES[i]);
                if (suite_results_file) fclose(suite_results_file);
                return result;
            }
            if (i < TEST_SUITE_COUNT - 1) {
                printf("Waiting 2 seconds before next test...\n\n");
                sleep(INTER_TEST_DELAY);
            }
        }
        
        if (suite_results_file) {
            fprintf(suite_results_file, "=== ALL TESTS COMPLETED SUCCESSFULLY ===\n");
            fclose(suite_results_file);
            printf("Results written to: %s\n", generate_filename_common(&config, ""));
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
      mcds_i *msg = NULL;
      struct timespec recv_time;

      clock_gettime(CLOCK_MONOTONIC, &recv_time);

      if (recv_mcds_message_test(data->sockfd, &msg, &src_addr, src_ip, sizeof(src_ip)) == 0)
      {
        if (msg->state == JOIN_ACK)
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

int run_test(int num_joins, const char *rp_addr, FILE *results_file, const char *test_type, int delay_ms, uint64_t baseline_rtt_ns, int no_file_output)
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

  if (!is_suite_test && !no_file_output)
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
      
      apply_baseline_rtt_file(output_file, baseline_rtt_ns, mean_response_time_ns, min_time_ns, max_time_ns);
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
    
    apply_baseline_rtt_console(baseline_rtt_ns, mean_response_time_ns, min_time_ns, max_time_ns);
  }

  printf("=================================\n");

  free(tests);
  close(sockfd);
  return EXIT_SUCCESS;
}