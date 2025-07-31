#!/bin/bash
# Usage: ./tcpdump_monitor.sh <interface>

INTERFACE="$1"
PROTOCOL="222"

[ -z "$INTERFACE" ] && { echo "Usage: $0 <interface>"; exit 1; }

# Create results directory
mkdir -p ../results

# Generate filename with human readable timestamp
TIMESTAMP=$(date +"%Y-%m-%d_%H-%M-%S")
STATS_FILE="../results/${INTERFACE}_${TIMESTAMP}_tcpdump_count.txt"

echo "Monitoring IP protocol $PROTOCOL on $INTERFACE..."
echo "Press Ctrl+C to stop and generate stats"

# Start tcpdump, capture until interrupted
tcpdump -i "$INTERFACE" -q ip6 proto "$PROTOCOL" > /tmp/tcpdump_$$.tmp 2>&1 &
TCPDUMP_PID=$!

# Cleanup function - triggers on Ctrl+C
cleanup() {
    echo "Stopping capture..."
    kill -TERM $TCPDUMP_PID 2>/dev/null
    wait $TCPDUMP_PID 2>/dev/null
    
    # Count packets and save stats
    PACKET_COUNT=$(grep -c "IP6" /tmp/tcpdump_$$.tmp 2>/dev/null || echo "0")
    
    {
        echo "=== MDCS Protocol Statistics ==="
        echo "Timestamp: $(date)"
        echo "Interface: $INTERFACE"
        echo "Protocol: $PROTOCOL"
        echo "Total packets: $PACKET_COUNT"
    } > "$STATS_FILE"
    
    rm -f /tmp/tcpdump_$$.tmp
    echo "Statistics saved to: $STATS_FILE"
    echo "Packets captured: $PACKET_COUNT"
    exit 0
}

# Set trap for Ctrl+C termination
trap cleanup INT TERM

# Keep script running until interrupted
while kill -0 $TCPDUMP_PID 2>/dev/null; do
    sleep 1
done