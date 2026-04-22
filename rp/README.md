# MDCS - Multicast Distributed Consensus System

## Requirements

- Linux kernel 4+ (5.15+ or 6.x recommended)
- eBPF support: `CONFIG_BPF=y`, `CONFIG_BPF_SYSCALL=y`, `CONFIG_BPF_JIT=y`
- TC support: `CONFIG_NET_CLS_BPF=y`, `CONFIG_NET_ACT_BPF=y`
- XDP support: `CONFIG_XDP_SOCKETS=y`

## Build

```sh
make             # Userspace only (peer, rp_complete, rpa_complete)
make xdp         # XDP eBPF variant (xdp_rp.o, xdp_rpa.o, rp, rpa, peer, loader)
make tc          # TC eBPF variant (tc_rp.o, tc_rpa.o, rp, rpa, peer, loader)
make hxdp        # hXDP variant (hxdp_rp.o, hxdp_rpa.o, loader, peer)
make hxdp-test-seq # hXDP test variant with sequence tracking
make all         # All components except hxdp
make test-seq    # Performance test components with sequence tracking
make clean       # Remove build artifacts
make distclean   # Remove build artifacts and dependencies (libbpf)
```

If the libbpf built won't build, then do the following:

```sh
git clone --depth=1 --branch v1.3.0 https://github.com/libbpf/libbpf.git
cd libbpf/src && make && make install_headers PREFIX=../
cd ../../
```

then build again

### Building hXDP on Systems with Older Kernel Headers

For systems with older kernel headers (e.g., kernel 5.6), specify the kernel source path:

```sh
make hxdp KERNEL_INCLUDE=/path/to/linux-x.x.x/include
make hxdp-test-seq KERNEL_INCLUDE=/path/to/linux-x.x.x/include
```

This allows hXDP programs to compile using kernel UAPI headers from a specific kernel version.

## Components

### Userspace Complete (`rp_complete`, `rpa_complete`)
- Full control and data plane in userspace
- No eBPF dependencies
- Easier debugging

### eBPF Variant (`rp`, `rpa` with XDP/TC)
- Control plane in userspace
- Data plane in XDP/TC eBPF for fast path processing
- Requires `loader` to attach eBPF programs

### Peer (`peer`)
- Client that sends JOIN/LEAVE/KEEP_ALIVE messages
- Used by all variants

## Configuration Files

### Peer Configuration (`peer.conf`)
```
PEER_ADDRESS=2001:db8::101  # Local unicast address this peer binds to (recommended)
RP_ADDRESS=2001:db8::10     # Unicast address of the RP this peer joins
RP_GROUP_ADDRESS=ff15::1    # Multicast address for the RP peer group
```

`PEER_ADDRESS` is strongly recommended when running multiple peers on the same host.
Each peer process should use a unique `PEER_ADDRESS` so JOIN/LEAVE/data forwarding can
be tracked per peer instance without identity collisions.

### RP Configuration (`rp.conf`)
```
RP_ADDRESS=2001:db8::10        # Local unicast address this RP instance binds to
RP_GROUP_ADDRESS=ff15::1    # Multicast address for local peers
RPA_ADDRESS=2001:db8::1     # Unicast address of RPA (optional for mesh)
MESH_ADDRESS=ff15::2        # Multicast address for RP mesh (optional)
```
- **Standalone mode**: `RP_ADDRESS` + `RP_GROUP_ADDRESS` (no mesh)
- **Mesh mode**: All three addresses (connects to RPA via mesh)

`RP_ADDRESS` is required when running more than one RP process. Each RP must use a unique
`RP_ADDRESS` and normally a distinct `RP_GROUP_ADDRESS` to keep peer domains isolated.
Peers should use the matching `RP_ADDRESS`/`RP_GROUP_ADDRESS` pair for exactly one RP.

