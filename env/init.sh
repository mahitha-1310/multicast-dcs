#!/bin/sh
#
# This file is part of mDCS.
#
# Copyright (C) 2025 
#
# This file is distributed WITHOUT ANY WARRANTY. See the file
# `license' for details on this and other legal matters.
#
# This script starts the testing environment helped by:
#				asroot (default command):
#							 (1) loads virtual bridges in the localhost from the topology configuration file (e.g. ip-map)
#							 (2) configures links between virtual interfaces from the configuration file (e.g. ip-map)
#							 (3) attaches a chroot directory to each network function (vhost)
#							 (4) forks tmux sessions to each network function/role
#							 (5) establishes tmux connections to each network function
#							 (6) loads general configurations regarding firewalls and iptables from file: other
#							 (7) loads specific configurations from files sufixed with **-root (e.g. ip routes in sar1-root to sar1 session)
#				down:
#							(8) closes tmux sessions, deletes tmux socket, deletes network functions, and deletes bridges
#				tcmd:
#							(9) send keys to a tmux session
#				error:
#							(10) prints an error and exits the script
#printer
error(){
	echo $@
	exit
}
# Function for killing tmux sessions
# deletes the virtual interfaces and then the bridges
# takes the network function definitions from the topology configuration file (e.g. ip-map)
down(){
	echo INFO: Going down with file : $ipmap
	#kills all the network functions
	for nf in $(awk '/^[a-zA-Z]/{print $1}' "$ipmap" | sort |uniq)
	do
		export nf
		(
			for x in TERM TERM TERM TERM KILL
			do
				ip netns pids $nf 2>/dev/null |
					while read line
					do
						echo kill -"$x" $line
						kill -"$x" $line 2>&1 | grep -v 'No such process'
					done
				sleep 0.1
			done
			ip netns del $nf 2>&1 | grep -v 'INFO: Namespace file .*: '
			sleep 0.5
			ip link| awk '{print $2}' | grep '^'"$nf"'-[a-z]*@'|sed 's/@.*//' | sort | uniq |
				while read line
				do
					echo "INFO: Removing interface: $line"
					ip link del dev "$line"
				done
		) &
	done
	echo INFO: giving time to die...
	wait
	ip netns |
	while read line
	do
		echo WARNING: existing namespace $line
	done
	pgrep -a rp |
	while read line
	do
		echo WARNING: mDCS still running: $line
	done
}
#Key sender for tmux sessions
tcmd(){
		tmux -S $socket send-keys -t net:$nf "$*
"
}
#Main function to create the underlay network
asroot(){
	# This cleans any remaining configured virtual interfaces
	down
	echo '0:0:0:0:0:0:0:1       localhost' > "$chroot/etc/hosts"
	echo INFO 'Preparing bridges'
	for bridge in $(awk '/^[a-zA-Z]/{print $2}' "$ipmap" | sort |uniq)
	do
		ip -6 link add name br-$bridge type bridge 2>&1 |grep -v 'RTNETLINK answers: File exists'
		ip -6 link show
		echo INFO: setting up br-$bridge
		ip -6 link set br-$bridge up
		#echo 8 > /sys/class/net/br-$bridge/bridge/group_fwd_mask
		#sysctl "net.ipv4.conf.br-$bridge.rp_filter=0" > /dev/null
		echo INFO: enabling forwarding br-$bridge
		sysctl -w net.ipv6.conf.all.forwarding=1
		#This will be set when working on host machine
		#ethtool -K br-$bridge tx-checksum-sctp off tso off ufo off gro off gso off tx off
		ip6tables -A FORWARD -i br-$bridge -o br-$bridge -j ACCEPT
		#ip6tables --list
	done

	echo INFO: 'Preparing host'
	#sysctl kernel.core_pattern=/tmp/core.%e.%h.%p.%t
	echo INFO: Tmux session for $socket net and root
	tmux -S $socket new-session -d -s net -n "root"
	echo INFO: Permission for $socket root:$nsgroup
	chown root:$nsgroup $socket

	[ x"$nffilter" = x"" ] ||
		echo only effecting NFs specified by following regular expression: "$nffilter"
	#Builds all the network functions defined in the topology configuration file
	for nf in $(grep -E "$nffilter" "$ipmap" | awk '/^[a-zA-Z]/{print $1}' | sort |uniq)
	do
		echo Starting network function "$nf"
		export nf
		if echo "$nf" | grep '^host' >/dev/null
		then
			echo -n "$nf added "
		else
			ip -6 netns add $nf || error nf $nf namespace couldnt be added
			#ip -6 netns exec $nf ip link set lo up #Todo : DGu this is a bug I need to read about in XDP
			#Todo: dhcp6 on each segment
			#ip netns exec $nf service dhcp6d start || error dhcp #Todo: DGu for now using ICMPv6 and NDP
			echo -n "netns $nf added "
		fi
		# starts a new-window with this default variables and configuration
		tmux -S $socket new-window -c $rpdir -t net -n $nf "
			export nsuser=$nsuser
			export chroot="$chroot"
			export nf=$nf
			if echo $nf | grep '^host' >/dev/null
			then
				export debian_chroot=""
				exec bash
			else
				exec ip netns exec $nf bash
				export debian_chroot=$nf
			fi
		"
		#This validates a host configuration such as: initial commands to the local bash
		if echo $nf | grep '^host' >/dev/null
		then
			true
		else
			tcmd "while bash; do echo shell got killed. restarting. press ctrl-c to get out.; done; echo you escaped. press ctrl-d to dismantle more shells."
		fi
		#This loop runs for each subnet in the topology
		for network in $(awk "/^$nf\s/"'{print $2}' "$ipmap" | sort | uniq)
		do
			echo STARTING with "$network" on NF "$nf"
			export network
			awk "/^$nf\s+$network/"'{
				print $3
			}' "$ipmap" | while read line
			do
				eval "export ${nf}_${network}_ip=$line"
				tcmd "export ${nf}_${network}_ip=$line"
			done
			if echo "$nf" | grep '^host' >/dev/null
			then
				echo INFO: localhost configuration
				awk "/^$nf\s+$network/"'{
					system("ip a a "$3"/"$4" dev br-"$2" 2>&1 | grep -v \"RTNETLINK answers: File exists\"")
				}' "$ipmap"
			else
				echo link "$nf-$network" peer "$network" and netns "$nf"
				ip -6 link add $nf-$network type veth peer name $network netns $nf || error $nf-$network veth peer couldnt be added
				ip -o link
				# This was commented for further layer 4 utilization
				#ethtool -K $nf-$network tx-checksum-sctp off tso off ufo off gro off gso off tx off rx off
				#sysctl "net.ipv4.conf.$nf-$network.rp_filter=0" >/dev/null
				#ip -6 netns exec $nf ethtool -K $network tx-checksum-sctp off
				#ip -6 netns exec $nf ethtool -K $network tso off ufo off gro off gso off tx off rx off
				ip netns exec $nf ip link set $network up
				ip link set $nf-$network up
				ip link set $nf-$network master br-$network #todo: dns and zones in config tools
				#XDP is moved to the root file
				#other is for other routes, firewall and iptables in the localhost
				#this is thought for further names (if ever)
				awk "/^$nf\s.*$network/"'{
					dns=$3
					if(dns ~ /^[0-9]/) print
					else{
						#cmd="'$rpdir/tools/dns2ip' '$cfgdir/mdcs.zone' "$0
						#cmd | getline
						#close(cmd)
						print
						system("echo "$3"	"dns" >> '$chroot/etc/hosts'")
					}
				}' $ipmap |
				awk '{
					system("ip -6 netns exec $nf ip a a "$3"/"$4" dev "$2)
					}'
			fi
			cd $p
			echo -n "$network "
		done
		#Other is thought for specific localhost routes e.g. from specific br-sar**
		#for now the file only exists and it is empty
		#firewalls and iptables from the localhost
		(
			awk "/^r[	 ]+$nf\s/"'{print "ip route add "$3" via "$4}' "$cfgdir/other"
			sed -nr "s/^c\s+$nf\s//p" "$cfgdir/other"
		) | while read line
		do
			if echo "$nf" | grep '^host' >/dev/null
			then
				tcmd "$line"
			else
				tcmd "ip netns exec $nf $line"
			fi
		done
		tcmd ip a
		#Specific commands for certain NFs e.g. fwd, sar1, sar2
		#ip route will be added to sarXX-root for example
		if [ -f "$cfgdir/$nf-root" ]
		then
			echo INFO: adding $cfgdir/$nf-root
			tcmd "echo INFO: Executing **-root file"
			while read line; do
				echo INFO: sending: $line
				# this command sends as a command line by line
				tmux -S $socket send-keys -t net:$nf "$line" Enter
				# it is required to sleep after sending each command due to local latency (from localhost to virtual remote role/network function)
				sleep 0.5
			done < $cfgdir/$nf-root # This is source file from where commands are sent
			tcmd "echo INFO: Done **-root file"
		fi
		if [ -d "$cfgdir" ]
		then
			#This commands are sent as the first commands to be executed in each tmux session
			tcmd cd $rpdir/
			#The following commands are send through ssh to tmux and executed as sudoers
			#ulimit sets user limits for opening and setting data segments
			tcmd ulimit -c unlimited # in vms worked out as ulimit -l unlimited
			#mounts bpf file system
			tcmd mount -t bpf bpf /sys/fs/bpf/
			#debuger for bpf
			tcmd mount -t debugfs debugfs /sys/kernel/debug
			tcmd sleep 5 # This gives time to finish sending the tmux commands to each interface
		fi
		echo
	done
}
# THE SCRIPT STARTS HERE !!!!!!!!!!!!!!!!!!!!!!!!!!!
export p=`pwd`
nsuser=$(id -un)
nsgroup=$(id -gn)
socket=$TMUX_SOCKET_PATH
chroot=$CHROOT_PATH
rpdir=$RP_PATH
cfgdir=$UNDERLAY_CONFIG_PATH
#The topology definition will always be under the configuration directory
ipmap=$cfgdir/ip-map
#validates the global variable and if it does not exist assigns a default
[ "x$cfgdir" = "x" ] && cfgdir="$p"
[ "x$ipmap" = "x" ] && ipmap="$cfgdir/ip-map"
[ -z $BUILD ] && BUILD=build
echo INFO: Root directory for each tmux thread: $CHROOT_PATH
echo INFO: Tmux socket: $TMUX_SOCKET_PATH
echo INFO: Configuration directory: $cfgdir
echo INFO: Topology file: $ipmap
[ -d "$chroot" ] || error ERROR: check $chroot exists
[ -d "$rpdir" ] || error ERROR: check RP_PATH exists
[ -d "$cfgdir" ] || error ERROR: check MDCS_CONFIG_PATH exists
[ -f "$ipmap" ] || error ERROR: check the topology file exists in $UNDERLAY_CONFIG_PATH
# ToDo: This validation needs to be modified after modifying how the source code is exposed
[ -d "$chroot$rpdir/rp/$BUILD" ] || error ERROR: no $chroot$rpdir/rp/$BUILD folder mounted in chroot
## fix for zsh with oh-my-zsh extension
export DISABLE_AUTO_TITLE=true
## Exports the variables also for the execution after adding the home dir to the root
export rpdir cfgdir ipmap
export LANG=C

#validates the input down to the script
if tmux -S $socket has-session -t net 2>/dev/null
then
	echo INFO: Found socket in: $socket
	if [ x"$1" = x"down" ]
	then
		tmux -S $socket kill-session -t net
	else
		echo INFO: Attaching to:  $socket
		tmux -S $socket a -t net
		exit
	fi
fi
echo INFO: User $nsuser
if [ "$nsuser" = "root" ]
then
	echo INFO: $1
	if [ -n "$1" ] && [ -n "$2" ]
	then
		nsuser=$1
		nsgroup=$2
		export nsuser nsgroup
		if [ x"$3" = x"down" ]
		then
			echo INFO: killing tmux
			down $4
		else
			echo INFO: Starting script!!!
			asroot
		fi
	else
		echo REQ: please specify namespace user and group
	fi
else
	echo INFO: non root user $nsuser
	#This adds the home directory and executes the script for a second time as 'root'
	#These due to the root requirement to use all the ip commands
	sudo -E -H nffilter=$nffilter $0 $nsuser $nsgroup $*
fi
