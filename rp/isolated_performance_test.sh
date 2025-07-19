#!/bin/bash

# Usage: ./isolated_performance_test.sh <config_file> [num_peers] [test_mode] [num_requests] [baseline_rtt_ns]
# 
# Arguments:
#   config_file:     Configuration file (required)
#   num_peers:       Number of peer namespaces (default: 3)
#   test_mode:       Test type: XDP, TC, or US (default: US)
#   num_requests:    Number of requests per peer (default: test suite)
#   baseline_rtt_ns: Baseline RTT in nanoseconds to subtract from measurements (optional)
#
# Examples:
#   ./isolated_performance_test.sh peer.conf 3 XDP 1000
#   ./isolated_performance_test.sh peer.conf 5 TC
#   ./isolated_performance_test.sh peer.conf 3 XDP 1000 250000000  # with 250ms baseline RTT
CONFIG_FILE=${1:-"peer.conf"}
NUM_PEERS=${2:-3}
TEST_MODE=${3:-"US"} 
NUM_REQUESTS=${4:-""}  # Optional: number of requests per peer
BASELINE_RTT_NS=${5:-""}  # Optional: baseline RTT in nanoseconds
BASE_NET="2a01:4f9:c013:cf48"  # Use your actual network prefix: For my certain use case !
START_IP=1000  # Use simpler numbers to avoid conflicts with existing ::1
                  # IPv6 /64 subnet has 18 quintillion addresses, so this is very safe

# Read RP address from config file
if [ ! -f "$CONFIG_FILE" ]; then
    echo "Error: Config file '$CONFIG_FILE' not found"
    exit 1
fi

RP_ADDRESS=$(grep "^RP_ADDRESS" "$CONFIG_FILE" | cut -d'=' -f2 | tr -d ' ')
if [ -z "$RP_ADDRESS" ]; then
    echo "Error: RP_ADDRESS not found in config file '$CONFIG_FILE'"
    exit 1
fi

echo "Using config file: $CONFIG_FILE"
echo "RP Address: $RP_ADDRESS"

case "$TEST_MODE" in
    "TC"|"XDP"|"US")
        echo "Using test mode: $TEST_MODE"
        ;;
    *)
        echo "Error: Invalid test mode '$TEST_MODE'. Use TC, XDP, or US"
        exit 1
        ;;
esac


if [ -n "$NUM_REQUESTS" ]; then
    if [[ ! "$NUM_REQUESTS" =~ ^[0-9]+$ ]] || [ "$NUM_REQUESTS" -le 0 ]; then
        echo "Error: NUM_REQUESTS must be a positive integer, got: '$NUM_REQUESTS'"
        exit 1
    fi
    PEER_ARGS="--config $CONFIG_FILE --num-joins $NUM_REQUESTS --test-type $TEST_MODE --no-file"
    echo "Each peer will send $NUM_REQUESTS requests"
else
    PEER_ARGS="--config $CONFIG_FILE --test-type $TEST_MODE --no-file"
    echo "Using default test suite"
fi

# Add baseline RTT argument if provided
if [ -n "$BASELINE_RTT_NS" ]; then
    if [[ ! "$BASELINE_RTT_NS" =~ ^[0-9]+$ ]] || [ "$BASELINE_RTT_NS" -le 0 ]; then
        echo "Error: BASELINE_RTT_NS must be a positive integer (nanoseconds), got: '$BASELINE_RTT_NS'"
        exit 1
    fi
    PEER_ARGS="$PEER_ARGS --baseline-rtt $BASELINE_RTT_NS"
    echo "Using baseline RTT: $BASELINE_RTT_NS ns"
fi

