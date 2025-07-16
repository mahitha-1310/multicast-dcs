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
uname -r

# Verify eBPF support
zgrep CONFIG_BPF /proc/config.gz | grep -v "^#"

# Check if bpf syscall is available
ls /sys/kernel/debug/tracing/available_filter_functions | grep bpf
```

## Dependencies

### libbpf
The Makefile automatically installs libbpf, but you can install manually:

```sh
git clone --branch v1.5.0 https://github.com/libbpf/libbpf.git
cd libbpf/src
make
sudo make install
```

Verify installation:
```sh
ls /usr/lib64/libbpf.*
ls /usr/include/bpf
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

**Single test with specific number:**
```sh
./build/test_peer peer.conf 1000 XDP
# Tests with 1000 JOIN messages against XDP program

./build/test_peer peer.conf 1000 XDP 5
# Tests with 1000 JOIN messages against XDP program with 5ms delay between requests

./build/test_peer peer.conf 1000 XDP 0
# Tests with 1000 JOIN messages against XDP program with no delay (maximum throughput)
```

**Automatic test suite (recommended):**
```sh
./build/test_peer peer.conf
# Runs comprehensive test suite with:
# - 10 JOIN messages
# - 100 JOIN messages  
# - 1,000 JOIN messages
# - 10,000 JOIN messages
# - 100,000 JOIN messages
# - 1,000,000 JOIN messages
# Default test type: US (userspace)

./build/test_peer peer.conf "" XDP
# Run full test suite against XDP program
```

**Test results:**
- Results are automatically saved with test type identifier:
  - Test suite: `results/performance_test_YYYY-MM-DD_HH-MM-SS_XDP.txt`
  - Single test: `results/performance_test_YYYY-MM-DD_HH-MM-SS_1000_XDP.txt`
- Each test run creates a timestamped file with detailed metrics
- Includes response times, throughput, success rate, and test configuration
- Test type options: **XDP**, **TC**, **US** (userspace, default)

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

**Test vs Production behavior:**
- **Production**: Rejects duplicate peers with JOIN_DENIED
- **Test**: Always accepts and replaces peers with JOIN_ACK for consistent testing

### Sequence Tracking Test Programs

**Enhanced test programs with sequence tracking:**
- **`build/test_peer_seq`**: Performance test client with sequence number tracking
- **`build/test_tc_rp_seq.o`**: TC eBPF program with sequence support
- **`build/test_xdp_rp_seq.o`**: XDP eBPF program with sequence support

**Usage:**
```sh
# Build sequence tracking test programs
make test-seq

# Run sequence tracking test with TC
sudo ./build/loader loader.test.conf  # Load test_tc_rp_seq.o
./build/test_peer_seq peer.conf TC

# Run with XDP
sudo ./build/loader loader.test.conf  # Load test_xdp_rp_seq.o
./build/test_peer_seq peer.conf XDP

# Run with userspace
./build/test_peer_seq peer.conf US
```

**Sequence tracking features:**
- **Request-response matching**: Each packet has a unique sequence number
- **RTT measurement**: Precise round-trip time calculations
- **Loss detection**: Identifies missing responses
- **Detailed statistics**: Min/max/average RTT, packet loss rate, sequence gaps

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

**Clean up pinned eBPF maps:**
```sh
./remove_bpf_maps.sh
```

**Check active eBPF programs:**
```sh
sudo bpftool net list
sudo bpftool map list
```
