# MDCS

## System Requirements

### Operating System
- **Linux** only

### Kernel Requirements
- **Minimum Kernel Version**: 5.8+ (for full eBPF feature support)
- **Recommended**: Linux 5.15+ or 6.x for optimal eBPF performance
- **Required Kernel Features**:
  - CONFIG_BPF=y
  - CONFIG_BPF_SYSCALL=y  
  - CONFIG_BPF_JIT=y
  - CONFIG_HAVE_EBPF_JIT=y
  - CONFIG_BPF_EVENTS=y
  - CONFIG_NET_CLS_BPF=y (for TC programs)
  - CONFIG_NET_ACT_BPF=y (for TC programs)
  - CONFIG_XDP_SOCKETS=y (for XDP programs)

### Verify Kernel Support
```sh
# Check kernel version
# At least version 5 needed
uname -r
```
## Build System

The project supports multiple build configurations:

### Build Targets

- **`make`** (default): Build userspace-only components
- **`make xdp`**: Build XDP eBPF components  
- **`make tc`**: Build TC eBPF components
- **`make all`**: Build all components
- **`make test`**: Build performance test programs
- **`make test-seq`**: Build sequence tracking test programs
- **`make clean`**: Remove build artifacts
- **`make distclean`**: Remove all build artifacts and dependencies

## Versions and Usage

### 1. Userspace-Only Version (Default)

**Build:**
```sh
make
```

**Components built:**
- `build/peer` - Peer client for sending JOIN/LEAVE messages
- `build/rp_complete` - Complete RP (Replication Point) implementation
- `build/rpa_complete` - Complete RPA implementation

**Run:**
```sh
./build/rp_complete rp.conf

./build/rpa_complete rpa.conf

./build/peer peer.conf
# Interactive mode: 'j' = JOIN, 'l' = LEAVE, 'k' = KEEP_ALIVE_ACK, 'q' = quit
```

### 2. XDP eBPF Version

**Build:**
```sh
make xdp
```

**Components built:**
- `build/xdp_rp.o` - XDP eBPF program for RP
- `build/xdp_rpa.o` - XDP eBPF program for RPA
- `build/loader` - eBPF program loader
- `build/rp` - RP userspace daemon (works with eBPF maps)
- `build/rpa` - RPA userspace daemon (works with eBPF maps)
- `build/peer` - Peer client

**Run:**
```sh
# Load XDP program (attaches to all interfaces)
sudo ./build/loader loader.conf
# Edit loader.conf: PROGRAM_TYPE=XDP, PROG_PATH=build/xdp_rp.o

# Or load to specific interfaces with hardware offload
# Edit loader.conf: PROGRAM_TYPE=XDP, PROG_PATH=build/xdp_rp.o, OFFLOAD_INTERFACES=eth0,eth1, OFFLOAD_MODE=HW

sudo ./build/rp rp.conf

sudo ./build/rpa rpa.conf

./build/peer peer.conf
```

### 3. TC eBPF Version

**Build:**
```sh
make tc
```

**Components built:**
- `build/tc_rp.o` - TC eBPF program for RP
- `build/tc_rpa.o` - TC eBPF program for RPA
- `build/loader` - eBPF program loader
- `build/rp` - RP userspace daemon (works with eBPF maps)
- `build/rpa` - RPA userspace daemon (works with eBPF maps)
- `build/peer` - Peer client

**Run:**
```sh
# Load TC program attaches to all interface ingress points
sudo ./build/loader loader.conf
# Edit loader.conf: PROGRAM_TYPE=TC, PROG_PATH=build/tc_rp.o

# Or load to specific interfaces on egress
# Edit loader.conf: PROGRAM_TYPE=TC, PROG_PATH=build/tc_rp.o, OFFLOAD_INTERFACES=veth0, TC_DIRECTION=egress

sudo ./build/rp rp.conf

sudo ./build/rpa rpa.conf

./build/peer peer.conf
```

### 4. hXDP Hardware-Accelerated Version

**Build:**
```sh
make hxdp
```

**Components built:**
- `build/hxdp_rp.o` - hXDP-compatible RP program with linear control flow
- `build/hxdp_rpa.o` - hXDP-compatible RPA program with linear control flow

