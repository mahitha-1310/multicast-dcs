#ifndef DAEMON_FRAMEWORK_H
#define DAEMON_FRAMEWORK_H

#include <pthread.h>
#include "../interface/types.h"
#include "bpf_map_utils.h"

// Daemon configuration structure
typedef struct {
    // Configuration keys
    const char *group_addr_key;
    const char *port_key;
    
    // BPF map configurations
    const bpf_map_config_t *map_configs;
    size_t map_count;
    
    // Keep-alive settings
    MCDS_T keep_alive_state;
    int keep_alive_interval;
    
    // Daemon identification
    const char *daemon_name;
    const char *participant_type;
} daemon_config_t;

// Standard daemon configurations
extern const daemon_config_t RP_DAEMON_CONFIG;
extern const daemon_config_t RPA_DAEMON_CONFIG;

// Generic daemon framework functions
int daemon_initialize(const daemon_config_t *config);
int daemon_run(const daemon_config_t *config, int argc, char *argv[]);
void *daemon_keepalive_thread(void *arg);

#endif // DAEMON_FRAMEWORK_H