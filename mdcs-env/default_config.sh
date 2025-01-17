#!/bin/sh
#   This is the default configuration
#   The simlinks need to be modified according to each local user configuration
#
export CHROOT_PATH=/opt/chroot
export FORWARDER_PATH=/opt/forwarder
export TMUX_SOCKET_PATH=/opt/tmux
export UNDERLAY_CONFIG_PATH=$(pwd)/underlay-config
export OVERLAY_CONFIG_PATH=/opt/overlay-config
echo INFO: The default configuration sets:
echo INFO: CHROOT_PATH : $CHROOT_PATH
echo INFO: FORWARDER_PATH : $FORWARDER_PATH
echo INFO: TMUX_SOCKET_PATH : $TMUX_SOCKET_PATH
echo INFO: UNDERLAY_CONFIG_PATH : $UNDERLAY_CONFIG_PATH
sudo rm -r $FORWARDER_PATH
sudo ln -s ~/mdcs $FORWARDER_PATH
echo INFO: Link to source code:
ls -la $FORWARDER_PATH
#ToDo: This is hard coded in the configuration files for adding the routing_table
# it requires this specific location and cant fix a variable in the config files
# This due to the hard coded string path in the loader code
echo INFO: OVERLAY_CONFIG_PATH : $OVERLAY_CONFIG_PATH
sudo rm -r $OVERLAY_CONFIG_PATH
sudo ln -s $(pwd)/overlay-config $OVERLAY_CONFIG_PATH
ls -la $OVERLAY_CONFIG_PATH
