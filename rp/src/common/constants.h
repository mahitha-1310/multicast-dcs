#ifndef CONSTANTS_H
#define CONSTANTS_H

#define BUFFER_SIZE 2048

#define MAX_IFACES 512
#define MAX_ENTRIES 12000
#define MAX_ENRTIES_MESH 15

#define KEEP_ALIVE_INTERVAL 60
#define KEEP_ALIVE_INTERVAL_MESH 30

#define PEER_LIST_PIN_PATH "/sys/fs/bpf/peer_list"
#define IFACE_COUNTER_PIN_PATH "/sys/fs/bpf/iface_counter"

#endif /* CONSTANTS_H */