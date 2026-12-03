#!/usr/bin/env bash
set -euo pipefail

fixture=$(mktemp -d)
trap 'rm -rf -- "$fixture"' EXIT
printf 'fixture-plugin\n' > "$fixture/input.so"
mkdir "$fixture/plugins"

bash "$(dirname "$0")/../tools/install.sh" --plugin "$fixture/input.so" --plugin-dir "$fixture/plugins"
cmp "$fixture/input.so" "$fixture/plugins/discord-rpc.so"
if bash "$(dirname "$0")/../tools/install.sh" --plugin "$fixture/input.so" --plugin-dir "$fixture/plugins"; then
  echo 'Existing plugin overwrite was not blocked.' >&2
  exit 1
fi
bash "$(dirname "$0")/../tools/install.sh" --plugin "$fixture/input.so" --plugin-dir "$fixture/plugins" --force
test "$(find "$fixture/plugins" -name 'discord-rpc.so.backup.*' | wc -l)" -eq 1
bash "$(dirname "$0")/../tools/install.sh" --uninstall --plugin-dir "$fixture/plugins"
test ! -e "$fixture/plugins/discord-rpc.so"
bash "$(dirname "$0")/../tools/install.sh" --uninstall --plugin-dir "$fixture/plugins"
echo 'Linux installer fixture checks passed.'
