#!/bin/bash

# Script to measure average RTT to a host using ping6
# Usage: ./get_avg_rtt.sh <IPv6_address> [count] [output_unit]
# output_unit: ms (milliseconds) or ns (nanoseconds), default: ns

if [ $# -lt 1 ]; then
    echo "Usage: $0 <IPv6_address> [count] [output_unit]"
    echo "  IPv6_address: Target IPv6 address"
    echo "  count: Number of ping packets (default: 100)"
    echo "  output_unit: ms or ns (default: ms)"
    echo ""
    echo "Examples:"
    echo "  $0 2001:db8::1"
    echo "  $0 2001:db8::1 50"
    echo "  $0 2001:db8::1 100 ns"
    exit 1
fi

TARGET_HOST="$1"
COUNT="${2:-100}"
OUTPUT_UNIT="${3:-ns}"

# Validate output unit
if [ "$OUTPUT_UNIT" != "ms" ] && [ "$OUTPUT_UNIT" != "ns" ]; then
    echo "Error: output_unit must be 'ms' or 'ns'"
    exit 1
fi

# Validate count is a positive integer
if ! [[ "$COUNT" =~ ^[0-9]+$ ]] || [ "$COUNT" -le 0 ]; then
    echo "Error: count must be a positive integer"
    exit 1
fi

echo "Measuring average RTT to $TARGET_HOST with $COUNT packets..."
echo "Output unit: $OUTPUT_UNIT"
echo ""

# Run ping6 and capture output
PING_OUTPUT=$(ping6 -c "$COUNT" "$TARGET_HOST" 2>&1)
PING_EXIT_CODE=$?

if [ $PING_EXIT_CODE -ne 0 ]; then
    echo "Error: ping6 failed"
    echo "$PING_OUTPUT"
    exit 1
fi

# Extract the average RTT from ping6 output
# ping6 output format: "rtt min/avg/max/mdev = 1.234/5.678/9.012/1.345 ms"
AVG_RTT_MS=$(echo "$PING_OUTPUT" | grep "rtt min/avg/max/mdev" | awk -F'/' '{print $5}' | awk '{print $1}')

if [ -z "$AVG_RTT_MS" ]; then
    echo "Error: Could not extract average RTT from ping output"
    echo "Ping output:"
    echo "$PING_OUTPUT"
    exit 1
fi

# Convert to requested unit
if [ "$OUTPUT_UNIT" = "ns" ]; then
    # Convert milliseconds to nanoseconds (multiply by 1,000,000)
    AVG_RTT_NS=$(echo "$AVG_RTT_MS * 1000000" | bc -l)
    # Round to nearest integer
    AVG_RTT_NS=$(printf "%.0f" "$AVG_RTT_NS")
    echo "Average RTT: $AVG_RTT_NS ns"
    echo "$AVG_RTT_NS"
else
    echo "Average RTT: $AVG_RTT_MS ms"
    echo "$AVG_RTT_MS"
fi

# Show summary statistics
echo ""
echo "=== Summary ==="
echo "Target: $TARGET_HOST"
echo "Packets sent: $COUNT"
PACKETS_RECEIVED=$(echo "$PING_OUTPUT" | grep "packets transmitted" | awk '{print $4}')
PACKET_LOSS=$(echo "$PING_OUTPUT" | grep "packet loss" | awk '{print $6}')
echo "Packets received: $PACKETS_RECEIVED"
echo "Packet loss: $PACKET_LOSS"
echo "Average RTT: $AVG_RTT_MS ms"
if [ "$OUTPUT_UNIT" = "ns" ]; then
    echo "Average RTT: $AVG_RTT_NS ns"
fi