cleanup() {
    echo "Cleaning up..."
    for i in $(seq 1 $NUM_PEERS); do
        sudo ip netns del peer$i 2>/dev/null || true
        sudo ip link del veth$i 2>/dev/null || true
        # Remove host routes to namespace
        sudo ip -6 route del ${BASE_NET}::$(($START_IP + $i + 1))/128 2>/dev/null || true
        
        # Remove iptables rules for this veth pair
        sudo ip6tables -D FORWARD -i veth$i -j ACCEPT 2>/dev/null || true
        sudo ip6tables -D FORWARD -o veth$i -j ACCEPT 2>/dev/null || true
    done
    
    # Remove general forwarding rule (only if we added it)
    sudo ip6tables -D FORWARD -p all -j ACCEPT 2>/dev/null || true
}

trap cleanup EXIT

echo "Creating $NUM_PEERS peer namespaces..."

for i in $(seq 1 $NUM_PEERS); do
    echo "Setting up peer$i..."
    
    sudo ip netns add peer$i
    
    sudo ip link add veth$i type veth peer name veth$i-peer
    
    sudo ip link set veth$i-peer netns peer$i
    
    sudo ip link set veth$i up
    sudo ip -6 addr add ${BASE_NET}::$(($START_IP + $i))/127 dev veth$i
    
    sudo ip netns exec peer$i ip link set lo up
    sudo ip netns exec peer$i ip link set veth$i-peer up
    sudo ip netns exec peer$i ip -6 addr add ${BASE_NET}::$(($START_IP + $i + 1))/127 dev veth$i-peer
    
    # Enable IPv6 forwarding WITHIN the namespace (crucial for IPv6)
    sudo ip netns exec peer$i sysctl -w net.ipv6.conf.all.forwarding=1 > /dev/null
    
    # Configure additional IPv6 settings within namespace
    sudo ip netns exec peer$i sysctl -w net.ipv6.conf.all.accept_redirects=1 > /dev/null 2>&1 || true
    sudo ip netns exec peer$i sysctl -w net.ipv6.conf.all.accept_ra=1 > /dev/null 2>&1 || true
    sudo ip netns exec peer$i sysctl -w net.ipv6.conf.veth$i-peer.accept_redirects=1 > /dev/null 2>&1 || true
    
    sudo ip netns exec peer$i ip -6 route add default via ${BASE_NET}::$(($START_IP + $i))
    
    echo "Peer$i: ${BASE_NET}::$(($START_IP + $i + 1))"
done

# Enable comprehensive IPv6 forwarding on host
echo "Enabling comprehensive IPv6 forwarding..."
sudo sysctl -w net.ipv6.conf.all.forwarding=1 > /dev/null
sudo sysctl -w net.ipv6.conf.default.forwarding=1 > /dev/null

# Enable forwarding specifically on physical interface
sudo sysctl -w net.ipv6.conf.eth0.forwarding=1 > /dev/null

# Add routes on host for each peer network and configure iptables
for i in $(seq 1 $NUM_PEERS); do
    sudo ip -6 route add ${BASE_NET}::$(($START_IP + $i + 1))/128 dev veth$i
    # Enable forwarding on each veth interface
    sudo sysctl -w net.ipv6.conf.veth$i.forwarding=1 > /dev/null 2>&1 || true
    
    # Add iptables rules to allow forwarding for this veth pair
    sudo ip6tables -A FORWARD -i veth$i -j ACCEPT 2>/dev/null || true
    sudo ip6tables -A FORWARD -o veth$i -j ACCEPT 2>/dev/null || true
done

# Add general IPv6 forwarding rules
echo "Configuring IPv6 iptables for forwarding..."
sudo ip6tables -A FORWARD -p all -j ACCEPT 2>/dev/null || true

# Disable IPv6 source validation (uRPF) which can block packets from virtual addresses
echo "Disabling IPv6 source validation..."
sudo sysctl -w net.ipv6.conf.all.accept_redirects=1 > /dev/null 2>&1 || true
sudo sysctl -w net.ipv6.conf.default.accept_redirects=1 > /dev/null 2>&1 || true

# Enable IPv6 neighbor discovery
sudo sysctl -w net.ipv6.conf.all.accept_ra=1 > /dev/null 2>&1 || true
sudo sysctl -w net.ipv6.conf.default.accept_ra=1 > /dev/null 2>&1 || true

