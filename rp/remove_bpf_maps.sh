#!/bin/bash

PEER_LIST_PATH="/sys/fs/bpf/peer_list"
RP_LIST_PATH="/sys/fs/bpf/rp_list"
IFACE_COUNTER_PATH="/sys/fs/bpf/iface_counter"
IFACE_COUNTER_RP_PATH="/sys/fs/bpf/iface_counter_rp"

if [ -e "$PEER_LIST_PATH" ]; then
    rm "$PEER_LIST_PATH"
    echo "Removed: $PEER_LIST_PATH"
else
    echo "Not found: $PEER_LIST_PATH"
fi

if [ -e "$RP_LIST_PATH" ]; then
    rm "$RP_LIST_PATH"
    echo "Removed: $RP_LIST_PATH"
else
    echo "Not found: $RP_LIST_PATH"
fi

if [ -e "$IFACE_COUNTER_PATH" ]; then
    rm "$IFACE_COUNTER_PATH"
    echo "Removed: $IFACE_COUNTER_PATH"
else
    echo "Not found: $IFACE_COUNTER_PATH"
fi

if [ -e "$IFACE_COUNTER_RP_PATH" ]; then
    rm "$IFACE_COUNTER_RP_PATH"
    echo "Removed: $IFACE_COUNTER_RP_PATH"
else
    echo "Not found: $IFACE_COUNTER_RP_PATH"
fi

echo "BPF map cleanup completed."