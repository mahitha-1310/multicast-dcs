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
#include "../common/util.h"
#include "../common/network.h"
#include "../common/constants.h"
#include "../interface/mcds.h"
#include "../interface/types.h"

typedef struct
{
  struct timespec send_time;
  int replied;
} join_test_t;

double timespec_diff_ms(struct timespec *start, struct timespec *end)
{
  double diff_sec = end->tv_sec - start->tv_sec;
  double diff_nsec = end->tv_nsec - start->tv_nsec;
  return (diff_sec * 1000.0) + (diff_nsec / 1000000.0);
}

int run_test(int num_joins, const char *rp_addr, FILE *results_file, const char *test_type);

int main(int argc, char *argv[])
{
  if (argc < 2)
  {
    fprintf(stderr, "Usage: %s <config_file> [num_joins] [test_type]\n", argv[0]);
    fprintf(stderr, "test_type: XDP, TC, or US (default: US)\n");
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
  
  if (argc >= 3)
  {
    // Check if argv[2] is a test type (XDP, TC, US) or a number
    if (strcmp(argv[2], "XDP") == 0 || strcmp(argv[2], "TC") == 0 || strcmp(argv[2], "US") == 0)
    {
      // argv[2] is a test type, run full test suite
      test_type = argv[2];
      // Fall through to test suite execution
    }
    else
    {
      // argv[2] is a number, check for optional test type in argv[3]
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
      
      return run_test(num_joins, rp_addr, NULL, test_type);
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

  if (mkdir("results", 0755) != 0 && errno != EEXIST)
  {
    fprintf(stderr, "Warning: Could not create results directory\n");
  }

  time_t now = time(NULL);
  struct tm *tm_now = localtime(&now);
  char filename[256];
  snprintf(filename, sizeof(filename),
           "results/performance_test_%04d-%02d-%02d_%02d-%02d-%02d_%s.txt",
           tm_now->tm_year + 1900, tm_now->tm_mon + 1, tm_now->tm_mday,
           tm_now->tm_hour, tm_now->tm_min, tm_now->tm_sec, test_type);

  FILE *suite_results_file = fopen(filename, "w");
  if (!suite_results_file)
  {
    fprintf(stderr, "Error: Could not create results file: %s\n", filename);
    return EXIT_FAILURE;
  }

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

  for (int i = 0; i < num_tests; i++)
  {
    printf("=== Running test %d/%d: %d JOIN messages ===\n", i + 1, num_tests, test_sizes[i]);
    int result = run_test(test_sizes[i], rp_addr, suite_results_file, test_type);
    if (result != EXIT_SUCCESS)
    {
      fprintf(stderr, "Test failed with %d JOIN messages\n", test_sizes[i]);
      fclose(suite_results_file);
      return result;
    }
    if (i < num_tests - 1)
    {
      printf("Waiting 2 seconds before next test...\n\n");
      sleep(2);
    }
  }

  fprintf(suite_results_file, "=== ALL TESTS COMPLETED SUCCESSFULLY ===\n");
  fclose(suite_results_file);
  printf("=== All tests completed successfully ===\n");
  printf("Results written to: %s\n", filename);
  return EXIT_SUCCESS;
}

int run_test(int num_joins, const char *rp_addr, FILE *results_file, const char *test_type)
{
  int sockfd;
  int is_suite_test = (results_file != NULL);

  printf("Performance Test Configuration:\n");
  printf("  RP_ADDRESS: %s\n", rp_addr);
  printf("  Number of JOINs: %d\n", num_joins);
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

  printf("Starting performance test...\n");
  struct timespec test_start, test_end;
  clock_gettime(CLOCK_MONOTONIC, &test_start);

  for (int i = 0; i < num_joins; i++)
  {
    clock_gettime(CLOCK_MONOTONIC, &tests[i].send_time);

    if (send_mcds_message_test(sockfd, &dest, JOIN, rp_addr) < 0)
    {
      printf("Failed to send JOIN message %d\n", i + 1);
      continue;
    }

    // Realistic delay between each message to avoid overwhelming the receiver
    usleep(1000); // 1ms delay per message
  }

  printf("Sent %d JOIN messages, waiting for replies...\n", num_joins);

  // Wait for replies with timeout
  int replies_received = 0;
  double total_response_time = 0.0;
  double min_time = 999999.0;
  double max_time = 0.0;

  struct timespec timeout_start;
  clock_gettime(CLOCK_MONOTONIC, &timeout_start);

  while (replies_received < num_joins)
  {
    fd_set readfds;
    FD_ZERO(&readfds);
    FD_SET(sockfd, &readfds);

    struct timeval tv = {.tv_sec = 0, .tv_usec = 10000}; // 10ms timeout

    int ret = select(sockfd + 1, &readfds, NULL, NULL, &tv);
    if (ret < 0)
    {
      perror("select");
      break;
    }

    if (ret == 0)
    {
      // Check overall timeout (5 seconds)
      struct timespec now;
      clock_gettime(CLOCK_MONOTONIC, &now);
      if (timespec_diff_ms(&timeout_start, &now) > 5000.0)
      {
        printf("Timeout waiting for replies after 5 seconds\n");
        break;
      }
      continue;
    }

    if (FD_ISSET(sockfd, &readfds))
    {
      struct sockaddr_in6 src_addr = {};
      char src_ip[INET6_ADDRSTRLEN];
      mcds_i msg;
      struct timespec recv_time;

      clock_gettime(CLOCK_MONOTONIC, &recv_time);

      if (recv_mcds_message_test(sockfd, &msg, &src_addr, src_ip, sizeof(src_ip)) == 0)
      {
        if (msg.state == JOIN_ACK && replies_received < num_joins)
        {
          double response_time = timespec_diff_ms(&tests[replies_received].send_time, &recv_time);
          tests[replies_received].replied = 1;

          total_response_time += response_time;
          if (response_time < min_time)
            min_time = response_time;
          if (response_time > max_time)
            max_time = response_time;

          replies_received++;

          if (replies_received % 1000 == 0 || replies_received == num_joins)
          {
            printf("Received %d/%d replies\n", replies_received, num_joins);
          }
        }
      }
    }
  }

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