**Features:**
- **Simplified control flow**: Linear execution paths to minimize register pressure
- **Sephirot CPU compatible**: Optimized for hXDP's FPGA-based soft CPU architecture
- **Minimal register usage**: Reduced variable declarations and reused registers
- **Single-file implementation**: No complex macros or includes

**Usage with hXDP platform:**
```sh
# Compile for hXDP (these .o files are compatible with hXDP's parallelizer)
make hxdp

# Use hxdp_rp.o and hxdp_rpa.o with your hXDP deployment tools
# Follow hXDP documentation for loading programs onto NetFPGA-SUME platform
```

**Key differences from regular XDP:**
- **No macro complexity**: Direct implementation without DEFINE_ROUTER macros
- **Linear code paths**: Uses goto labels instead of nested switch statements
- **Reduced map operations**: Minimal map lookups per execution path
- **Fixed data structures**: Uses existing ip_ifindex_t and mcds_i types
- **Register-conscious**: Designed to avoid "too many registers" compilation errors

## Performance Testing

**Build tests:**
```sh
make test
```

**Components built:**
- `build/test_peer` - Performance test client for JOIN message throughput
- `build/test_rp` - Test RP daemon  
- `build/test_xdp_rp.o` - XDP test program with consistent read/write operations
- `build/test_tc_rp.o` - TC test program with consistent read/write operations
- `build/loader` - eBPF program loader for test programs

### Test Peer Performance

**New Command-Line Interface (Recommended):**
```sh
# Show help
./build/test_peer --help

# Single test with specific number
./build/test_peer --config peer.conf --num-joins 1000 --test-type XDP
# Tests with 1000 JOIN messages against XDP program

./build/test_peer --config peer.conf --num-joins 1000 --test-type XDP --delay 5
# Tests with 1000 JOIN messages against XDP program with 5ms delay between requests

./build/test_peer --config peer.conf --num-joins 500 --delay 1 --no-file
# Tests with 500 JOIN messages with 1ms delay, no file output (for isolated testing)

# With baseline RTT subtraction for processing time analysis
BASELINE_RTT=$(./get_avg_rtt.sh 2001:db8::1 100 ns | tail -1)
./build/test_peer --config peer.conf --num-joins 1000 --test-type XDP --baseline-rtt $BASELINE_RTT
# Shows both raw RTT and baseline-adjusted processing times
```

**Automatic test suite (recommended):**
```sh
./build/test_peer --config peer.conf
# Runs comprehensive test suite with:
# - 10 JOIN messages
# - 100 JOIN messages  
# - 1,000 JOIN messages
# - 10,000 JOIN messages
# - 100,000 JOIN messages
# Default test type: US (userspace)

./build/test_peer --config peer.conf --test-type XDP --delay 2
# Run full test suite against XDP program with 2ms delay between requests

./build/test_peer --config peer.conf --test-type TC --no-file
# Run test suite against TC program with no file output

# With baseline RTT subtraction
BASELINE_RTT=$(./get_avg_rtt.sh 2001:db8::1 100 ns | tail -1)
./build/test_peer --config peer.conf --test-type XDP --baseline-rtt $BASELINE_RTT
# Run test suite with baseline RTT subtraction for processing time analysis
```

**Legacy Interface (Still Supported):**
```sh
./build/test_peer peer.conf 1000 XDP
./build/test_peer peer.conf 1000 XDP 5
./build/test_peer peer.conf XDP
```

**Test results:**
- Results are automatically saved with test type identifier:
  - Test suite: `results/performance_test_YYYY-MM-DD_HH-MM-SS_XDP.txt`
  - Single test: `results/performance_test_YYYY-MM-DD_HH-MM-SS_1000_XDP.txt`
- Each test run creates a timestamped file with detailed metrics
- Includes response times (nanosecond precision), throughput, success rate, and test configuration
- When `--baseline-rtt` is used, shows both raw RTT and baseline-adjusted processing times
- Test type options: **XDP**, **TC**, **US** (userspace, default)
- Use `--no-file` flag to disable file output for isolated testing scenarios

### Test eBPF Programs

**XDP test program:**
```sh
# Load test XDP program
sudo ./build/loader loader.test.conf
# Edit loader.test.conf: PROGRAM_TYPE=XDP, PROG_PATH=build/test_xdp_rp.o, SECTION=test_rp_router

# Run performance tests against XDP
./build/test_peer peer.conf
```

