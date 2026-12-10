#!/usr/bin/env bash
# Start Rolo's bridge, once only (two copies would keep cutting each other off).
cd "$(dirname "$(readlink -f "$0")")"
exec 9> .lock
flock -n 9 || { echo "Rolo is already running in another window."; exit 0; }
exec .venv/bin/python bridge.py "$@"
