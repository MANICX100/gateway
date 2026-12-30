#!/usr/bin/env bash
# Runs the binary against simulated networks in a private namespace.
# Usage: tests/linux.sh [path to gateway]
set -euo pipefail
cd "$(dirname "$0")/.."
bin=$(realpath "${1:-build/linux-$(uname -m)/bin/gateway}")
if [[ -z ${GATEWAY_NS:-} ]]; then GATEWAY_NS=1 exec unshare -Urn "$0" "$bin"; fi

tmp=$(mktemp -d)
server=
trap '[[ -z $server ]] || kill "$server"; rm -rf "$tmp"' EXIT
# Stands in for the browser. Also reports any descriptor the program leaked.
cat >"$tmp/xdg-open" <<'S'
#!/bin/sh
printf '%s' "$1"
for fd in /proc/self/fd/*; do
    case ${fd##*/} in 0|1|2) ;; *) t=$(readlink "$fd") || continue; case $t in socket:*|*/net/route) printf ' leaked %s' "$t";; esac;; esac
done
S
chmod +x "$tmp/xdg-open"

run() { PATH="$tmp:$PATH" "$bin"; }
expect() {
    local got start=${EPOCHREALTIME/./} ms
    got=$(run)
    ms=$(((${EPOCHREALTIME/./} - start) / 1000))
    if [[ $got != "$2" ]]; then echo "FAIL $1: got '$got', want '$2'"; exit 1; fi
    if ((ms < $3 || ms > $4)); then echo "FAIL $1: took $ms ms, want $3-$4"; exit 1; fi
    echo "ok   $1 ($ms ms)"
}
listen() {
    python3 -c 'import socket,sys,time
l = [socket.create_server((a, 80)) for a in sys.argv[1:]]
print("ready", flush=True); time.sleep(60)' "$@" >"$tmp/ready" &
    server=$!
    until [[ -s $tmp/ready ]]; do sleep 0.02; done
}

ip link set lo up
expect "no network opens neverssl" http://neverssl.com/ 0 300

ip link add d0 type dummy; ip addr add 10.9.8.2/24 dev d0; ip link set d0 up
ip link add d1 type dummy; ip addr add 172.30.255.2/24 dev d1; ip link set d1 up

ip route add default dev d0
expect "gateway-less route, nothing answers" http://neverssl.com/ 900 1500
ip addr add 192.168.0.1/32 dev lo; ip addr add 10.0.0.1/32 dev lo; ip addr add 192.168.1.1/32 dev lo
listen 10.0.0.1 192.168.0.1
expect "fallback skips refused, prefers list order" http://192.168.0.1/ 0 300
ip route del default

ip route add default via 172.30.255.254 dev d1 metric 600
expect "single default gateway" http://172.30.255.254/ 0 300
ip route add default via 10.9.8.1 dev d0 metric 100
expect "lowest metric wins" http://10.9.8.1/ 0 300
ip route add default dev d1 metric 5
ip route add 0.0.0.0/1 via 10.9.8.77 dev d0
ip route add unreachable default metric 1
expect "VPN-style and reject routes ignored" http://10.9.8.1/ 0 300

if PATH="$tmp/none" "$bin"; then echo "FAIL missing opener should exit nonzero"; exit 1; fi
echo "ok   missing opener exits nonzero"
