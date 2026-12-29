#!/usr/bin/env bash
# Launch the newest local mcpp build without rebuilding.
set -eu

root=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
arch=$(uname -m)
case "$arch" in
    arm64) arch=aarch64 ;;
    amd64) arch=x86_64 ;;
esac

platform=$(uname -s)
case "$platform" in
    Linux)  targets=("$arch-linux-gnu" "$arch-linux-musl") ;;
    Darwin) targets=("$arch-macos" "$arch-macos-musl") ;;
    *) echo "Unsupported platform. On Windows, use run.ps1." >&2; exit 1 ;;
esac

latest=
for target in "${targets[@]}"; do
    for bin in "$root/target/$target"/*/bin; do
        program="$bin/paniterm"
        # The macOS bundle carries its own icon and resources.
        if [[ "$platform" == Darwin && -x "$bin/paniterm.app/Contents/MacOS/paniterm" ]]; then
            program="$bin/paniterm.app/Contents/MacOS/paniterm"
        fi
        [[ -f "$program" && -x "$program" ]] || continue
        if [[ -z "$latest" || "$program" -nt "$latest" ]]; then
            latest=$program
        fi
    done
done

if [[ -z "$latest" ]]; then
    echo "No local Paniterm build found. Run 'mcpp build' in $root first." >&2
    exit 1
fi

exec "$latest" "$@"
