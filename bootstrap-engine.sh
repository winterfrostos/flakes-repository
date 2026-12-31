#!/usr/bin/env bash
set -Eeuo pipefail
[[ $EUID -ne 0 ]] || { echo 'Run as a normal user, not root'; exit 1; }
grep -Eq '^ID=(winterfrost|"winterfrost")$' /etc/os-release || { echo 'Winter Frost OS required'; exit 1; }
[[ ${1:-} == --development ]] || { echo 'Development bootstrap: system upgrades are not implemented. Use --development to explicitly proceed.'; exit 1; }
for cmd in curl openssl tar make cc pkg-config sudo; do command -v "$cmd" >/dev/null || { echo "Missing dependency: $cmd"; exit 1; }; done
pkg-config --exists json-c libcurl openssl libarchive || { echo 'Missing development libraries: libjson-c-dev libcurl4-openssl-dev libssl-dev libarchive-dev'; exit 1; }
KEY=${FLAKES_TRUSTED_KEY:-/etc/flakes/keys/flakes-public.pem}

PIN="2a65f9812f21926dfd9c4ca07d7523148c95bab9ac4bc41eb119f1347ba70bcd"

[[ -f "$KEY" ]] || {
    echo "[FAIL] Official signing key missing" >&2
    exit 1
}

ACTUAL=$(openssl pkey -pubin -in "$KEY" -outform DER |
    sha256sum | cut -d ' ' -f1)

[[ "$ACTUAL" == "$PIN" ]] || {
    echo "[FAIL] Unauthorized signing key" >&2
    exit 1
}

echo "[OK] Official Winter Frost signing key verified"

[[ -f $KEY ]] || { echo 'Provide an independently authenticated public key via FLAKES_TRUSTED_KEY. Do not trust a key solely because it was downloaded with the source.'; exit 1; }
WORK=$(mktemp -d); trap 'rm -rf -- "$WORK"' EXIT
BASE=https://raw.githubusercontent.com/winterfrostos/flakes-repository/main/bootstrap
for f in flakes-source.tar.gz flakes-source.tar.gz.sig; do curl --proto '=https' --proto-redir '=https' -fSL --max-time 120 "$BASE/$f" -o "$WORK/$f"; done
openssl pkeyutl -verify -rawin -pubin -inkey "$KEY" -in "$WORK/flakes-source.tar.gz" -sigfile "$WORK/flakes-source.tar.gz.sig"
tar -xzf "$WORK/flakes-source.tar.gz" -C "$WORK" --no-same-owner --no-same-permissions
make -C "$WORK/flakes" -j2
BIN="$WORK/flakes/flake"
"$BIN" --version
"$BIN" system status
"$BIN" --help
# Refuse to overwrite a package-managed executable or an unexpected shadow binary.
if dpkg-query -S /usr/bin/flake >/dev/null 2>&1; then echo 'Existing flake is dpkg-managed; manual migration required'; exit 1; fi
for p in /usr/local/bin/flake "$HOME/.local/bin/flake"; do [[ ! -e $p && ! -L $p ]] || { echo "Conflicting executable: $p"; exit 1; }; done
sudo install -d -m 755 /etc/flakes/keys /var/cache/flakes
sudo install -m 644 "$KEY" /etc/flakes/keys/.flakes-public.pem.new
sudo mv -T /etc/flakes/keys/.flakes-public.pem.new /etc/flakes/keys/flakes-public.pem
sudo install -m 755 "$BIN" /usr/bin/.flake-native.new
sudo /usr/bin/.flake-native.new --version
sudo mv -T /usr/bin/.flake-native.new /usr/bin/flake
/usr/bin/flake --version
echo 'Native Flakes installed. Go executable replaced. OS upgrade remains disabled.'
