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
#include "include/mdcs_test.h"
#include "include/test_utils.h"
#include "include/statistics.h"
#include "../interface/types.h"
#include "include/test_common_peer.h"

typedef struct
{
  struct timespec send_time;
  int replied;
  uint32_t seq_num;
  uint64_t timestamp;
  uint64_t rp_processing_time;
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
  uint64_t *total_response_time;
  uint64_t *min_time;
  uint64_t *max_time;
  int *send_complete;
  sequence_stats *stats;
  pthread_mutex_t *stats_mutex;
  advanced_statistics_t *advanced_stats;
  rp_processing_stats_t *rp_processing_stats;
} recv_thread_seq_data_t;

int run_test_seq(int num_joins, const char *rp_addr, FILE *results_file, const char *test_type, int delay_ms, uint64_t baseline_rtt, int no_file_output, advanced_statistics_t *out_stats, double *out_success_rate, rp_processing_stats_t *out_rp_stats);
void *send_thread_seq(void *arg);
void *recv_thread_seq(void *arg);

void print_usage(const char *program_name)
{
  print_usage_base(program_name);
}

int main(int argc, char *argv[])
{
  test_config_t config;

  // Parse command line arguments
  int parse_result = parse_args_common(argc, argv, &config);
  if (parse_result == 1)
  {
    print_usage(argv[0]);
    return EXIT_SUCCESS;
  }
  if (parse_result == -1)
  {
    print_usage(argv[0]);
    return EXIT_FAILURE;
  }

  // Setup and validate configuration
  if (setup_config(&config) != 0)
  {
    print_usage(argv[0]);
    return EXIT_FAILURE;
  }

  print_config_common(&config, " (Sequence Tracking)");

  if (config.use_list_mode)
  {
    int *joins_array = NULL;
    int list_count = 0;

    if (parse_joins_list(config.joins_list, &joins_array, &list_count) < 0)
    {
      fprintf(stderr, "Error parsing joins list: %s\n", config.joins_list);
      return EXIT_FAILURE;
    }

    printf("  Mode: Custom list (%d test sizes with %d repetitions each)\n", list_count, config.repetitions);
    printf("  Test sizes: ");
    for (int i = 0; i < list_count; i++)
    {
      printf("%d%s", joins_array[i], (i < list_count - 1) ? ", " : "\n");
    }
    printf("  Repetitions per test: %d\n\n", config.repetitions);

    FILE *results_file = create_file_common(&config, "_seq");

    if (results_file)
    {
      fprintf(results_file, "=== ENHANCED PERFORMANCE TEST RESULTS ===\n");
      time_t now = time(NULL);
      struct tm *tm_now = localtime(&now);
      fprintf(results_file, "Test Date: %04d-%02d-%02d %02d:%02d:%02d\n",
              tm_now->tm_year + 1900, tm_now->tm_mon + 1, tm_now->tm_mday,
              tm_now->tm_hour, tm_now->tm_min, tm_now->tm_sec);
      fprintf(results_file, "RP Address: %s\n", config.rp_addr);
      fprintf(results_file, "Test Type: %s\n", config.test_type);
      fprintf(results_file, "Delay between requests: %d ms\n", config.delay_ms);
      fprintf(results_file, "Repetitions per test: %d\n", config.repetitions);

      fprintf(results_file, "Test Sizes: ");
      for (int i = 0; i < list_count; i++)
      {
        fprintf(results_file, "%d%s", joins_array[i], (i < list_count - 1) ? ", " : "\n");
      }
      fprintf(results_file, "\n");
    }

    for (int test_idx = 0; test_idx < list_count; test_idx++)
    {
      int num_joins = joins_array[test_idx];
      printf("=== Running test %d/%d: %d JOIN messages (%d repetitions) ===\n",
             test_idx + 1, list_count, num_joins, config.repetitions);

      test_results_t *rep_results = malloc(config.repetitions * sizeof(test_results_t));
      if (!rep_results)
      {
        fprintf(stderr, "Memory allocation failed\n");
        free(joins_array);
        if (results_file)
          fclose(results_file);
        return EXIT_FAILURE;
      }

      // Initialize cross-repetition statistics
      cross_repetition_stats_t cross_stats;
      if (init_cross_repetition_stats(&cross_stats, config.repetitions) != 0)
      {
        fprintf(stderr, "Failed to initialize cross-repetition statistics\n");
        free(rep_results);
        free(joins_array);
        if (results_file)
          fclose(results_file);
        return EXIT_FAILURE;
      }

      for (int rep = 0; rep < config.repetitions; rep++)
      {
        if (config.repetitions > 1)
        {
          printf("  Repetition %d/%d...\n", rep + 1, config.repetitions);
        }

        // Initialize stats structure for this repetition
        advanced_statistics_t rep_stats;
        if (init_advanced_statistics(&rep_stats, num_joins) != 0)
        {
          fprintf(stderr, "Failed to initialize repetition statistics\n");
          continue;
        }

        // Initialize RP processing stats for this repetition
        rp_processing_stats_t rep_rp_stats;
        if (init_rp_processing_stats(&rep_rp_stats, num_joins) != 0)
        {
          fprintf(stderr, "Failed to initialize RP processing statistics for repetition\n");
          cleanup_advanced_statistics(&rep_stats);
          continue;
        }

        // Temporary file for single repetition (if file output enabled)
        FILE *temp_file = config.no_file_output ? NULL : tmpfile();

        double success_rate;
        int result = run_test_seq(num_joins, config.rp_addr, temp_file,
                                  config.test_type, config.delay_ms, config.baseline_rtt, 1, &rep_stats, &success_rate, &rep_rp_stats); // Suppress individual results

        if (result != EXIT_SUCCESS)
        {
          fprintf(stderr, "Test failed on repetition %d with %d JOIN messages\n", rep + 1, num_joins);
          cleanup_advanced_statistics(&rep_stats);
          cleanup_rp_processing_stats(&rep_rp_stats);
          cleanup_cross_repetition_stats(&cross_stats);
          free(rep_results);
          free(joins_array);
          if (results_file)
            fclose(results_file);
          if (temp_file)
            fclose(temp_file);
          return result;
        }

        // Add this repetition's results to cross-repetition stats
        if (rep_stats.is_calculated)
        {
          add_repetition_result(&cross_stats, &rep_stats, success_rate,
                               rep_rp_stats.is_calculated ? &rep_rp_stats : NULL);
        }

        cleanup_advanced_statistics(&rep_stats);
        cleanup_rp_processing_stats(&rep_rp_stats);

        if (temp_file)
        {
          fclose(temp_file);
        }

        // Add delay between repetitions
        if (config.repetitions > 1 && rep < config.repetitions - 1)
        {
          printf("  Waiting %d second(s) before next repetition...\n", config.inter_rep_delay);
          sleep(config.inter_rep_delay);
        }
      }

      // Calculate and display aggregated results
      if (calculate_cross_repetition_stats(&cross_stats) == 0)
      {
        char test_desc[64];
        snprintf(test_desc, sizeof(test_desc), "%d JOIN messages", num_joins);

        print_cross_repetition_stats(&cross_stats, test_desc, config.baseline_rtt);

        if (results_file)
        {
          fprintf(results_file, "--- Test with %d JOIN messages (%d repetitions) ---\n",
                  num_joins, config.repetitions);
          write_cross_repetition_stats_file(results_file, &cross_stats, test_desc, config.baseline_rtt);
        }
      }
      else
      {
        printf("Failed to calculate cross-repetition statistics\n");
        if (results_file)
        {
          fprintf(results_file, "--- Test with %d JOIN messages (%d repetitions) ---\n",
                  num_joins, config.repetitions);
          fprintf(results_file, "Failed to calculate cross-repetition statistics\n");
        }
      }

      cleanup_cross_repetition_stats(&cross_stats);

      free(rep_results);

      if (test_idx < list_count - 1)
      {
        printf("Waiting %d second(s) before next test size...\n\n", config.inter_test_delay);
        sleep(config.inter_test_delay);
      }
    }

    if (results_file)
    {
      fprintf(results_file, "=== ALL TESTS COMPLETED SUCCESSFULLY ===\n");
      fclose(results_file);
      printf("Test results saved to %s\n", generate_filename_common(&config, "_seq"));
    }

    free(joins_array);
    printf("=== All tests completed successfully ===\n");
    return EXIT_SUCCESS;
  }
  else if (config.num_joins > 0)
  {
    printf("  Mode: Single test (%d JOIN messages with %d repetitions)\n\n", config.num_joins, config.repetitions);

    FILE *output_file = create_file_common(&config, "_seq");

    if (config.repetitions > 1)
    {
      for (int rep = 0; rep < config.repetitions; rep++)
      {
        printf("=== Repetition %d/%d ===\n", rep + 1, config.repetitions);

        int result = run_test_seq(config.num_joins, config.rp_addr, output_file,
                                  config.test_type, config.delay_ms, config.baseline_rtt, 0, NULL, NULL, NULL); // Show console output for single tests

        if (result != EXIT_SUCCESS)
        {
          if (output_file)
            fclose(output_file);
          return result;
        }

        if (rep < config.repetitions - 1)
        {
          printf("Waiting %d second(s) before next repetition...\n\n", config.inter_rep_delay);
          sleep(config.inter_rep_delay);
        }
      }
    }
    else
    {
      int result = run_test_seq(config.num_joins, config.rp_addr, output_file,
                                config.test_type, config.delay_ms, config.baseline_rtt, 0, NULL, NULL, NULL); // Show console output for single tests
      if (output_file)
        fclose(output_file);
      return result;
    }

    if (output_file)
    {
      fclose(output_file);
    }

    return EXIT_SUCCESS;
  }
  // Default test suite mode
  else
  {
    printf("  Mode: Test suite (10, 100, 1K, 10K, 100K messages with %d repetitions each)\n\n", config.repetitions);

    FILE *results_file = create_file_common(&config, "_seq");

    if (results_file)
    {
      fprintf(results_file, "=== PERFORMANCE TEST SUITE RESULTS (SEQUENCE TRACKING) ===\n");
      time_t now = time(NULL);
      struct tm *tm_now = localtime(&now);
      fprintf(results_file, "Test Date: %04d-%02d-%02d %02d:%02d:%02d\n",
              tm_now->tm_year + 1900, tm_now->tm_mon + 1, tm_now->tm_mday,
              tm_now->tm_hour, tm_now->tm_min, tm_now->tm_sec);
      fprintf(results_file, "RP Address: %s\n", config.rp_addr);
      fprintf(results_file, "Test Type: %s\n", config.test_type);
      fprintf(results_file, "Delay between requests: %d ms\n", config.delay_ms);
      fprintf(results_file, "Repetitions per test: %d\n", config.repetitions);

      fprintf(results_file, "Test Sizes: ");
      for (int i = 0; i < TEST_SUITE_COUNT; i++)
      {
        fprintf(results_file, "%d%s", TEST_SUITE_SIZES[i], (i < TEST_SUITE_COUNT - 1) ? ", " : "\n");
      }
      fprintf(results_file, "\n");
    }

    for (int i = 0; i < TEST_SUITE_COUNT; i++)
    {
      printf("=== Running test %d/%d: %d JOIN messages (%d repetitions) ===\n",
             i + 1, TEST_SUITE_COUNT, TEST_SUITE_SIZES[i], config.repetitions);

      // Initialize cross-repetition statistics for this test size
      cross_repetition_stats_t cross_stats;
      if (init_cross_repetition_stats(&cross_stats, config.repetitions) != 0)
      {
        fprintf(stderr, "Failed to initialize cross-repetition statistics\n");
        if (results_file)
          fclose(results_file);
        return EXIT_FAILURE;
      }

      // Run repetitions for this test size
      for (int rep = 0; rep < config.repetitions; rep++)
      {
        if (config.repetitions > 1)
        {
          printf("  Repetition %d/%d...\n", rep + 1, config.repetitions);
        }

        // Initialize stats structure for this repetition
        advanced_statistics_t rep_stats;
        if (init_advanced_statistics(&rep_stats, TEST_SUITE_SIZES[i]) != 0)
        {
          fprintf(stderr, "Failed to initialize repetition statistics\n");
          continue;
        }

        // Initialize RP processing stats for this repetition
        rp_processing_stats_t rep_rp_stats;
        if (init_rp_processing_stats(&rep_rp_stats, TEST_SUITE_SIZES[i]) != 0)
        {
          fprintf(stderr, "Failed to initialize RP processing statistics for repetition\n");
          cleanup_advanced_statistics(&rep_stats);
          continue;
        }

        double success_rate;
        int result = run_test_seq(TEST_SUITE_SIZES[i], config.rp_addr, NULL,
                                  config.test_type, config.delay_ms, config.baseline_rtt, 1, &rep_stats, &success_rate, &rep_rp_stats); // Suppress individual results, no temp file
        if (result != EXIT_SUCCESS)
        {
          fprintf(stderr, "Test failed with %d JOIN messages\n", TEST_SUITE_SIZES[i]);
          cleanup_advanced_statistics(&rep_stats);
          cleanup_rp_processing_stats(&rep_rp_stats);
          cleanup_cross_repetition_stats(&cross_stats);
          if (results_file)
            fclose(results_file);
          return result;
        }

        // Add this repetition's results to cross-repetition stats
        if (rep_stats.is_calculated)
        {
          add_repetition_result(&cross_stats, &rep_stats, success_rate,
                               rep_rp_stats.is_calculated ? &rep_rp_stats : NULL);
        }

        cleanup_advanced_statistics(&rep_stats);
        cleanup_rp_processing_stats(&rep_rp_stats);

        if (config.repetitions > 1 && rep < config.repetitions - 1)
        {
          printf("  Waiting %d second(s) before next repetition...\n", config.inter_rep_delay);
          sleep(config.inter_rep_delay);
        }
      }

      // Calculate and display aggregated results for this test size
      if (calculate_cross_repetition_stats(&cross_stats) == 0)
      {
        char test_desc[64];
        snprintf(test_desc, sizeof(test_desc), "%d JOIN messages", TEST_SUITE_SIZES[i]);

        print_cross_repetition_stats(&cross_stats, test_desc, config.baseline_rtt);

        if (results_file)
        {
          fprintf(results_file, "--- Test with %d JOIN messages (%d repetitions) ---\n",
                  TEST_SUITE_SIZES[i], config.repetitions);
          write_cross_repetition_stats_file(results_file, &cross_stats, test_desc, config.baseline_rtt);
        }
      }
      else
      {
        printf("Failed to calculate cross-repetition statistics for %d JOIN messages\n", TEST_SUITE_SIZES[i]);
        if (results_file)
        {
          fprintf(results_file, "--- Test with %d JOIN messages (%d repetitions) ---\n",
                  TEST_SUITE_SIZES[i], config.repetitions);
          fprintf(results_file, "Failed to calculate cross-repetition statistics\n");
        }
      }

      cleanup_cross_repetition_stats(&cross_stats);

      if (i < TEST_SUITE_COUNT - 1)
      {
        printf("Waiting %d second(s) before next test...\n\n", config.inter_test_delay);
        sleep(config.inter_test_delay);
      }
    }

    if (results_file)
    {
      fprintf(results_file, "=== ALL TESTS COMPLETED SUCCESSFULLY ===\n");
      fclose(results_file);
      printf("Test results saved to %s\n", generate_filename_common(&config, "_seq"));
    }

    printf("=== All tests completed successfully ===\n");
    return EXIT_SUCCESS;
  }
}

