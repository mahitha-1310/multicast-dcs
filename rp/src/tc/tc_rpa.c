#include "../common/tc_defs.h"
#include "../common/defs.h"
#include "../common/util_tc.h"

// Use the generic TC router macro for RPA functionality
DEFINE_TC_ROUTER(rpa_router, rp_list, iface_counter_rp,
                 MESH_JOIN, MESH_LEAVE, MESH_KEEP_ALIVE_ACK,
                 MESH_JOIN_ACK, MESH_JOIN_DENIED, MESH_LEAVE_ACK, MESH_LEAVE_FAIL)

char _license[] SEC("license") = "GPL";