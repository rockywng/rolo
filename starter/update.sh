#!/usr/bin/env bash
# Build and send the firmware over Wi-Fi.  Usage: ./update.sh <stackchan-ip>
set -euo pipefail
cd "$(dirname "$0")"
ip=${1:?usage: ./update.sh <stackchan-ip>}
~/stackchan/.venv/bin/pio run
user=$(sed -n 's/.*OTA_USER "\(.*\)"/\1/p' include/secrets.h)
pass=$(sed -n 's/.*OTA_PASSWORD "\(.*\)"/\1/p' include/secrets.h)
# Credentials go through stdin so they don't show in the process list.
out=$(printf 'user = "%s:%s"\n' "$user" "$pass" |
  curl -sS --fail --max-time 120 -K - -F "firmware=@.pio/build/cores3/firmware.bin" "http://$ip/update")
echo "$out"
grep -q "Update Success" <<<"$out"
