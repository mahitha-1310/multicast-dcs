#!/bin/bash

sudo apt-get update -y 

sudo apt-get install vim -y 

sudo apt install clang llvm libelf-dev libpcap-dev gcc-multilib build-essential -y 

sudo apt install linux-tools-$(uname -r) -y

sudo apt install linux-headers-$(uname -r) -y

sudo apt install libbpf-dev

sudo apt install linux-tools-common linux-tools-generic -y 

sudo apt install tcpdump -y 

sudo apt install mtr -y

