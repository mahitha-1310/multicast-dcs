#ifndef CONSTANTS_H
#define CONSTANTS_H

// Buffer and networking constants
#define BUFFER_SIZE 2048
#define INET6_ADDRSTRLEN 46

// BPF map limits
#define MAX_IFACES 512
#define MAX_ENTRIES 12000
#define MAX_ENTRIES_MESH 15

// Network protocol configuration
#define IP_PORT 222

#define KEEP_ALIVE_INTERVAL 10
#define KEEP_ALIVE_INTERVAL_MESH 30

// Garbage collection thresholds (in seconds)
#define GC_THRESHOLD_PEERS 120 // 2 * KEEP_ALIVE_INTERVAL
#define GC_THRESHOLD_MESH 90   // 3 * KEEP_ALIVE_INTERVAL_MESH
#define GC_INTERVAL 30         // Run garbage collection every 30 seconds

// Status reporting intervals
#define STATUS_REPORT_INTERVAL 10

// BPF map pin paths - standardized naming
#define BPF_PIN_BASE_PATH "/sys/fs/bpf"
#define PEER_LIST_PIN_PATH BPF_PIN_BASE_PATH "/peer_list"
#define RP_LIST_PIN_PATH BPF_PIN_BASE_PATH "/rp_list"
#define IFACE_COUNTER_PIN_PATH BPF_PIN_BASE_PATH "/iface_counter"
#define IFACE_COUNTER_RP_PIN_PATH BPF_PIN_BASE_PATH "/iface_counter_rp"
#define MULTICAST_ADDR_PIN_PATH BPF_PIN_BASE_PATH "/multicast_addr_map"

#endif