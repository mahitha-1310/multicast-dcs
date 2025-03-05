# mDCS Environment
Multicast Distributed Consensus System (mDCS) is mainly realized by replication points (RPs)

IMPORTANT!: mdcs folder needs to be on ~/ 

## Pre-reqs
- Tmux is the main requirement
```
sudo apt-get install tmux gawk ethtool tcpreplay
```
## Repository

```
git clone
```

## mDCS rp and environment
The process is as follows : (1) and (2) are done per test environment. And (3) is done per experiment. Finally, (4) is done to clean the entire environment.

### 1. default_config.sh
- This is a script that configures the environment variables.
- It is the first script called to be executed.
- It is sourced since the variables are available for the entire environment, not only for the childs of the shell calling prepare.sh, init.sh or clean.sh.
- Defines the environment variables:
  - RP_PATH : is the path to the rp's source code
  - CHROOT_PATH : this is the path to a "rooted" directory as in a container  
  - TMUX_SOCKET_PATH : the path to the tmux socket file
  - UNDERLAY_CONFIG_PATH : path to the underlay configuration files ( details in ./underlay-config/README.md)
  - OVERLAY_CONFIG_PATH : mDCS overlay configuration files
```
source default_config.sh
```
#### 1.1 A user can modify the default_config links (RP_PATH and OVERLAY_CONFIG_PATH) to its local directory in the file or redoing the simlinks.
- This are two examples for how it would be configured.
- If the default_config points to your needs you can skip points 1.1.1 and 1.1.2

#### 1.1.1 RP_PATH
This variable can be configure in the default_config file or after its execution. Example:
```
sudo ln -s ~/mdcs/rp $RP_PATH
```
Example for resulting executable directory:
```
ls -la $RP_PATH/
```
- Result:
  ```
  /opt/rp/build
  /opt/rp/rp
  /opt/rp/Makefile
  ```
#### 1.1.2 OVERLAY_CONFIG_PATH
Overlay configurations refer to all the extra configuration files one needs for an RP.
Example: an extension to the routing table, peer counter per interface 

This variable can be configure in the default_config file or after its execution. Example:
```
sudo ln -s $(pwd)/overlay-config $OVERLAY_CONFIG_PATH
```
Example for resulting directory:
```
ls $OVERLAY_CONFIG_PATH
```
- Result:
  ```
  overlay-config
  ```
### 2. prepare.sh
- This file prepares a chroot directory with readonly and read/writing directories from the localhost machine. It mounts and binds / to /**/**/chroot
- This file is executed per environment setup.
```
./prepare.sh
```
- Result:
    ```
    INFO: Bind-mounted 18 dirs. 0 dirs were already mounted.
    INFO: user d already exists in passwd, not adding new user
    INFO: CONFIGURATION
    INFO: Root folder in: /opt/chroot
    INFO: Forwarder folder in: /opt/rp
    INFO: Configuration directory: /opt/overlay-config
    ```
### 3. init.sh
Creates the topology and tmux sessions to it.
```
./init.sh
```
Attaches with the second trial
```
./init.sh
```
- Result:
    ```
    [net] <:p1  2:r1  3:p2
    ```
#### 3.1 init.sh usage
- To move between tmux windows press: Ctrl+b  +  Window-ID
- Example: Ctrl+b   +   0 for the root@localhost window

#### 3.2 add_routing_table.sh
- To add an overlay configuration with add_routing_table.sh (this from Window-0, root window)
```
./add_routing_table.sh
```
#### 3.2 init.sh down
- This function in the init.sh script allows to close the tmux sesions:
- It requires to be executed from the root window (window-0 - ctrl-b + 0).
```
./init.sh down
```
- Result:
    ```
    INFO: Root directory for each tmux thread: /opt/chroot
    INFO: Tmux socket: /opt/tmux
    INFO: Configuration directory: /mnt/d/source_code/mdcs-env/underlay-config
    INFO: Topology file: /mnt/d/source_code/mdcs-env/underlay-config/ip-map
    INFO: Found socket in: /opt/tmux
    INFO: Attaching to: /opt/tmux
    [exited]
    ```
### 4. clean.sh
Clean the environment: bridges and directories
```
./clean.sh
```

- Result:
    ```
    removed directory '/opt/chroot'
    INFO: RP_PATH /opt/rp
    removed '/opt/rp'
    INFO: OVERLAY_CONFIG_PATH /opt/overlay-config

    ```
<!--
This command is useful to modify all the script files to be executed by init.sh in the root file search
for i in *.sh; do echo $i; mv -- "$i" "${i%%.sh}"; done -->

## TMUX
Cheatsheet : https://tmuxcheatsheet.com/
