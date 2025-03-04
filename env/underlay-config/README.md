# Underlay Configuration
These is a directory which contains underlay configuration files ( ipv6 network configuration)
## init.sh file loads all its configuration
- First, init.sh script takes for each defined role/network function ($nf) a file called $nf-root (e.g. rp1 network function/role ) and executes line by line in the remote tmux process.
- $nf-root file is not a script and do not require an extension
###  Example:
#### rp1-root :
Enables ipv6 forwarding in the remote tmux kernel
```
sudo sysctl net.ipv6.conf.all.forwarding=1
```
Adds a route
```
ip -6 route add 2000::1/32 via 2000::1
```
Adds a default gateway
```
ip -6 route add default via 2000::1
```
## ip-map file (no extension)
This file contains the topology definition in the format explained in its header  

### Example
```
# Role/Network_Function	Interface	IP	Prefix
clt     rp1    2000::2       32
```
## other file (no extension)
- Currently it is not used. However, it is able to define bulk commands by tmux session name.
- Contains localhost configuration.
- Configures firewalls, forwarding tables and iptables.

### Example
```
## commands to run in network namespace as root
# nf    cmd
c sar	ip6tables -A INPUT -m state --state RELATED,ESTABLISHED -j ACCEPT
```
