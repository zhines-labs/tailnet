# Tailnet

Unofficial Tailscale client for Ubuntu Touch 24.04 (arm64). It bundles Tailscale's official
`tailscale` and `tailscaled` programs behind a Lomiri interface.

- An existing `tailscaled.service` on the phone is used as it is, with its login and settings.
- Otherwise `helper/service.sh` runs as root (via `sudo` and the phone passcode) and starts the
  bundled `tailscaled` as a transient systemd service. The system image is not modified, so this is
  needed after each restart.
- It refuses to start a second Tailscale next to one it does not know, because that breaks the first.
- `src/backend.cpp` drives the `tailscale` client as the normal user.
- Login data of the bundled service is kept in `~/.local/share/tailnet.ubapps/daemon`, readable only by root.

## Build

Needs [Clickable](https://clickable-ut.dev) 8.10 or newer.

    clickable build --arch arm64 --accept-review-errors

The accepted review error is the `unconfined` template, which a VPN needs. To update Tailscale,
change the version and checksum in `scripts/fetch-tailscale.sh`.

## Test

Configure with `-DBUILD_TESTS=ON` and run `ctest`. `tests/e2e.sh` tests a real tunnel in a container
against a private Headscale server
(build its image with `docker build -t tailnet-e2e tests`);
add `existing` or `foreign` to test with Tailscale already installed.

For a self-hosted Headscale server, set `TAILNET_LOGIN_SERVER` in the app's environment.

## License

Tailnet is free software under the GNU General Public License, version 3 only; see `LICENSE`.
The bundled Tailscale programs are under the BSD 3-Clause License.

This project is not affiliated with or endorsed by Tailscale Inc. Tailscale is their trademark.
