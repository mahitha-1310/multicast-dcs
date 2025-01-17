#!/bin/sh
#
# This file is part of mDCS.
#
# Copyright (C) 2025
#
# This file is distributed WITHOUT ANY WARRANTY. See the file
# `license' for details on this and other legal matters.
#
#This function prints and exists the script
error(){
	echo $*
	exit
}
#this function binds the host dirs to the chroot dirs
#does not require args but $chroot
bind_directories(){
	set -e
	#binded dirs counters
	count=0
	scount=0
	if [ -e "$chroot" ]
	then
	        # r/w binds
	        for dir in proc dev dev/pts dev/shm dev/mqueue dev/hugepages
					do
							echo INFO: r/w binds: $dir
	                if [ -d /$dir ]
	                then
	                        [ -d "$chroot"/$dir ] || sudo mkdir -p "$chroot"/$dir
	                        if mount | grep -q "$chroot"/$dir
	                        then
	                                scount=$((scount+1))
	                        else
	                                sudo mount --bind /$dir "$chroot"/$dir
	                                count=$((count+1))
	                        fi
	                fi
	        done
	        # readonly binds
	        for dir in etc/alternatives bin home lib lib32 lib64 media root sbin sys usr $FORWARDER_PATH $OVERLAY_CONFIG_PATH $UNDERLAY_CONFIG_PATH
	        do
							echo INFO: readonly binds: $dir
	                if [ -d /$dir ]
	                then
	                        [ -d "$chroot"/$dir ] || sudo mkdir -p "$chroot"/$dir
	                        if mount | grep -q "$chroot"/$dir
	                        then
	                                scount=$((scount+1))
	                        else
	                                sudo mount --bind  /$dir "$chroot"/$dir
	                                sudo mount -o remount,ro,bind "$chroot"/$dir
	                                count=$((count+1))
	                        fi
	                fi
	        done
	        echo INFO: Bind-mounted $count dirs. $scount dirs were already mounted.
	else
	        echo ERROR: chroot does not exist. CHROOT_PATH is: $chroot
	fi
}
# ToDo: someone could also have access to a forked dir of the overlay-config
set -e
#validates global variables, and if empty takes default values
[ -z "$CHROOT_PATH" ] && error ERROR: Empty CHROOT_PATH
[ -z "$FORWARDER_PATH" ] && error ERROR: Empty FORWARDER_PATH
[ -z "$UNDERLAY_CONFIG_PATH" ] && error ERROR: Empty UNDERLAY_CONFIG_PATH
[ -z "$OVERLAY_CONFIG_PATH" ] && error ERROR: Empty OVERLAY_CONFIG_PATH
chroot=$CHROOT_PATH
forwarder_path=$FORWARDER_PATH

#directory from where this file is being executed
export p=`pwd`
echo INFO: Executing from : $p
#root directory
export root=/
if [ -e "$chroot" ]
then
	echo INFO: chroot already exists.
else
	echo Creating $chroot
	sudo mkdir $chroot
	cd $chroot
	#distribution specifics main libraries Ubuntu >16
	#rootdirs="etc/alternatives bin dev home lib lib32 lib64 media mnt net/cc/ngni net/temp net/u proc root sbin sys usr"
	#sudo mkdir -p $rootdirs $forwarder_path run
	rootdirs="etc/alternatives"
	sudo mkdir -p $rootdirs $forwarder_path $UNDERLAY_CONFIG_PATH $OVERLAY_CONFIG_PATH
	#local configuration to the main chrooted folders, includes sudoers,
	#name resolutions and passwords so each tmux thread has the same basic configuration
	#if grep Fossa /etc/os-release #Todo: multiple linux releases
	sudo cp -a /etc/ns* /etc/hosts /etc/bash* /etc/profile* /etc/pam* /etc/localtime /etc/secur* /etc/login.defs /etc/sudoers* /etc/shadow /etc/group /etc/passwd etc/ || error ERROR: copying $chroot/etc/ failed
	cd "$p"
fi
#this bind mounts and bind directories in read only and read write mode
bind_directories
#user for each tmux thread
# this is the local user, the user who is executing this script (mainly for not to sudo while opening tmux sockets)
newuser=$(id -nu)
# user id
newuid=$(id -u)
#this is copied in each tmux thread forked folders, so you can use the same local user inside each tmux socket session
if grep -q "^$newuser\:" "$chroot"/etc/passwd
then
	echo INFO: user $newuser already exists in passwd, not adding new user
else
	sudo chroot "$chroot" addgroup $newuser || true
	sudo chroot "$chroot" adduser --no-create-home --uid $newuid --disabled-password $newuser --gecos '' --ingroup $newuser
fi
echo INFO: CONFIGURATION
echo INFO: Root folder in: $chroot
echo INFO: Forwarder folder in: $forwarder_path
echo INFO: Configuration directory: $OVERLAY_CONFIG_PATH
echo INFO: Configuration directory: $UNDERLAY_CONFIG_PATH
