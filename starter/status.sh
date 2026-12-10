#!/usr/bin/env bash
# Usage: ./status.sh <stackchan-ip> [status|rub|tap|hold|annoyed|poke]
set -euo pipefail
cd "$(dirname "$0")"
ip=${1:?usage: ./status.sh <stackchan-ip> [status|rub|tap|hold|annoyed|poke]}
what=${2:-status}
user=$(sed -n 's/.*OTA_USER "\(.*\)"/\1/p' include/secrets.h)
pass=$(sed -n 's/.*OTA_PASSWORD "\(.*\)"/\1/p' include/secrets.h)
method=GET; path=$what
[ "$what" = status ] || { method=POST; path="react?name=$what"; }
printf 'user = "%s:%s"\n' "$user" "$pass" |
  curl -sS --fail --max-time 10 -K - -X "$method" "http://$ip/$path"
echo
