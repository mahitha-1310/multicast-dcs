#!/bin/bash

NUM_PEERS=${1:-3}
TEST_MODE=${2:-"US"}  # TC, XDP, or US
NUM_REQUESTS=${3:-""}  # Optional: number of requests per peer
BASE_NET="2a01:4f9:c013:cf48"  # Use your actual network prefix
START_IP=1000000  # Conservative approach: Use 1 million+ to avoid conflicts
                  # IPv6 /64 subnet has 18 quintillion addresses, so this is very safe

# Validate test mode
case "$TEST_MODE" in
    "TC"|"XDP"|"US")
        echo "Using test mode: $TEST_MODE"
        ;;
    *)
        echo "Error: Invalid test mode '$TEST_MODE'. Use TC, XDP, or US"
        exit 1
        ;;
esac

# Build test peer command arguments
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
}

trap cleanup EXIT

echo "Creating $NUM_PEERS peer namespaces..."

for i in $(seq 1 $NUM_PEERS); do
    echo "Setting up peer$i..."
    
    # Create namespace
    sudo ip netns add peer$i
    
    # Create veth pair
    sudo ip link add veth$i type veth peer name veth$i-peer
    
    # Move peer end to namespace
    sudo ip link set veth$i-peer netns peer$i
    
    # Use separate /127 networks for each veth pair
    sudo ip link set veth$i up
    sudo ip -6 addr add ${BASE_NET}::$(($START_IP + $i))/127 dev veth$i
    
    # Configure namespace side
    sudo ip netns exec peer$i ip link set lo up
    sudo ip netns exec peer$i ip link set veth$i-peer up
    sudo ip netns exec peer$i ip -6 addr add ${BASE_NET}::$(($START_IP + $i + 1))/127 dev veth$i-peer
    sudo ip netns exec peer$i ip -6 route add default via ${BASE_NET}::$(($START_IP + $i))
    
    echo "Peer$i: ${BASE_NET}::$(($START_IP + $i + 1))"
done

# Add routes on host for each peer network
for i in $(seq 1 $NUM_PEERS); do
    sudo ip -6 route add ${BASE_NET}::$(($START_IP + $i + 1))/128 dev veth$i
done

echo "Starting peer instances..."
for i in $(seq 1 $NUM_PEERS); do
    sudo ip netns exec peer$i ./test_peer $TEST_MODE &
done

wait