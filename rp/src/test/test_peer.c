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

int main(int argc, char *argv[])
{
  int sockfd;
  int num_joins;

  if (argc < 3)
  {
    fprintf(stderr, "Usage: %s <config_file> <num_joins>\n", argv[0]);
    return EXIT_FAILURE;
  }

  const char *config_file = argv[1];
  num_joins = atoi(argv[2]);

  if (num_joins <= 0 || num_joins > 1000000)
  {
    fprintf(stderr, "Error: num_joins must be between 1 and 1000000\n");
    return EXIT_FAILURE;
  }

  const char *rp_addr = get_value_from_config(config_file, "RP_ADDRESS");
  if (!rp_addr)
  {
    fprintf(stderr, "Failed to parse RP_ADDRESS from config\n");
    return EXIT_FAILURE;
  }

  printf("Performance Test Configuration:\n");
  printf("  RP_ADDRESS: %s\n", rp_addr);
  printf("  Number of JOINs: %d\n", num_joins);
  printf("  IP_PORT: %d\n\n", IP_PORT);

  sockfd = create_ipv6_raw_socket(IP_PORT);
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

  // Allocate test tracking array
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

  // Send all JOIN messages
  for (int i = 0; i < num_joins; i++)
  {
    clock_gettime(CLOCK_MONOTONIC, &tests[i].send_time);

    if (send_mcds_message(sockfd, &dest, JOIN, rp_addr) < 0)
    {
      printf("Failed to send JOIN message %d\n", i + 1);
      continue;
    }

    // Small delay to avoid overwhelming the receiver
    // if (i % 100 == 99)
    // {
    //   usleep(1000); // 1ms delay every 100 messages
    // }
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

      if (recv_mcds_message(sockfd, &msg, &src_addr, src_ip, sizeof(src_ip)) == 0)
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

  // Calculate statistics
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