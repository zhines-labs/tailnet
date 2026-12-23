#!/bin/sh
# Runs as root (through sudo). Makes sure Tailscale runs, then lets USER control it.
# An existing tailscaled.service is used as it is. Otherwise the bundled tailscaled starts
# as a transient systemd service, which leaves the read-only system image untouched.
# Usage: service.sh BIN_DIR STATE_DIR USER [restart]
# Exit codes: 10 = kernel has no TUN support, 11 = service did not start,
#             12 = could not hand control to USER, 13 = another Tailscale is running
set -u
bin=$1 state=$2 user=$3 action=${4:-start}
unit=tailnet.service
socket=/run/tailnet/tailscaled.sock
system_unit=tailscaled.service

ready() { [ -S "$socket" ] && "$bin/tailscale" --socket="$socket" status --json >/dev/null 2>&1; }

wait_ready() {
    tries=0
    until ready; do
        tries=$((tries + 1))
        [ "$tries" -lt 40 ] || return 1
        sleep 0.5
    done
}

# A starting tailscaled "cleans up" the addresses and routes of one that already runs,
# which silently breaks that connection. Userspace instances have none and are no problem.
other_tailscale() {
    [ -e /sys/class/net/tailscale0 ] && return 0
    for pid in $(pgrep -x tailscaled); do
        tr '\0' ' ' < "/proc/$pid/cmdline" | grep -q userspace-networking || return 0
    done
    return 1
}

if systemctl cat "$system_unit" >/dev/null 2>&1; then
    socket=/run/tailscale/tailscaled.sock
    systemctl "$action" "$system_unit" && wait_ready || exit 11
elif [ "$action" = restart ] || ! { systemctl is-active --quiet "$unit" && ready; }; then
    systemctl stop "$unit" 2>/dev/null
    systemctl reset-failed "$unit" 2>/dev/null
    other_tailscale && exit 13
    if [ ! -c /dev/net/tun ]; then
        modprobe tun 2>/dev/null
        grep -qw tun /proc/misc || exit 10
        [ -c /dev/net/tun ] || { mkdir -p /dev/net && mknod -m 666 /dev/net/tun c 10 200; } || exit 10
    fi
    install -d -m 700 -o root -g root "$state" || exit 11
    systemd-run --quiet --collect --unit="$unit" \
        --description="Tailscale (Tailnet app)" \
        --property=RuntimeDirectory=tailnet \
        --property=Restart=on-failure --property=RestartSec=3 \
        --setenv=TS_LOGS_DIR="$state" --setenv=HOME="$state" \
        "$bin/tailscaled" --statedir="$state" --socket="$socket" --port=41641 || exit 11
    if ! wait_ready; then
        journalctl -u "$unit" -n 5 --no-pager -o cat >&2
        systemctl stop "$unit"
        exit 11
    fi
fi

"$bin/tailscale" --socket="$socket" set --operator="$user" || exit 12
