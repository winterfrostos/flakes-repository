#!/usr/bin/env bash
set -Eeuo pipefail
HERE=$(cd -- "$(dirname -- "$0")" && pwd)
KEY=$(mktemp)
trap 'rm -f "$KEY"' EXIT
cat > "$KEY" <<'PEM'
-----BEGIN PUBLIC KEY-----
MCowBQYDK2VwAyEAOqgDob2YZZi6HilgSspoH6Z6bSUpTJcqgOg+dYNXChs=
-----END PUBLIC KEY-----
PEM
PIN=2a65f9812f21926dfd9c4ca07d7523148c95bab9ac4bc41eb119f1347ba70bcd
ACTUAL=$(openssl pkey -pubin -in "$KEY" -outform DER | sha256sum | cut -d ' ' -f1)
[[ "$ACTUAL" == "$PIN" ]] || { echo 'Official key fingerprint mismatch' >&2; exit 1; }
export FLAKES_TRUSTED_KEY="$KEY"
bash "$HERE/bootstrap-engine.sh" "$@"
