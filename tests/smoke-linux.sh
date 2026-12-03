#!/usr/bin/env bash
set -euo pipefail

if [[ $# != 2 || ! -f $1 || ! -x $2 ]]; then
  echo 'Usage: smoke-linux.sh PATH_TO_DISCORD_RPC_SO PATH_TO_AUDACIOUS' >&2
  exit 2
fi

plugin=$(realpath -- "$1")
audacious=$(realpath -- "$2")
plugin_root=$(pkg-config --variable=plugin_dir audacious)
if [[ $plugin_root != /* ]]; then
  echo 'Audacious pkg-config metadata must point to an isolated install prefix.' >&2
  exit 1
fi

# Use the isolated Audacious prefix from CI. Refuse to replace an existing plugin.
destination="$plugin_root/General/discord-rpc.so"
mkdir -p -- "$plugin_root/General"
ln -sT -- "$plugin" "$destination"
trap 'rm -f -- "$destination"' EXIT

python3 "$(dirname "$0")/smoke_linux_ipc.py" "$audacious" "$destination"
