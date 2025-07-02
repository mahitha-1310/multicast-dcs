#ifndef BPF_MAP_UTILS_H
#define BPF_MAP_UTILS_H

#include <stddef.h>

// BPF map configuration structure
typedef struct {
    const char *name;
    const char *pin_path;
    size_t key_size;
    size_t value_size;
    int max_entries;
} bpf_map_config_t;

// Standard map configurations
#define PEER_MAP_CONFIG(pin_path) { \
    .name = "peer_list", \
    .pin_path = pin_path, \
    .key_size = sizeof(struct ip_ifindex), \
    .value_size = sizeof(__u64), \
    .max_entries = MAX_ENTRIES \
}

#define RP_MAP_CONFIG(pin_path) { \
    .name = "rp_list", \
    .pin_path = pin_path, \
    .key_size = sizeof(struct ip_ifindex), \
    .value_size = sizeof(__u64), \
    .max_entries = MAX_ENTRIES_MESH \
}

#define IFACE_COUNTER_CONFIG(pin_path) { \
    .name = "iface_counter", \
    .pin_path = pin_path, \
    .key_size = sizeof(__u32), \
    .value_size = sizeof(__u32), \
    .max_entries = MAX_IFACES \
}

// Initialize and pin BPF map using configuration
int initialize_bpf_map(const bpf_map_config_t *config);

// Initialize multiple maps at once
int initialize_bpf_maps(const bpf_map_config_t *configs, size_t count);

#endif // BPF_MAP_UTILS_H