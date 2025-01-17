#!/bin/bash
## This is used to delete and load the routing tables
tmux send-keys -t r1 "rm /sys/fs/bpf/r1a/name_table" C-m;
tmux send-keys -t r1 "rm /sys/fs/bpf/r1a/sched_param" C-m;
tmux send-keys -t r1 "rm /sys/fs/bpf/r1b/name_table" C-m;
tmux send-keys -t r1 "rm /sys/fs/bpf/r1b/sched_param" C-m;
tmux send-keys -t r1 "ip link set dev r1b xdpgeneric off" C-m;
tmux send-keys -t r1 "ip link set dev r1b xdp off" C-m;


echo adding routing tables on r1
tmux send-keys -t r1 "$FORWARDER_PATH/loader/upload_table $OVERLAY_CONFIG_PATH/config_r1.txt" C-m;
tmux send-keys -t r1 "$FORWARDER_PATH/loader/loader $OVERLAY_CONFIG_PATH/config_r1.txt" C-m;