**TC test program:**
```sh
# Load test TC program  
sudo ./build/loader loader.test.conf
# Edit loader.test.conf: PROGRAM_TYPE=TC, PROG_PATH=build/test_tc_rp.o, SECTION=test_rp_router

# Run performance tests against TC
./build/test_peer peer.conf
```

### Test Program Features

**Test programs are optimized for performance testing:**
- **Silent operation**: No printf overhead during bulk operations
- **Consistent workload**: Always perform read + write operations for reliable benchmarking
- **Edge case testing**: Tests full peer list capacity scenarios
- **Always return JOIN_ACK**: Eliminates variability from JOIN_DENIED responses
- **Realistic replacement logic**: Tests peer replacement when already exists
- **Configurable delay**: Customizable delay between requests (default: 0ms/no delay for maximum throughput)
- **Nanosecond precision**: All timing measurements use nanosecond precision for accurate analysis
- **Baseline RTT subtraction**: Built-in support for isolating processing time from network overhead

**Test vs Production behavior:**
- **Production**: Rejects duplicate peers with JOIN_DENIED
- **Test**: Always accepts and replaces peers with JOIN_ACK for consistent testing

### Isolated Performance Testing

**Multi-peer isolated testing:**
```sh
# Run isolated performance test with multiple peers in network namespaces
./isolated_performance_test.sh peer.conf 3 XDP 1000
# 3 peers, XDP test type, 1000 requests per peer

./isolated_performance_test.sh peer.conf 5 TC
# 5 peers, TC test type, default test suite

./isolated_performance_test.sh peer.conf 2 US 500
# 2 peers, userspace test type, 500 requests per peer

# With baseline RTT subtraction for processing time analysis
BASELINE_RTT=$(./get_avg_rtt.sh 2001:db8::1 100 ns | tail -1)
./isolated_performance_test.sh peer.conf 3 XDP 1000 $BASELINE_RTT
# 3 peers, XDP test type, 1000 requests per peer, with baseline RTT subtraction
```

**Features:**
- **Network isolation**: Each peer runs in its own network namespace
- **Synchronized start**: All peers start simultaneously to simulate realistic load
- **Automatic cleanup**: Network namespaces and interfaces are cleaned up automatically
- **Aggregated results**: Overall statistics across all peers
- **IPv6 forwarding**: Proper IPv6 routing configuration for namespace connectivity
- **Nanosecond precision**: All timing measurements use nanosecond precision
- **Updated argument format**: Uses new named argument interface for test programs
- **Baseline RTT support**: Optional baseline RTT subtraction for processing time isolation

### Sequence Tracking Test Programs

**Enhanced test programs with sequence tracking:**
- **`build/test_peer_seq`**: Performance test client with sequence number tracking
- **`build/test_tc_rp_seq.o`**: TC eBPF program with sequence support
- **`build/test_xdp_rp_seq.o`**: XDP eBPF program with sequence support

**Usage:**
```sh
# Build sequence tracking test programs
make test-seq

# Show help
./build/test_peer_seq --help

# Run sequence tracking test with TC
sudo ./build/loader loader.test.conf  # Load test_tc_rp_seq.o
./build/test_peer_seq --config peer.conf --test-type TC

# Run with XDP and custom parameters
sudo ./build/loader loader.test.conf  # Load test_xdp_rp_seq.o
./build/test_peer_seq --config peer.conf --test-type XDP --delay 2

# Run single test with specific number of joins
./build/test_peer_seq --config peer.conf --num-joins 1000 --test-type US --delay 1

# Run with no file output (for isolated testing)
./build/test_peer_seq --config peer.conf --test-type TC --no-file

# With baseline RTT subtraction for processing time analysis
BASELINE_RTT=$(./get_avg_rtt.sh 2001:db8::1 100 ns | tail -1)
./build/test_peer_seq --config peer.conf --test-type XDP --baseline-rtt $BASELINE_RTT
# Shows both raw RTT and baseline-adjusted processing times

# Legacy interface (still supported)
./build/test_peer_seq peer.conf TC
./build/test_peer_seq peer.conf 1000 XDP 5
```

