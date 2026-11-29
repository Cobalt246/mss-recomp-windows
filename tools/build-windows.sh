#!/bin/bash
# Run by tools/build-windows.ps1 inside MSYS2's UCRT64 environment: the one-step build, then the
# example mods. Paths come in as environment variables so spaces in them are no problem.
set -e
cd "$(cygpath -u "$MSS_REPO")"
make GAME="$MSS_GAME" -j"$(nproc)"
make mods
