# MDCS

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

sudo ./build/rp rp.conf

sudo ./build/rpa rpa.conf

./build/peer peer.conf
```

## Performance Testing

**Build tests:**
```sh
make test
```

**Run performance tests:**
```sh
# Test peer JOIN performance
./build/test_peer peer.conf 1000

# Arguments: <config_file> <number_of_joins>
# Measures response times and throughput
```

## Protocol Details

- **Protocol**: Custom IPv6 protocol 222
- **Messages**: JOIN, LEAVE, KEEP_ALIVE, KEEP_ALIVE_ACK, JOIN_ACK, JOIN_DENIED, LEAVE_ACK, LEAVE_FAIL
- **Port**: 222 (defined in constants.h)

## eBPF vs Userspace

- **Userspace**: Full protocol processing in userspace, easier debugging
- **XDP**: Fastest path, processes packets at driver level before kernel
- **TC**: Processes packets at TC ingress after some kernel processing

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
