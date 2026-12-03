#!/usr/bin/env bash
set -euo pipefail

usage() {
  cat <<'EOF'
Usage:
  install.sh --plugin PATH [--plugin-dir DIR] [--force]
  install.sh --uninstall [--plugin-dir DIR]

Options:
  --plugin PATH      Built or downloaded discord-rpc.so
  --plugin-dir DIR   Audacious General plugin directory
  --uninstall        Remove discord-rpc.so from the selected directory
  --force            Replace existing plugin after making a timestamped backup
  -h, --help         Show this help
EOF
}

plugin_path=""
plugin_dir=""
uninstall=false
force=false
while (($#)); do
  case "$1" in
    --plugin) (($# >= 2)) || { usage >&2; exit 2; }; plugin_path=$2; shift 2 ;;
    --plugin-dir) (($# >= 2)) || { usage >&2; exit 2; }; plugin_dir=$2; shift 2 ;;
    --uninstall) uninstall=true; shift ;;
    --force) force=true; shift ;;
    -h|--help) usage; exit 0 ;;
    *) printf 'Unknown option: %s\n' "$1" >&2; usage >&2; exit 2 ;;
  esac
done

if [[ -z "$plugin_dir" ]]; then
  command -v pkg-config >/dev/null || { echo 'pkg-config unavailable; pass --plugin-dir.' >&2; exit 1; }
  plugin_root=$(pkg-config --variable=plugin_dir audacious) || { echo 'Audacious pkg-config metadata unavailable; pass --plugin-dir.' >&2; exit 1; }
  [[ -n "$plugin_root" ]] || { echo 'Audacious plugin directory is empty; pass --plugin-dir.' >&2; exit 1; }
  plugin_dir="$plugin_root/General"
fi

destination="$plugin_dir/discord-rpc.so"
if $uninstall; then
  if [[ -e "$destination" ]]; then
    rm -- "$destination"
    printf 'Removed %s\n' "$destination"
  else
    printf 'Already absent: %s\n' "$destination"
  fi
  exit 0
fi

[[ -n "$plugin_path" ]] || { echo 'Pass --plugin PATH.' >&2; usage >&2; exit 2; }
[[ -f "$plugin_path" ]] || { printf 'Plugin file not found: %s\n' "$plugin_path" >&2; exit 1; }
mkdir -p -- "$plugin_dir"
if [[ -e "$destination" ]]; then
  $force || { printf 'Refusing to overwrite %s (pass --force to back it up first).\n' "$destination" >&2; exit 1; }
  backup="$destination.backup.$(date -u +%Y%m%dT%H%M%SZ)"
  cp -p -- "$destination" "$backup"
  printf 'Backed up existing plugin to %s\n' "$backup"
fi
temporary=$(mktemp "$plugin_dir/.discord-rpc.so.XXXXXX")
trap 'rm -f -- "$temporary"' EXIT
install -m 0644 -- "$plugin_path" "$temporary"
mv -f -- "$temporary" "$destination"
trap - EXIT
printf 'Installed %s\n' "$destination"
