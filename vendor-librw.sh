#!/bin/sh
# Fetch / re-link the librw rendering backend used by FBOX (reVC-FBOX).
#
# librw is a git submodule at vendor/librw (see .gitmodules).
# Run from the repository root. Requires git + network.
#
#   sh vendor-librw.sh
#
# If you cloned WITHOUT --recurse-submodules, or vendor/librw is empty,
# this initialises it.  Use `git submodule update --init --recursive` instead
# if you prefer; or clone librw yourself into vendor/librw:
#   git clone https://github.com/mrxenginner/librw.git vendor/librw
# (upstream: https://github.com/aap/librw)

set -e

if ! command -v git >/dev/null 2>&1; then
    echo "git not found. Install git (Termux: pkg install git)." >&2
    echo "Or clone manually: git clone https://github.com/mrxenginner/librw.git vendor/librw" >&2
    exit 1
fi

echo "Initialising submodules (incl. vendor/librw)..."
git submodule sync --recursive
git submodule update --init --recursive

echo
echo "librw checkout:"
ls vendor/librw 2>/dev/null | head || true

echo
echo "Done. Re-run CMake/gradle so the build picks up librw."
echo "Note on Android this app cannot exec scripts from app/shared storage; run 'sh vendor-librw.sh'."
