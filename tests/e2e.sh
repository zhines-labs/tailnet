#!/bin/bash
# End-to-end test in one disposable container. Usage: e2e.sh BUILD_DIR TAILSCALE_AMD64_DIR IMAGE [existing|foreign]
# "existing" tests a phone that already runs its own, logged-in tailscaled.service;
# "foreign" one where that service has a name the app does not know.
# IMAGE: the Clickable 24.04 amd64 image plus sudo, systemd-sysv, iptables, ping,
#        and user "phablet" with passcode 1234.
set -eu
build=$(realpath "$1") ts=$(realpath "$2") image=$3 mode=${4:-}
unit=tailscaled run=tailscale
[ "$mode" != foreign ] || { unit=othervpn; run=othervpn; }
root=$(cd "$(dirname "$0")/.." && pwd)
work=$(mktemp -d)
name=tailnet-e2e-$$
trap 'docker rm -f "$name" >/dev/null 2>&1; rm -rf "$work"' EXIT

docker create --name "$name-hs" headscale/headscale:stable >/dev/null
docker cp -q "$name-hs:/ko-app/headscale" "$work/headscale"
docker rm "$name-hs" >/dev/null
cat > "$work/config.yaml" <<'C'
server_url: http://127.0.0.1:8080
listen_addr: 127.0.0.1:8080
noise: { private_key_path: /var/lib/headscale/noise.key }
prefixes: { v4: 100.64.0.0/10, v6: "fd7a:115c:a1e0::/48" }
derp:
  server: { enabled: false }
  urls: [https://controlplane.tailscale.com/derpmap/default]
database: { type: sqlite, sqlite: { path: /var/lib/headscale/db.sqlite } }
dns: { magic_dns: false, base_domain: test.internal, override_local_dns: false }
unix_socket: /run/headscale.sock
C
cat > "$work/approve.sh" <<'C'
#!/bin/sh
echo 1234 | sudo -S -p '' /e2e/headscale -c /e2e/config.yaml auth register --user home --auth-id "${1##*/}" >/dev/null
C
chmod +x "$work/approve.sh"; chmod 755 "$work"

docker run -d --name "$name" --privileged --cgroupns=private --tmpfs /run --tmpfs /tmp \
    -v "$work:/e2e:ro" -v "$build:/build:ro" -v "$ts:/app/bin:ro" -v "$root/helper:/app/helper:ro" \
    "$image" /sbin/init >/dev/null
box() { docker exec "$name" "$@"; }
for _ in $(seq 40); do box systemctl is-active -q dbus 2>/dev/null && break; sleep 0.25; done
box mkdir -p /var/lib/headscale
docker exec -d "$name" sh -c '/e2e/headscale -c /e2e/config.yaml serve >/tmp/hs.log 2>&1'
for _ in $(seq 40); do box sh -c '[ -S /run/headscale.sock ]' && break; sleep 0.25; done
hs="/e2e/headscale -c /e2e/config.yaml"
box $hs users create home >/dev/null
key=$(box $hs preauthkeys create --user 1 | tail -1)
key2=$(box $hs preauthkeys create --user 1 | tail -1)
# The "computer at home": a second node, userspace only so it owns no interface.
docker exec -d "$name" sh -c 'TS_LOGS_DIR=/tmp /app/bin/tailscaled --tun=userspace-networking --state=mem: --socket=/tmp/home.sock --port=0 >/tmp/home.log 2>&1'
for _ in $(seq 40); do box sh -c '[ -S /tmp/home.sock ]' && break; sleep 0.25; done
box /app/bin/tailscale --socket=/tmp/home.sock up --login-server=http://127.0.0.1:8080 --auth-key="$key" --hostname=homepc

settings() { box /app/bin/tailscale --socket=/run/$run/tailscaled.sock debug prefs | grep -E '"(Hostname|RunSSH|CorpDNS)"'; }
address() { box ip -br addr show tailscale0 | grep -o "100\.[0-9.]*"; }
if [ -n "$mode" ]; then
    box systemd-run --quiet --unit=$unit --property=RuntimeDirectory=$run --setenv=TS_LOGS_DIR=/tmp \
        /app/bin/tailscaled --statedir=/var/lib/ts --socket=/run/$run/tailscaled.sock --port=41641
    for _ in $(seq 40); do box test -S /run/$run/tailscaled.sock && break; sleep 0.25; done
    box /app/bin/tailscale --socket=/run/$run/tailscaled.sock up --login-server=http://127.0.0.1:8080 \
        --auth-key="$key2" --hostname=myphone --accept-dns=false
    before="$(settings) $(address)"
fi

rc=0
timeout 100 docker exec -u phablet -e HOME=/home/phablet -e TAILNET_LOGIN_SERVER=http://127.0.0.1:8080 "$name" /build/e2e /app $mode || rc=$?
[ $rc = 0 ] || { box tail -5 /tmp/hs.log; box journalctl -u tailnet -n 15 --no-pager -o cat; }
if [ -n "$mode" ] && [ $rc = 0 ]; then
    [ "$before" = "$(settings) $(address)" ] || { echo "FAIL settings or address changed"; rc=1; }
    box systemctl is-active -q tailnet && { echo "FAIL second tailscaled started"; rc=1; }
    [ $rc = 0 ] && echo "ok   settings and address kept, no second tailscaled"
fi
exit $rc
