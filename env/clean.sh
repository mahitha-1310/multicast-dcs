#!/bin/sh
#
# This file is part of mDCS.
#
# Copyright (C) 2025
#
# This file is distributed WITHOUT ANY WARRANTY. See the file
# `license' for details on this and other legal matters.
# This scripts cleans mounting points and deletes CHROOT_PATH
#

#This function just prints messages
error(){
        echo $*
        exit
}

#this is a counter for the number of mounted directories
count=0
#The changed root directory for the tmux processes
chroot=$CHROOT_PATH
[ -d "$chroot" ] || error INFO: chroot dir doesnt exist
ipmap=$UNDERLAY_CONFIG_PATH/ip-map
[ -f "$ipmap" ] || error INFO: ipmap file doesnt exist
#It uses the function down from init (disconnects and kills the tmux sessions)
./init.sh down || error ERROR: problem in init.sh down
#Deleting bridges
echo INFO: removing bridges defined in: $ipmap
for bridge in $(awk '/^[a-zA-Z]/{print $2}' "$ipmap" | sort |uniq)
do
	echo INFO: removing br-$bridge
	sudo ip link del dev br-$bridge
done

for dir in $(mount | grep $chroot | awk '{print $3}' | sort -r)
do
  echo INFO: unmounting: $dir
  x=$(sudo umount $dir 2>&1) #added verbose and recursive mode for unmounting dirs
  if [ $? != 0 ] #this clause tests whether the return value from umount the last executed command
  then
      echo $x #ToDo: to be improved from stdout
      if echo "$x"|grep -v 'not mounted'
      then
        error ERROR: umounting "$chroot/$dir"
      fi
  else
      count=$((count+1))
  fi
done
echo INFO: mounted directories: $(mount| grep $chroot | wc -l)
if [ $(mount| grep $chroot | wc -l) -gt 0 ]
then
  echo INFO: There are mounted directories!!!!
  mount | grep $chroot
else
  echo INFO: deleting $chroot
  sudo rm -rv $chroot
  echo INFO: FORWARDER_PATH $FORWARDER_PATH
  sudo rm -rv $FORWARDER_PATH
  echo INFO: OVERLAY_CONFIG_PATH $OVERLAY_CONFIG_PATH
  sudo rm -rv $OVERLAY_CONFIG_PATH
fi