int run_test_seq(int num_joins, const char *rp_addr, FILE *results_file, const char *test_type, int delay_ms, uint64_t baseline_rtt, int suppress_console_output, advanced_statistics_t *out_stats, double *out_success_rate, rp_processing_stats_t *out_rp_stats)
{
  struct sockaddr_in6 dest_addr;
  int sockfd;

  // Create socket
  sockfd = create_ipv6_raw_socket_client_test(IP_PORT, NULL);
  if (sockfd < 0)
  {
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

  // Initialize advanced statistics
  advanced_statistics_t advanced_stats;
  if (init_advanced_statistics(&advanced_stats, num_joins) != 0)
  {
    fprintf(stderr, "Failed to initialize advanced statistics\n");
    close(sockfd);
    return EXIT_FAILURE;
  }

  // Initialize RP processing statistics
  rp_processing_stats_t rp_processing_stats;
  if (init_rp_processing_stats(&rp_processing_stats, num_joins) != 0)
  {
    fprintf(stderr, "Failed to initialize RP processing statistics\n");
    cleanup_advanced_statistics(&advanced_stats);
    close(sockfd);
    return EXIT_FAILURE;
  }

  // Thread synchronization
  pthread_mutex_t stats_mutex = PTHREAD_MUTEX_INITIALIZER;
  int send_complete = 0;
  int replies_received = 0;
  uint64_t total_response_time = 0;
  uint64_t min_time = UINT64_MAX;
  uint64_t max_time = 0;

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
      .stats_mutex = &stats_mutex,
      .advanced_stats = &advanced_stats,
      .rp_processing_stats = &rp_processing_stats};

  pthread_t send_tid, recv_tid;
  pthread_create(&send_tid, NULL, send_thread_seq, &send_data);
  pthread_create(&recv_tid, NULL, recv_thread_seq, &recv_data);

  pthread_join(send_tid, NULL);
  pthread_join(recv_tid, NULL);

  // Calculate success rate
  double success_rate = (double)replies_received / num_joins * 100.0;

  // Output success rate if requested
  if (out_success_rate)
  {
    *out_success_rate = success_rate;
  }

  // Calculate RP processing time statistics
  uint64_t total_rp_processing_time = 0;
  uint64_t min_rp_processing = UINT64_MAX;
  uint64_t max_rp_processing = 0;
  int rp_processing_count = 0;

  for (int i = 0; i < num_joins; i++)
  {
    if (tests[i].replied && tests[i].rp_processing_time > 0)
    {
      total_rp_processing_time += tests[i].rp_processing_time;
      if (tests[i].rp_processing_time < min_rp_processing)
        min_rp_processing = tests[i].rp_processing_time;
      if (tests[i].rp_processing_time > max_rp_processing)
        max_rp_processing = tests[i].rp_processing_time;
      rp_processing_count++;
    }
  }

  // Only print console results if not suppressed
  if (!suppress_console_output)
  {
    printf("\n=== Test Results (%s) ===\n", test_type);
    printf("Joins sent: %d\n", num_joins);
    printf("Replies received: %d\n", replies_received);
    printf("Success rate: %.2f%%\n", success_rate);

    if (replies_received > 0)
    {
      uint64_t avg_response_time = total_response_time / replies_received;
      printf("Average total RTT: %lu ns\n", avg_response_time);
      printf("Min total RTT: %lu ns\n", min_time);
      printf("Max total RTT: %lu ns\n", max_time);

      if (rp_processing_count > 0)
      {
        uint64_t avg_rp_processing = total_rp_processing_time / rp_processing_count;
        printf("Average RP processing time: %lu ns\n", avg_rp_processing);
        printf("Min RP processing time: %lu ns\n", min_rp_processing);
        printf("Max RP processing time: %lu ns\n", max_rp_processing);

        uint64_t avg_network_overhead = avg_response_time - avg_rp_processing;
        printf("Average network overhead: %lu ns\n", avg_network_overhead);
      }

      apply_baseline_rtt_console(baseline_rtt, avg_response_time, min_time, max_time);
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
      uint64_t avg_response_time = total_response_time / replies_received;
      fprintf(results_file, "Mean total RTT: %lu ns\n", avg_response_time);
      fprintf(results_file, "Min total RTT: %lu ns\n", min_time == UINT64_MAX ? 0 : min_time);
      fprintf(results_file, "Max total RTT: %lu ns\n", max_time);

      if (rp_processing_count > 0)
      {
        uint64_t avg_rp_processing = total_rp_processing_time / rp_processing_count;
        fprintf(results_file, "Mean RP processing time: %lu ns\n", avg_rp_processing);
        fprintf(results_file, "Min RP processing time: %lu ns\n", min_rp_processing);
        fprintf(results_file, "Max RP processing time: %lu ns\n", max_rp_processing);

        uint64_t avg_network_overhead = avg_response_time - avg_rp_processing;
        fprintf(results_file, "Mean network overhead: %lu ns\n", avg_network_overhead);

        double rp_processing_percentage = (double)avg_rp_processing / avg_response_time * 100.0;
        fprintf(results_file, "RP processing percentage: %.2f%%\n", rp_processing_percentage);
      }

      apply_baseline_rtt_file(results_file, baseline_rtt, avg_response_time, min_time, max_time);

      // Calculate and write advanced statistics
      if (calculate_advanced_statistics(&advanced_stats) == 0)
      {
        write_advanced_statistics_file(results_file, &advanced_stats, baseline_rtt);
      }

      // Calculate RP processing statistics
      if (calculate_rp_processing_stats(&rp_processing_stats) == 0)
      {
        // RP processing stats calculated successfully
        // Will be used for cross-repetition aggregation
      }
    }

    fprintf(results_file, "\n");
  }

  // Copy results if output stats requested
  if (out_stats && advanced_stats.is_calculated)
  {
    // Initialize the output stats structure first
    if (init_advanced_statistics(out_stats, advanced_stats.sample_capacity) == 0)
    {
      // Copy basic metrics
      out_stats->sample_count = advanced_stats.sample_count;
      out_stats->sum_rtt = advanced_stats.sum_rtt;
      out_stats->sum_squares = advanced_stats.sum_squares;
      out_stats->min_rtt = advanced_stats.min_rtt;
      out_stats->max_rtt = advanced_stats.max_rtt;

      // Copy calculated metrics
      out_stats->mean_rtt = advanced_stats.mean_rtt;
      out_stats->variance = advanced_stats.variance;
      out_stats->std_deviation = advanced_stats.std_deviation;
      out_stats->coefficient_of_variation = advanced_stats.coefficient_of_variation;
      out_stats->median_rtt = advanced_stats.median_rtt;
      out_stats->mode_rtt = advanced_stats.mode_rtt;
      out_stats->percentile_90 = advanced_stats.percentile_90;
      out_stats->percentile_95 = advanced_stats.percentile_95;
      out_stats->percentile_99 = advanced_stats.percentile_99;
      out_stats->outlier_count = advanced_stats.outlier_count;
      out_stats->outlier_percentage = advanced_stats.outlier_percentage;
      out_stats->timeout_failures = advanced_stats.timeout_failures;
      out_stats->jitter = advanced_stats.jitter;
      out_stats->mode_frequency = advanced_stats.mode_frequency;
      out_stats->is_calculated = advanced_stats.is_calculated;

      // Copy sample data if available
      if (advanced_stats.sample_count > 0 && advanced_stats.rtt_samples)
      {
        memcpy(out_stats->rtt_samples, advanced_stats.rtt_samples,
               advanced_stats.sample_count * sizeof(uint64_t));
      }
    }
  }

  // Copy RP processing results if requested
  if (out_rp_stats && rp_processing_stats.is_calculated) {
    // Initialize the output RP processing stats structure
    if (init_rp_processing_stats(out_rp_stats, rp_processing_stats.sample_capacity) == 0) {
      // Copy basic metrics
      out_rp_stats->sample_count = rp_processing_stats.sample_count;
      out_rp_stats->sum_rp_processing = rp_processing_stats.sum_rp_processing;
      out_rp_stats->min_rp_processing = rp_processing_stats.min_rp_processing;
      out_rp_stats->max_rp_processing = rp_processing_stats.max_rp_processing;

      // Copy calculated metrics
      out_rp_stats->mean_rp_processing = rp_processing_stats.mean_rp_processing;
      out_rp_stats->median_rp_processing = rp_processing_stats.median_rp_processing;
      out_rp_stats->is_calculated = rp_processing_stats.is_calculated;

      // Copy sample data if available
      if (rp_processing_stats.sample_count > 0 && rp_processing_stats.rp_processing_samples) {
        memcpy(out_rp_stats->rp_processing_samples, rp_processing_stats.rp_processing_samples,
               rp_processing_stats.sample_count * sizeof(uint64_t));
      }
    }
  }

  // Always cleanup the local stats
  cleanup_advanced_statistics(&advanced_stats);
  cleanup_rp_processing_stats(&rp_processing_stats);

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

          // Calculate total RTT (client send time -> client receive time)
          uint64_t total_rtt = timespec_diff_ns(&data->tests[index].send_time, &recv_time);

          // Calculate RP processing time (client send timestamp -> RP processing timestamp)
          uint64_t rp_processing_time = packet.timestamp - data->tests[index].timestamp;
          data->tests[index].rp_processing_time = rp_processing_time;

          data->tests[index].replied = 1;
          (*data->replies_received)++;
          *data->total_response_time += total_rtt;

          if (total_rtt < *data->min_time)
            *data->min_time = total_rtt;
          if (total_rtt > *data->max_time)
            *data->max_time = total_rtt;

          // Add both metrics to advanced statistics
          pthread_mutex_lock(data->stats_mutex);
          add_rtt_sample(data->advanced_stats, total_rtt);
          // Add RP processing sample for cross-repetition stats
          if (rp_processing_time > 0) {
            add_rp_processing_sample(data->rp_processing_stats, rp_processing_time);
          }
          pthread_mutex_unlock(data->stats_mutex);
        }
      }
    }
  }

  return NULL;
}