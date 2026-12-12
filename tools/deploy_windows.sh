#!/usr/bin/env bash
# Builds the Windows package and copies it to a folder on the Windows side.
#
#   tools/deploy_windows.sh [DEST]      DEST defaults to /mnt/c/chexa-pc-windows
#
# 1. Runs tools/build_windows.sh (deps, build, package into dist/CarnageHeartEXA/).
# 2. Copies the package into DEST with rsync, without --delete: files in DEST that
#    aren't in the package (EBOOT.elf, the data/ folder with the saves and config,
#    anything else) are kept. Only the package's own files (CarnageHeartEXA-PC.exe, the DLLs,
#    run.bat, README.txt, licenses/, icons/) are replaced by their new versions. Nothing in
#    DEST is ever deleted. The package's icons/ folder holds only res/icons/ (in git).
#    The local, git-ignored icons/ folder (official art, never in the package or a
#    release zip) is then copied into DEST/icons/ too, for your own install only.
# 3. If DEST has no EBOOT.elf, copies one from /mnt/c/psp/chexa or the repository's
#    orig/ (never over an existing one), or says where to put it. The EBOOT is your
#    own game file: it only goes to DEST, never into the repository.
# 4. Prints what was copied and DEST as a Windows path.
set -euo pipefail

ROOT=$(cd "$(dirname "$0")/.." && pwd)
PKG="$ROOT/dist/CarnageHeartEXA"
DEST=${1:-/mnt/c/chexa-pc-windows}
DEST=${DEST%/}

case "${1:-}" in
-h|--help) sed -n '2,18p' "$0"; exit 0 ;;
esac

# DEST as a Windows path: /mnt/c/x/y -> C:\x\y; otherwise ask wslpath.
win_path() {
    local p=$1
    if [[ $p =~ ^/mnt/([a-zA-Z])(/.*)?$ ]]; then
        local drive=${BASH_REMATCH[1]^^} rest=${BASH_REMATCH[2]:-}
        printf '%s:%s\n' "$drive" "${rest//\//\\}"
    elif command -v wslpath >/dev/null 2>&1; then
        wslpath -w "$p"
    else
        printf '%s\n' "$p"
    fi
}

echo "== Building the Windows package (tools/build_windows.sh)"
"$ROOT/tools/build_windows.sh"

if [ ! -f "$PKG/CarnageHeartEXA-PC.exe" ]; then
    echo "error: $PKG/CarnageHeartEXA-PC.exe is missing after the build" >&2
    exit 1
fi

echo "== Copying $PKG/ to $DEST/ (nothing in the destination is deleted)"
mkdir -p "$DEST"
# -r recursive, -t keep times; no --delete. --itemize-changes lists each file sent.
# Times rather than -a: permissions and owners don't map onto a Windows drive.
CHANGES=$(rsync -rt --itemize-changes "$PKG/" "$DEST/")
COPIED=$(printf '%s\n' "$CHANGES" | awk '$1 ~ /^>f/ {print $2}')
if [ -n "$COPIED" ]; then
    echo "Copied:"
    printf '%s\n' "$COPIED" | sed 's/^/  /'
else
    echo "Copied: nothing (the destination already had this package)"
fi

# Official art from the local, git-ignored icons/ folder: left out of the package (so a
# release zip of dist/CarnageHeartEXA/ never holds it), but copied into your own install.
if [ -d "$ROOT/icons" ] && [ -n "$(ls -A "$ROOT/icons")" ]; then
    mkdir -p "$DEST/icons"
    cp -r "$ROOT/icons/." "$DEST/icons/"
    echo "== Local icons/ (official art, not in the package) copied to $(win_path "$DEST")\\icons"
fi

echo "== EBOOT.elf"
if [ -f "$DEST/EBOOT.elf" ]; then
    echo "  already in the destination, left as it is"
else
    FOUND=""
    for cand in /mnt/c/psp/chexa/EBOOT.elf "$ROOT/orig/EBOOT.elf"; do
        if [ -f "$cand" ]; then FOUND=$cand; break; fi
    done
    if [ -n "$FOUND" ]; then
        cp "$FOUND" "$DEST/EBOOT.elf"   # only reached when DEST has none
        echo "  copied from $FOUND"
    else
        echo "  NOT FOUND. The port needs your decrypted EBOOT for its interface text."
        echo "  Put it at $(win_path "$DEST")\\EBOOT.elf (next to CarnageHeartEXA-PC.exe)."
    fi
fi

if [ -f "$DEST/chexa-pc.exe" ]; then
    echo "== Note: $(win_path "$DEST")\\chexa-pc.exe is the program's old name (now CarnageHeartEXA-PC.exe)."
    echo "   It was not deleted; you can delete it yourself."
fi

KEPT=$(cd "$DEST" && find . -mindepth 1 -maxdepth 1 | sed 's|^\./||' | while read -r f; do
    [ -e "$PKG/$f" ] || printf '%s\n' "$f"
done)
if [ -n "$KEPT" ]; then
    echo "== Kept in the destination (not part of the package):"
    printf '%s\n' "$KEPT" | sed 's/^/  /'
fi

echo
echo "Deployed to $(win_path "$DEST")"
echo "On Windows, double-click run.bat there. Saves and settings are in its data folder (portable)."
echo "Game files: the settings menu's folder, else a disc folder beside CarnageHeartEXA-PC.exe, else data\\game (the ISO setup)."