### Multi-RP Isolation Model
- Each peer joins exactly one RP by using one `RP_ADDRESS` and one `RP_GROUP_ADDRESS`.
- Peers do not exchange traffic directly; RP forwards peer data on its own peer group.
- Multiple RPs can run concurrently with independent peer tables as long as each RP uses
  a different `RP_ADDRESS` (socket bind isolation).
- Peers on different RP groups do not communicate unless inter-RP forwarding is explicitly added.

### RPA Configuration (`rpa.conf`)
```
MESH_ADDRESS=ff15::2        # Multicast address for RP mesh
```

### Loader Configuration (`loader.conf`)
```
PROGRAM_TYPE=XDP                      # XDP or TC
PROG_PATH=build/xdp_rp.o             # Path to eBPF object file
SECTION=rp_router                     # Section name in eBPF program (optional)
OFFLOAD_INTERFACES=eth0,eth1          # Specific interfaces (optional, default: all)
OFFLOAD_MODE=native                   # XDP: generic/native/HW (optional)
TC_DIRECTION=ingress                  # TC: ingress/egress (optional, default: ingress)
```

## Usage

### Userspace Complete
```sh
sudo ./build/rp_complete rp.conf
sudo ./build/rpa_complete rpa.conf
./build/peer peer.conf
```

Example with two independent RPs:
```sh
sudo ./build/rp_complete rp1.conf
sudo ./build/rp_complete rp2.conf

# Peers attached to RP1 domain (same RP, different peer identities)
sudo ./build/peer peer_rp1_p1.conf
sudo ./build/peer peer_rp1_p2.conf

# Peers attached to RP2 domain (same RP, different peer identities)
sudo ./build/peer peer_rp2_p1.conf
sudo ./build/peer peer_rp2_p2.conf
```

Validation flow:
```sh
# In each peer terminal
# 1) press j to JOIN
# 2) press any key except j/l/k/q to send data-plane payload
# 3) press l to LEAVE, q to quit
```

### XDP eBPF
```sh
sudo ./build/loader loader.conf       # Load XDP program
sudo ./build/rp rp.conf               # Start RP daemon
sudo ./build/rpa rpa.conf             # Start RPA daemon
./build/peer peer.conf                # Start peer
```

### TC eBPF
```sh
sudo ./build/loader loader.conf       # Load TC program
sudo ./build/rp rp.conf               # Start RP daemon
sudo ./build/rpa rpa.conf             # Start RPA daemon
./build/peer peer.conf                # Start peer
```

## Performance Testing

### Build Test Components
```sh
make test     # Builds test_peer, test_rp, test_xdp_rp.o, test_tc_rp.o
```

### Run Performance Tests
```sh
./build/test_peer --help              # Show all available options and arguments

# Examples:
./build/test_peer --config peer.conf --num-joins 1000 --test-type XDP
./build/test_peer --config peer.conf --test-type TC --delay 5
./build/test_peer --config peer.conf  # Full test suite (10, 100, 1K, 10K, 100K joins)
```

Test types: `US` (userspace), `XDP`, `TC`

## Scripts

All scripts located in `scripts/` directory:

```sh
# eBPF Management
./scripts/remove_bpf_maps.sh                      # Remove pinned BPF maps from /sys/fs/bpf/
./scripts/remove_ebpfs.sh                         # Remove all XDP/TC programs from interfaces
./scripts/check_interfaces_for_ebpfs.sh           # List active eBPF programs on interfaces

# Performance Testing
./scripts/isolated_performance_test.sh <config> [num_peers] [test_type] [num_requests] [baseline_rtt]
# Run performance tests with isolated network namespaces
# Example: ./scripts/isolated_performance_test.sh peer.conf 3 XDP 1000

./scripts/get_avg_rtt.sh <ipv6_addr> [count] [unit]
# Measure baseline RTT using MTR
# Example: ./scripts/get_avg_rtt.sh 2001:db8::1 100 ns

# Monitoring
./scripts/tcpdump_monitor.sh <interface>
# Monitor protocol 222 packets on interface, generates stats on Ctrl+C
```
