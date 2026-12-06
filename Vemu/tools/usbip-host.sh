#!/bin/sh
# Prepares this PC so that Vemu can plug the emulated unit's USB into it: loads vhci-hcd and lets the user's group write
# its attach and detach files. Vemu runs this by itself when the attach file is not writable. The sudo password comes
# from SUDO_PASS in ~/.env; without it, sudo must not need one. Lasts until the module is unloaded or the PC restarts.
set -e
A=/sys/devices/platform/vhci_hcd.0
[ -w "$A/attach" ] && exit 0
GROUP=$(id -gn)
PASS=$(sed -n 's/^\(export \)\{0,1\}SUDO_PASS=//p' "$HOME/.env" 2>/dev/null | tail -n 1 | sed "s/^['\"]//; s/['\"]\$//")
CMD="modprobe vhci-hcd && for f in attach detach; do chgrp $GROUP $A/\$f && chmod g+w $A/\$f; done"
if [ -n "$PASS" ]; then
    printf '%s\n' "$PASS" | sudo -S -p '' sh -c "$CMD"
else
    sudo -n sh -c "$CMD"
fi
[ -w "$A/attach" ] && echo "usbip-host: vhci-hcd ready" >&2
