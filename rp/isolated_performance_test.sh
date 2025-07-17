#!/bin/bash

CONFIG_FILE=${1:-"peer.conf"}
NUM_PEERS=${2:-3}
TEST_MODE=${3:-"US"} 
NUM_REQUESTS=${4:-""}  # Optional: number of requests per peer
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
    PEER_ARGS="$NUM_REQUESTS $TEST_MODE"
    echo "Each peer will send $NUM_REQUESTS requests"
else
    PEER_ARGS="$TEST_MODE"
    echo "Using default test suite"
fi

cleanup() {
    echo "Cleaning up..."
    for i in $(seq 1 $NUM_PEERS); do
        sudo ip netns del peer$i 2>/dev/null || true
        sudo ip link del veth$i 2>/dev/null || true
    done
    # Remove the route to physical interface
    sudo ip -6 route del ${BASE_NET}::$(($START_IP))/120 dev eth0 2>/dev/null || true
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
    
    sudo ip netns exec peer$i ip -6 route add default via ${BASE_NET}::$(($START_IP + $i))
    
    # Add specific route to RP address through the host
    echo "Adding route to RP $RP_ADDRESS via ${BASE_NET}::$(($START_IP + $i)) in peer$i"
    sudo ip netns exec peer$i ip -6 route add $RP_ADDRESS/128 via ${BASE_NET}::$(($START_IP + $i)) || echo "Failed to add route in peer$i"
    
    # Test connectivity from namespace
    echo "Testing connectivity from peer$i to RP..."
    sudo ip netns exec peer$i ping6 -c 1 -W 2 $RP_ADDRESS > /dev/null 2>&1 && echo "✓ Connectivity OK" || echo "✗ No connectivity"
    
    echo "Peer$i: ${BASE_NET}::$(($START_IP + $i + 1))"
done

# Enable IPv6 forwarding on host to route packets from namespaces
sudo sysctl -w net.ipv6.conf.all.forwarding=1 > /dev/null

# Add routes on host for each peer network
for i in $(seq 1 $NUM_PEERS); do
    sudo ip -6 route add ${BASE_NET}::$(($START_IP + $i + 1))/128 dev veth$i
done

# Add route to connect virtual network to physical network
# This allows namespace traffic to reach the physical network (and internet)
echo "Connecting virtual network to physical interface..."
sudo ip -6 route add ${BASE_NET}::$(($START_IP))/120 dev eth0 || echo "Route may already exist"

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
        build/test_peer $CONFIG_FILE $PEER_ARGS > $RESULTS_DIR/peer$i.log 2>&1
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
        # Extract key metrics from log
        grep -E "(Success rate|Average response time|Min response time|Max response time)" "$RESULTS_DIR/peer$i.log" | head -4
    else
        echo "No results file found"
    fi
done

# Calculate overall statistics
echo "=== OVERALL STATISTICS ==="
echo "Collecting response times from all peers..."

# Create temporary file for all response times
TEMP_FILE="/tmp/all_response_times_$$"
> "$TEMP_FILE"

for i in $(seq 1 $NUM_PEERS); do
    if [ -f "$RESULTS_DIR/peer$i.log" ]; then
        # Extract success rate
        SUCCESS_RATE=$(grep "Success rate" "$RESULTS_DIR/peer$i.log" | awk '{print $3}' | sed 's/%//')
        if [ -n "$SUCCESS_RATE" ]; then
            echo "Peer $i success rate: $SUCCESS_RATE%"
        fi
        
        # Extract average response time
        AVG_TIME=$(grep "Average response time" "$RESULTS_DIR/peer$i.log" | awk '{print $4}')
        if [ -n "$AVG_TIME" ]; then
            echo "$AVG_TIME" >> "$TEMP_FILE"
        fi
    fi
done

# Calculate mean of all peer averages
if [ -s "$TEMP_FILE" ]; then
    OVERALL_MEAN=$(awk '{sum+=$1; count++} END {if(count>0) print sum/count; else print 0}' "$TEMP_FILE")
    echo "Overall mean response time across all peers: $OVERALL_MEAN ms"
    
    # Calculate min and max
    MIN_TIME=$(sort -n "$TEMP_FILE" | head -1)
    MAX_TIME=$(sort -n "$TEMP_FILE" | tail -1)
    echo "Fastest peer average: $MIN_TIME ms"
    echo "Slowest peer average: $MAX_TIME ms"
fi

# Cleanup
rm -f "$TEMP_FILE"

echo "Detailed results saved in: $RESULTS_DIR/"