**Sequence tracking features:**
- **Request-response matching**: Each packet has a unique sequence number
- **RTT measurement**: Precise round-trip time calculations with nanosecond precision
- **Loss detection**: Identifies missing responses
- **Detailed statistics**: Min/max/average RTT, packet loss rate, sequence gaps
- **Nanosecond timing**: All measurements use nanosecond precision for accurate performance analysis
- **Baseline RTT subtraction**: Built-in support for isolating processing time from network overhead

## Protocol Details

- **Protocol**: Custom IPv6 protocol 222
- **Messages**: JOIN, LEAVE, KEEP_ALIVE, KEEP_ALIVE_ACK, JOIN_ACK, JOIN_DENIED, LEAVE_ACK, LEAVE_FAIL
- **Port**: 222 (defined in constants.h)

## eBPF vs Userspace

- **Userspace**: Full protocol processing in userspace, easier debugging
- **XDP**: Fastest path, processes packets at driver level before kernel
- **TC**: Processes packets at TC ingress after some kernel processing

## Loader Configuration Options

The loader supports advanced configuration options for interface targeting and offload modes:

### Interface Selection
- **`OFFLOAD_INTERFACES`**: Comma-separated list of specific interfaces to attach to
  - Example: `OFFLOAD_INTERFACES=eth0` or `OFFLOAD_INTERFACES=eth0,eth1,veth0`
  - If not specified, attaches to all available interfaces (default behavior)

### XDP Offload Modes
- **`OFFLOAD_MODE`**: Controls XDP attachment mode
  - `generic`: Force generic/SKB mode (software, compatible with all interfaces)
  - `native`: Force native/driver mode (hardware-accelerated, requires driver support)
  - `HW`: Force hardware offload mode (requires SmartNIC support)
  - If not specified, tries hardware → native → generic automatically

### TC Direction
- **`TC_DIRECTION`**: Controls TC attachment point
  - `ingress`: Attach to ingress (incoming packets) - default
  - `egress`: Attach to egress (outgoing packets)

### Configuration Examples

**Hardware offload on specific physical interfaces:**
```
PROGRAM_TYPE=XDP
PROG_PATH=build/xdp_rp.o
OFFLOAD_INTERFACES=eth0,eth1
OFFLOAD_MODE=HW
```

**Generic XDP on virtual interfaces:**
```
PROGRAM_TYPE=XDP
PROG_PATH=build/xdp_rp.o
OFFLOAD_INTERFACES=veth0,veth1
OFFLOAD_MODE=generic
```

**TC on egress for specific interface:**
```
PROGRAM_TYPE=TC
PROG_PATH=build/tc_rp.o
OFFLOAD_INTERFACES=br0
TC_DIRECTION=egress
```

**NetNamespace deployment:**
```
# Physical interface with hardware offload (host namespace)
PROGRAM_TYPE=XDP
PROG_PATH=build/xdp_rp.o
OFFLOAD_INTERFACES=eth0
OFFLOAD_MODE=HW

# Virtual interface with TC (inside netns)
PROGRAM_TYPE=TC
PROG_PATH=build/tc_rp.o
OFFLOAD_INTERFACES=veth0
TC_DIRECTION=ingress
```

## Utilities

### RTT Baseline Measurement

**Baseline RTT measurement script:**
```sh
# Basic usage - measure RTT to IPv6 address using MTR
./get_avg_rtt.sh 2001:db8::1
# Returns average RTT in nanoseconds (default)

# Specify number of probe packets
./get_avg_rtt.sh 2001:db8::1 50
# Uses 50 probe packets instead of default 100

# Get results in milliseconds
./get_avg_rtt.sh 2001:db8::1 100 ms
# Returns average RTT in milliseconds

# Get results in nanoseconds (default)
./get_avg_rtt.sh 2001:db8::1 100 ns
# Returns average RTT in nanoseconds
```

**Usage for performance analysis:**
```sh
# Get baseline RTT to subtract from test results
BASELINE_RTT=$(./get_avg_rtt.sh 2001:db8::1 100 ns | tail -1)
echo "Baseline RTT: $BASELINE_RTT ns"

# Use this baseline to isolate actual processing time from network overhead
# Actual processing time = Measured RTT - Baseline RTT
```

**eBPF Management:**

**Clean up pinned eBPF maps:**
```sh
./remove_bpf_maps.sh
```

**Check active eBPF programs:**
```sh
sudo bpftool net list
sudo bpftool map list
```