echo "Network configuration completed."
echo "IPv6 forwarding status: $(cat /proc/sys/net/ipv6/conf/all/forwarding)"
echo "Active IPv6 routes:"
sudo ip -6 route show | grep "${BASE_NET}" | head -3

# Create synchronization mechanism
SYNC_PIPE="/tmp/peer_sync_$$"
mkfifo "$SYNC_PIPE"

# Create results directory for this test run
TEST_TIMESTAMP=$(date +%Y-%m-%d_%H-%M-%S)
RESULTS_DIR="results/isolated_test_${TEST_MODE}_${TEST_TIMESTAMP}"
mkdir -p "$RESULTS_DIR"

echo "Starting peer instances..."
for i in $(seq 1 $NUM_PEERS); do
    sudo ip netns exec peer$i bash -c "
        # Wait for sync signal
        read sync < $SYNC_PIPE
        # Start test immediately after signal
        build/test_peer $PEER_ARGS > $RESULTS_DIR/peer$i.log 2>&1
    " &
done

# Wait a moment for all peers to be ready
sleep 2

echo "Synchronizing peer start..."
# Send simultaneous start signal to all peers
for i in $(seq 1 $NUM_PEERS); do
    echo "GO" > "$SYNC_PIPE"
done

wait

# Cleanup sync pipe
rm -f "$SYNC_PIPE"

echo "Test completed. Results in $RESULTS_DIR/"
echo "=== SUMMARY ==="
for i in $(seq 1 $NUM_PEERS); do
    echo "--- Peer $i ---"
    if [ -f "$RESULTS_DIR/peer$i.log" ]; then
        # Extract key metrics from log (now expecting nanosecond format)
        grep -E "(Success rate|Mean response time|Min response time|Max response time)" "$RESULTS_DIR/peer$i.log" | head -4
    else
        echo "No results file found"
    fi
done

# Calculate overall statistics
echo "=== OVERALL STATISTICS ==="
echo "Collecting response times from all peers..."

# Create temporary file for response times
TEMP_FILE="/tmp/all_response_times_$$"
> "$TEMP_FILE"

for i in $(seq 1 $NUM_PEERS); do
    if [ -f "$RESULTS_DIR/peer$i.log" ]; then
        # Extract success rate
        SUCCESS_RATE=$(grep "Success rate" "$RESULTS_DIR/peer$i.log" | awk '{print $3}' | sed 's/%//')
        if [ -n "$SUCCESS_RATE" ]; then
            echo "Peer $i success rate: $SUCCESS_RATE%"
        fi
        
        # Extract mean response time (now in nanoseconds)
        MEAN_TIME_NS=$(grep "Mean response time" "$RESULTS_DIR/peer$i.log" | awk '{print $4}' | tr -d ' ')
        if [ -n "$MEAN_TIME_NS" ] && [[ "$MEAN_TIME_NS" =~ ^[0-9]+$ ]]; then
            echo "$MEAN_TIME_NS" >> "$TEMP_FILE"
        fi
    fi
done

# Calculate mean of all peer averages
if [ -s "$TEMP_FILE" ]; then
    OVERALL_MEAN_NS=$(awk '{sum+=$1; count++} END {if(count>0) print sum/count; else print 0}' "$TEMP_FILE")
    echo "Overall mean response time across all peers: $OVERALL_MEAN_NS ns"
    
    # Calculate min and max
    MIN_TIME_NS=$(sort -n "$TEMP_FILE" | head -1)
    MAX_TIME_NS=$(sort -n "$TEMP_FILE" | tail -1)
    echo "Fastest peer average: $MIN_TIME_NS ns"
    echo "Slowest peer average: $MAX_TIME_NS ns"
fi

# Cleanup
rm -f "$TEMP_FILE"

echo "Detailed results saved in: $RESULTS_DIR/"