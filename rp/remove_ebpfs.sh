#!/bin/bash

echo "Removing eBPF programs from all interfaces..."

interfaces=$(ip link show | awk '/^[0-9]+:/ {gsub(/:/, "", $2); gsub(/@.*/, "", $2); print $2}')

for iface in $interfaces; do
    if [ "$iface" = "lo" ]; then
        continue
    fi
    
    # Remove XDP programs
    ip link set dev "$iface" xdp off 2>/dev/null && echo "XDP removed from $iface"
    
    # Remove TC programs (only if clsact exists)
    if tc qdisc show dev "$iface" | grep -q clsact; then
        tc filter del dev "$iface" ingress 2>/dev/null
        tc filter del dev "$iface" egress 2>/dev/null
        tc qdisc del dev "$iface" clsact 2>/dev/null
        echo "TC removed from $iface"
    fi
done

echo "Cleanup completed."