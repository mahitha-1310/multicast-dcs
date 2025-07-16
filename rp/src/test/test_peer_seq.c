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
  double *total_response_time;
  double *min_time;
  double *max_time;
  int *send_complete;
  sequence_stats *stats;
  pthread_mutex_t *stats_mutex;
} recv_thread_seq_data_t;

double timespec_diff_ms(struct timespec *start, struct timespec *end)
{
  double diff_sec = end->tv_sec - start->tv_sec;
  double diff_nsec = end->tv_nsec - start->tv_nsec;
  return (diff_sec * 1000.0) + (diff_nsec / 1000000.0);
}

uint64_t timespec_to_ns(struct timespec *ts)
{
  return (uint64_t)ts->tv_sec * 1000000000ULL + (uint64_t)ts->tv_nsec;
}

int run_test_seq(int num_joins, const char *rp_addr, FILE *results_file, const char *test_type, int delay_ms);
void *send_thread_seq(void *arg);
void *recv_thread_seq(void *arg);

int main(int argc, char *argv[])
{
  if (argc < 2)
  {
    fprintf(stderr, "Usage: %s <config_file> [num_joins] [test_type] [delay_ms]\n", argv[0]);
    fprintf(stderr, "test_type: XDP, TC, or US (default: US)\n");
    fprintf(stderr, "delay_ms: delay in milliseconds between requests (default: 0)\n");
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
  int delay_ms = 0;

  if (argc >= 3)
  {
    if (strcmp(argv[2], "XDP") == 0 || strcmp(argv[2], "TC") == 0 || strcmp(argv[2], "US") == 0)
    {
      test_type = argv[2];
      // Run predefined test suite
      printf("Running sequence-tracked test suite for %s\n", test_type);

      mkdir("results", 0755);

      time_t now = time(NULL);
      struct tm *tm_now = localtime(&now);
      char filename[256];
      snprintf(filename, sizeof(filename),
               "results/performance_test_seq_%04d-%02d-%02d_%02d-%02d-%02d_%s.txt",
               tm_now->tm_year + 1900, tm_now->tm_mon + 1, tm_now->tm_mday,
               tm_now->tm_hour, tm_now->tm_min, tm_now->tm_sec, test_type);

      FILE *results_file = fopen(filename, "w");
      if (!results_file)
      {
        fprintf(stderr, "Error: Could not create results file: %s\n", filename);
        return EXIT_FAILURE;
      }
      
      fprintf(results_file, "=== PERFORMANCE TEST SUITE RESULTS (SEQUENCE TRACKING) ===\n");
      fprintf(results_file, "Test Date: %04d-%02d-%02d %02d:%02d:%02d\n",
              tm_now->tm_year + 1900, tm_now->tm_mon + 1, tm_now->tm_mday,
              tm_now->tm_hour, tm_now->tm_min, tm_now->tm_sec);
      fprintf(results_file, "RP Address: %s\n", rp_addr);
      fprintf(results_file, "Test Type: %s\n", test_type);
      // Test different scenarios
      int test_counts[] = {10, 100, 1000, 10000, 100000};
      int num_tests = sizeof(test_counts) / sizeof(test_counts[0]);
      
      fprintf(results_file, "Test Sizes: ");
      for (int i = 0; i < num_tests; i++)
      {
        fprintf(results_file, "%d%s", test_counts[i], (i < num_tests - 1) ? ", " : "\n");
      }
      fprintf(results_file, "\n");

      printf("Results will be written to: %s\n", filename);

      for (int i = 0; i < num_tests; i++)
      {
        printf("=== Running test %d/%d: %d JOIN messages ===\n", i + 1, num_tests, test_counts[i]);
        run_test_seq(test_counts[i], rp_addr, results_file, test_type, delay_ms);
        if (i < num_tests - 1)
        {
          printf("Waiting 2 seconds before next test...\n\n");
          sleep(2);
        }
      }

      fprintf(results_file, "=== ALL TESTS COMPLETED SUCCESSFULLY ===\n");
      fclose(results_file);
      printf("Test results saved to %s\n", filename);
      return EXIT_SUCCESS;
    }
    else
    {
      // argv[2] is a number, single test run
      int num_joins = atoi(argv[2]);
      if (num_joins <= 0 || num_joins > 1000000)
      {
        fprintf(stderr, "Invalid number of joins: %d\n", num_joins);
        return EXIT_FAILURE;
      }

      if (argc >= 4)
      {
        test_type = argv[3];
        if (strcmp(test_type, "XDP") != 0 && strcmp(test_type, "TC") != 0 && strcmp(test_type, "US") != 0)
        {
          fprintf(stderr, "Invalid test type: %s. Use XDP, TC, or US\n", test_type);
          return EXIT_FAILURE;
        }
      }

      if (argc >= 5)
      {
        delay_ms = atoi(argv[4]);
        if (delay_ms < 0)
        {
          fprintf(stderr, "Invalid delay: %d ms\n", delay_ms);
          return EXIT_FAILURE;
        }
      }

      printf("Running single test: %d joins, type: %s, delay: %d ms\n", num_joins, test_type, delay_ms);

      // Create results directory and timestamped file for single test
      mkdir("results", 0755);
      time_t now = time(NULL);
      struct tm *tm_now = localtime(&now);
      char filename[256];
      snprintf(filename, sizeof(filename),
               "results/performance_test_seq_%04d-%02d-%02d_%02d-%02d-%02d_%d_%s.txt",
               tm_now->tm_year + 1900, tm_now->tm_mon + 1, tm_now->tm_mday,
               tm_now->tm_hour, tm_now->tm_min, tm_now->tm_sec, num_joins, test_type);

      FILE *output_file = fopen(filename, "w");
      if (output_file)
      {
        printf("Results will be written to: %s\n", filename);
      }

      run_test_seq(num_joins, rp_addr, output_file, test_type, delay_ms);

      if (output_file)
      {
        fclose(output_file);
        printf("Results saved to %s\n", filename);
      }

      return EXIT_SUCCESS;
    }
  }

  // Default: run test suite with US
  printf("Running default sequence-tracked test suite for US\n");

  // Create results directory if it doesn't exist
  mkdir("results", 0755);

  // Create timestamped filename matching test_peer.c pattern
  time_t now = time(NULL);
  struct tm *tm_now = localtime(&now);
  char filename[256];
  snprintf(filename, sizeof(filename),
           "results/performance_test_seq_%04d-%02d-%02d_%02d-%02d-%02d_%s.txt",
           tm_now->tm_year + 1900, tm_now->tm_mon + 1, tm_now->tm_mday,
           tm_now->tm_hour, tm_now->tm_min, tm_now->tm_sec, test_type);

  FILE *results_file = fopen(filename, "w");
  if (!results_file)
  {
    fprintf(stderr, "Error: Could not create results file: %s\n", filename);
    return EXIT_FAILURE;
  }

  printf("Results will be written to: %s\n", filename);

  int test_counts[] = {10, 100, 1000, 10000, 100000};
  int num_tests = sizeof(test_counts) / sizeof(test_counts[0]);

  for (int i = 0; i < num_tests; i++)
  {
    printf("=== Running test %d/%d: %d JOIN messages ===\n", i + 1, num_tests, test_counts[i]);
    run_test_seq(test_counts[i], rp_addr, results_file, test_type, delay_ms);
    if (i < num_tests - 1)
    {
      printf("Waiting 2 seconds before next test...\n\n");
      sleep(2);
    }
  }

  fprintf(results_file, "=== ALL TESTS COMPLETED SUCCESSFULLY ===\n");
  fclose(results_file);
  printf("Test results saved to %s\n", filename);
  return EXIT_SUCCESS;
}

int run_test_seq(int num_joins, const char *rp_addr, FILE *results_file, const char *test_type, int delay_ms)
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
  double total_response_time = 0.0;
  double min_time = DBL_MAX;
  double max_time = 0.0;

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
      .total_response_time = &total_response_time,
      .min_time = &min_time,
      .max_time = &max_time,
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
    printf("Average response time: %.2f ms\n", total_response_time / replies_received);
    printf("Min response time: %.2f ms\n", min_time);
    printf("Max response time: %.2f ms\n", max_time);
  }

  print_sequence_stats(&stats);

  if (results_file)
  {
    fprintf(results_file, "--- Test with %d JOIN messages ---\n", num_joins);
    fprintf(results_file, "Total JOIN messages sent: %d\n", num_joins);
    fprintf(results_file, "Total replies received: %d\n", replies_received);
    fprintf(results_file, "Success rate: %.2f%%\n", (double)replies_received / num_joins * 100.0);
    
    if (replies_received > 0)
    {
      fprintf(results_file, "Mean response time: %.3f ms\n", total_response_time / replies_received);
      fprintf(results_file, "Min response time: %.3f ms\n", min_time == DBL_MAX ? 0.0 : min_time);
      fprintf(results_file, "Max response time: %.3f ms\n", max_time);
    }
    
    // Add sequence statistics to file
    fprintf(results_file, "Sequence Statistics:\n");
    fprintf(results_file, "  Total sent: %lu\n", stats.total_sent);
    fprintf(results_file, "  Total received: %lu\n", stats.total_received);
    fprintf(results_file, "  Loss rate: %.2f%%\n", 
           stats.total_sent > 0 ? 
           ((double)(stats.total_sent - stats.total_received) / stats.total_sent) * 100.0 : 0.0);
    
    if (stats.total_received > 0)
    {
      fprintf(results_file, "  Average RTT: %.2f μs\n", 
             (double)stats.total_rtt_ns / stats.total_received / 1000.0);
      fprintf(results_file, "  Min RTT: %.2f μs\n", (double)stats.min_rtt_ns / 1000.0);
      fprintf(results_file, "  Max RTT: %.2f μs\n", (double)stats.max_rtt_ns / 1000.0);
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

    pthread_mutex_lock(data->stats_mutex);
    update_sequence_stats(data->stats, data->tests[i].seq_num, 0, 0);
    pthread_mutex_unlock(data->stats_mutex);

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

          double response_time = timespec_diff_ms(&data->tests[index].send_time, &recv_time);
          uint64_t rtt_ns = timespec_to_ns(&recv_time) - data->tests[index].timestamp;

          data->tests[index].replied = 1;
          (*data->replies_received)++;
          *data->total_response_time += response_time;

          if (response_time < *data->min_time)
            *data->min_time = response_time;
          if (response_time > *data->max_time)
            *data->max_time = response_time;

          pthread_mutex_lock(data->stats_mutex);
          update_sequence_stats(data->stats, packet.sequence, packet.sequence, rtt_ns);
          pthread_mutex_unlock(data->stats_mutex);
        }
      }
    }
  }

  return NULL;
}