#ifndef CONSTANTS_H
#define CONSTANTS_H

#define BUFFER_SIZE 2048
#define INET6_ADDRSTRLEN 46

#define MAX_IFACES 512
#define MAX_ENTRIES 12000
#define MAX_ENTRIES_MESH 15

#define IP_PORT 222

#define KEEP_ALIVE_INTERVAL 10
#define KEEP_ALIVE_INTERVAL_MESH 30

// Garbage collection thresholds in seconds
#define GC_THRESHOLD_PEERS 60
#define GC_THRESHOLD_MESH 60
#define GC_INTERVAL 30 // Run garbage collection every 30 seconds

#define STATUS_REPORT_INTERVAL 10

#define BPF_PIN_BASE_PATH "/sys/fs/bpf"
#define PEER_LIST_PIN_PATH BPF_PIN_BASE_PATH "/peer_list"
#define RP_LIST_PIN_PATH BPF_PIN_BASE_PATH "/rp_list"
#define IFACE_COUNTER_PIN_PATH BPF_PIN_BASE_PATH "/iface_counter"
#define IFACE_COUNTER_RP_PIN_PATH BPF_PIN_BASE_PATH "/iface_counter_rp"
#define MULTICAST_ADDR_PIN_PATH BPF_PIN_BASE_PATH "/multicast_addr_map"

#endif