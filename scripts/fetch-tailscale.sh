#!/bin/sh
# Downloads the pinned official Tailscale release into vendor/ and verifies it.
# To update: change VERSION and SHA256 (from https://pkgs.tailscale.com/stable/).
set -eu
VERSION=1.106.6
SHA256=76acc25127c51ea02241030e996e986144d8b9e1097140bba84bd37853ed0c28
root=$(cd "$(dirname "$0")/.." && pwd)
[ "$(cat "$root/vendor/VERSION" 2>/dev/null)" = "$VERSION" ] && exit 0

tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
name=tailscale_${VERSION}_arm64
curl -fsSL --connect-timeout 10 --max-time 300 --retry 2 -o "$tmp/ts.tgz" "https://pkgs.tailscale.com/stable/$name.tgz"
echo "$SHA256  $tmp/ts.tgz" | sha256sum -c -
curl -fsSL --connect-timeout 10 --max-time 300 --retry 2 -o "$tmp/LICENSE" "https://raw.githubusercontent.com/tailscale/tailscale/v$VERSION/LICENSE"
tar -xzf "$tmp/ts.tgz" -C "$tmp"
mkdir -p "$root/vendor"
install -m 755 "$tmp/$name/tailscale" "$tmp/$name/tailscaled" "$root/vendor/"
install -m 644 "$tmp/LICENSE" "$root/vendor/LICENSE.tailscale"
echo "$VERSION" > "$root/vendor/VERSION"
