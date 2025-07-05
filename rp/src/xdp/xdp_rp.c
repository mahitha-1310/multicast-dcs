#include "../common/bpf_defs.h"
#include "../common/router_macros.h"

// Use the unified router macro for RP functionality  
DEFINE_ROUTER(XDP, rp_router, peer_list, iface_counter,
              JOIN, LEAVE, KEEP_ALIVE_ACK,
              JOIN_ACK, JOIN_DENIED, LEAVE_ACK, LEAVE_FAIL)

char _license[] SEC("license") = "GPL";