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
#include "../common/util.h"
#include "../common/network.h"
#include "../common/constants.h"
#include "../interface/mcds.h"
#include "../interface/types.h"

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
  double *total_response_time;
  double *min_time;
  double *max_time;
  int *send_complete;
  pthread_mutex_t *stats_mutex;
} recv_thread_data_t;

double timespec_diff_ms(struct timespec *start, struct timespec *end)
{
  double diff_sec = end->tv_sec - start->tv_sec;
  double diff_nsec = end->tv_nsec - start->tv_nsec;
  return (diff_sec * 1000.0) + (diff_nsec / 1000000.0);
}

int run_test(int num_joins, const char *rp_addr, FILE *results_file, const char *test_type, int delay_ms);
void* send_thread(void* arg);
void* recv_thread(void* arg);

int main(int argc, char *argv[])
{
  if (argc < 2)
  {
    fprintf(stderr, "Usage: %s <config_file> [num_joins] [test_type] [delay_ms] [--no-file]\n", argv[0]);
    fprintf(stderr, "test_type: XDP, TC, or US (default: US)\n");
    fprintf(stderr, "delay_ms: delay in milliseconds between requests (default: 0)\n");
    fprintf(stderr, "--no-file: disable file output (for isolated testing)\n");
    return EXIT_FAILURE;
  }

  const char *config_file = argv[1];

  const char *rp_addr = get_value_from_config(config_file, "RP_ADDRESS");
  if (!rp_addr)
  {
    fprintf(stderr, "Failed to parse RP_ADDRESS from config\n");
    return EXIT_FAILURE;
  }

  const char *test_type = "US";
  int delay_ms = 0; // Default: no delay between requests
  int no_file_output = 0; // Default: enable file output
  
  if (argc >= 3)
  {
    // Check if argv[2] is a test type (XDP, TC, US) or a number
    if (strcmp(argv[2], "XDP") == 0 || strcmp(argv[2], "TC") == 0 || strcmp(argv[2], "US") == 0)
    {
      // argv[2] is a test type, run full test suite
      test_type = argv[2];
      
      // Check for --no-file flag in test suite mode
      for (int i = 3; i < argc; i++)
      {
        if (strcmp(argv[i], "--no-file") == 0)
        {
          no_file_output = 1;
          break;
        }
      }
      // Fall through to test suite execution
    }
    else
    {
      // argv[2] is a number, check for optional test type in argv[3] and delay in argv[4]
      int num_joins = atoi(argv[2]);
      if (num_joins <= 0 || num_joins > 1000000)
      {
        fprintf(stderr, "Error: num_joins must be between 1 and 1000000\n");
        return EXIT_FAILURE;
      }
      
      if (argc >= 4)
      {
        test_type = argv[3];
        if (strcmp(test_type, "XDP") != 0 && strcmp(test_type, "TC") != 0 && strcmp(test_type, "US") != 0)
        {
          fprintf(stderr, "Error: test_type must be XDP, TC, or US\n");
          return EXIT_FAILURE;
        }
      }
      
      if (argc >= 5)
      {
        delay_ms = atoi(argv[4]);
        if (delay_ms < 0)
        {
          fprintf(stderr, "Error: delay_ms must be non-negative\n");
          return EXIT_FAILURE;
        }
      }
      
      // Check for --no-file flag
      for (int i = 5; i < argc; i++)
      {
        if (strcmp(argv[i], "--no-file") == 0)
        {
          no_file_output = 1;
          break;
        }
      }
      
      // For single test, create file only if --no-file is not specified
      FILE *single_results_file = NULL;
      if (!no_file_output)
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
        
        single_results_file = fopen(filename, "w");
        if (!single_results_file)
        {
          fprintf(stderr, "Warning: Could not create results file: %s\n", filename);
        }
        else
        {
          printf("Results written to: %s\n", filename);
        }
      }
      
      return run_test(num_joins, rp_addr, single_results_file, test_type, delay_ms);
    }
  }
  
  // Run standard test suite - write all results to one file
  // int test_sizes[] = {10, 100, 1000, 10000, 100000, 1000000};
  int test_sizes[] = {10, 100, 1000, 10000, 100000};
  int num_tests = sizeof(test_sizes) / sizeof(test_sizes[0]);

  printf("Running performance test suite with RP_ADDRESS: %s\n", rp_addr);
  printf("Test sizes: ");
  for (int i = 0; i < num_tests; i++)
  {
    printf("%d%s", test_sizes[i], (i < num_tests - 1) ? ", " : "\n");
  }
  printf("\n");

  FILE *suite_results_file = NULL;
  char filename[256] = "";
  
  time_t now = time(NULL);
  struct tm *tm_now = localtime(&now);
  
  if (!no_file_output)
  {
    if (mkdir("results", 0755) != 0 && errno != EEXIST)
    {
      fprintf(stderr, "Warning: Could not create results directory\n");
    }
    snprintf(filename, sizeof(filename),
             "results/performance_test_%04d-%02d-%02d_%02d-%02d-%02d_%s.txt",
             tm_now->tm_year + 1900, tm_now->tm_mon + 1, tm_now->tm_mday,
             tm_now->tm_hour, tm_now->tm_min, tm_now->tm_sec, test_type);

    suite_results_file = fopen(filename, "w");
    if (!suite_results_file)
    {
      fprintf(stderr, "Error: Could not create results file: %s\n", filename);
      return EXIT_FAILURE;
    }
    printf("Results will be written to: %s\n", filename);
  }
  else
  {
    printf("File output disabled (--no-file specified)\n");
  }

  if (suite_results_file)
  {
    fprintf(suite_results_file, "=== PERFORMANCE TEST SUITE RESULTS ===\n");
    fprintf(suite_results_file, "Test Date: %04d-%02d-%02d %02d:%02d:%02d\n",
            tm_now->tm_year + 1900, tm_now->tm_mon + 1, tm_now->tm_mday,
            tm_now->tm_hour, tm_now->tm_min, tm_now->tm_sec);
    fprintf(suite_results_file, "RP Address: %s\n", rp_addr);
    fprintf(suite_results_file, "Test Type: %s\n", test_type);
    fprintf(suite_results_file, "Test Sizes: ");
    for (int i = 0; i < num_tests; i++)
    {
      fprintf(suite_results_file, "%d%s", test_sizes[i], (i < num_tests - 1) ? ", " : "\n");
    }
    fprintf(suite_results_file, "\n");
  }

  for (int i = 0; i < num_tests; i++)
  {
    printf("=== Running test %d/%d: %d JOIN messages ===\n", i + 1, num_tests, test_sizes[i]);
    int result = run_test(test_sizes[i], rp_addr, suite_results_file, test_type, delay_ms);
    if (result != EXIT_SUCCESS)
    {
      fprintf(stderr, "Test failed with %d JOIN messages\n", test_sizes[i]);
      if (suite_results_file)
        fclose(suite_results_file);
      return result;
    }
    if (i < num_tests - 1)
    {
      printf("Waiting 2 seconds before next test...\n\n");
      sleep(2);
    }
  }

  if (suite_results_file)
  {
    fprintf(suite_results_file, "=== ALL TESTS COMPLETED SUCCESSFULLY ===\n");
    fclose(suite_results_file);
    printf("Results written to: %s\n", filename);
  }
  printf("=== All tests completed successfully ===\n");
  return EXIT_SUCCESS;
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
            double response_time = timespec_diff_ms(&data->tests[matched_idx].send_time, &recv_time);
            data->tests[matched_idx].replied = 1;

            *data->total_response_time += response_time;
            if (response_time < *data->min_time)
              *data->min_time = response_time;
            if (response_time > *data->max_time)
              *data->max_time = response_time;

            (*data->replies_received)++;

            if (*data->replies_received % 1000 == 0 || *data->replies_received == data->num_joins)
            {
              printf("Received %d/%d replies (last RTT: %.3f ms)\n", *data->replies_received, data->num_joins, response_time);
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

int run_test(int num_joins, const char *rp_addr, FILE *results_file, const char *test_type, int delay_ms)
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
  double total_response_time = 0.0;
  double min_time = 999999.0;
  double max_time = 0.0;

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
    .total_response_time = &total_response_time,
    .min_time = &min_time,
    .max_time = &max_time,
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
      double mean_response_time = total_response_time / replies_received;
      fprintf(output_file, "Mean response time: %.3f ms\n", mean_response_time);
      fprintf(output_file, "Min response time: %.3f ms\n", min_time);
      fprintf(output_file, "Max response time: %.3f ms\n", max_time);
      fprintf(output_file, "Throughput: %.2f msgs/sec\n", replies_received / (total_test_time / 1000.0));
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
    double mean_response_time = total_response_time / replies_received;
    printf("Mean response time: %.3f ms\n", mean_response_time);
    printf("Min response time: %.3f ms\n", min_time);
    printf("Max response time: %.3f ms\n", max_time);
    printf("Throughput: %.2f msgs/sec\n", replies_received / (total_test_time / 1000.0));
  }

  printf("=================================\n");

  free(tests);
  close(sockfd);
  return EXIT_SUCCESS;
}