#!/bin/bash
# This configures the interfaces on the RP to not offload XDP to a NIC
tmux send-keys -t r1 "ip link set dev r1mdcsb xdpgeneric off" C-m;
tmux send-keys -t r1 "ip link set dev r1mdcsb xdp off" C-m;

## This is used to delete and load the routing tables
# tmux send-keys -t r1 "rm /sys/fs/bpf/r1mdcsa/name_table" C-m;
# tmux send-keys -t r1 "rm /sys/fs/bpf/r1mdcsb/name_table" C-m;

#echo adding routing tables on r1
#tmux send-keys -t r1 "$RP_PATH/loader/upload_table $OVERLAY_CONFIG_PATH/config_r1.txt" C-m;
#tmux send-keys -t r1 "$RP_PATH/loader/loader $OVERLAY_CONFIG_PATH/config_r1.txt" C-m;