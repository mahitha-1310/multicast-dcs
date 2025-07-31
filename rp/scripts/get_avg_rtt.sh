#!/bin/bash

if [ $# -lt 1 ]; then
    echo "Usage: $0 <IPv6_address> [count] [output_unit]"
    echo "  IPv6_address: Target IPv6 address"
    echo "  count: Number of probe packets (default: 100)"
    echo "  output_unit: ms or ns (default: ns)"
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

echo "Measuring average RTT to $TARGET_HOST with $COUNT packets using MTR..."
echo "Output unit: $OUTPUT_UNIT"
echo ""

# Run mtr and capture output
# mtr options: -r (report mode), -c (count), -n (no DNS), -6 (IPv6)
MTR_OUTPUT=$(mtr -r -c "$COUNT" -n -6 "$TARGET_HOST" 2>&1)
MTR_EXIT_CODE=$?

if [ $MTR_EXIT_CODE -ne 0 ]; then
    echo "Error: mtr failed"
    echo "$MTR_OUTPUT"
    exit 1
fi

# Extract the average RTT from mtr output
# mtr output format: "HOST: ... Loss% Snt  Last   Avg  Best  Wrst StDev"
# We want the "Avg" column from the last hop (destination)
AVG_RTT_MS=$(echo "$MTR_OUTPUT" | grep "$TARGET_HOST" | tail -1 | awk '{print $6}')

# If target host not found in output, try to get last hop with data
if [ -z "$AVG_RTT_MS" ] || [ "$AVG_RTT_MS" = "???" ]; then
    # Get the last hop that has RTT data
    AVG_RTT_MS=$(echo "$MTR_OUTPUT" | grep -E "^\s*[0-9]+" | grep -v "???" | tail -1 | awk '{print $6}')
fi

if [ -z "$AVG_RTT_MS" ] || [ "$AVG_RTT_MS" = "???" ]; then
    echo "Error: Could not extract average RTT from mtr output"
    echo "MTR output:"
    echo "$MTR_OUTPUT"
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

# Extract packet loss from mtr output
PACKET_LOSS=$(echo "$MTR_OUTPUT" | grep "$TARGET_HOST" | tail -1 | awk '{print $3}')
if [ -z "$PACKET_LOSS" ]; then
    PACKET_LOSS=$(echo "$MTR_OUTPUT" | grep -E "^\s*[0-9]+" | grep -v "???" | tail -1 | awk '{print $3}')
fi

echo "Packet loss: ${PACKET_LOSS:-N/A}"
echo "Average RTT: $AVG_RTT_MS ms"
if [ "$OUTPUT_UNIT" = "ns" ]; then
    echo "Average RTT: $AVG_RTT_NS ns"
fi

# Show hop count for additional network insight
HOP_COUNT=$(echo "$MTR_OUTPUT" | grep -E "^\s*[0-9]+" | wc -l)
echo "Network hops: $HOP_COUNT"