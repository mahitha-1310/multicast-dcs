#include "../common/tc_defs.h"
#include "../common/defs.h"
#include "../common/util_tc.h"

// Use the generic TC router macro for RP functionality
DEFINE_TC_ROUTER(rp_router, peer_list, iface_counter,
                 JOIN, LEAVE, KEEP_ALIVE_ACK,
                 JOIN_ACK, JOIN_DENIED, LEAVE_ACK, LEAVE_FAIL)

char _license[] SEC("license") = "GPL";