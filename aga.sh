#!/usr/bin/env bash
# retroplay-suite: 2026.12.26.4   (every script in the set must carry the same stamp)
# Started as "sh all.sh"? On a Mac that is bash; on Linux it is a smaller shell
# that stops with "Syntax error". Either way, carry on in bash. (Plain sh only up to here.)
case "${BASH_VERSION:-}:${SHELLOPTS:-}" in :*|*posix*) [ -n "${RP_IN_BASH:-}" ] || { RP_IN_BASH=1; export RP_IN_BASH; exec bash "$0" ${1+"$@"}; } ;; esac; unset RP_IN_BASH
# Remember where the user ran this from, before any cd: retroplay.conf is
# looked for there first (see lib.sh).
RP_INVOKED_FROM="${RP_INVOKED_FROM:-$PWD}"; export RP_INVOKED_FROM
# Purpose: build or update the AGA variant (retro_aga) - a thin wrapper around start.sh.
# Inputs:  --laced to build the laced collection (retro_aga_laced) instead,
#          plus any start.sh option, e.g. --rebuild, --clean, --skip-update
# Outputs: whatever start.sh --sync does for this one variant
# Safety:  no logic of its own; all safety rules live in all.sh/start.sh
# Called by: people, and by cron only through all.sh --cron
set -u
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

# --help and --version are about THIS command, so they are answered before
# --sync --aga is prepended. Passing them through produced the nonsense
# "start.sh --sync --aga --help", which described a build nobody asked for.
# Anywhere in the arguments, not only first: "./aga.sh --rebuild --help" used
# to hand --help to start.sh after --sync, which could start a rebuild.
_help=0
for _a in ${1+"$@"}; do case "$_a" in -h|--help) _help=1 ;; esac; done
case "$_help" in
    1)
        echo "Usage: $(basename "$0") [--laced] [start.sh options]"
        echo
        echo "Builds or updates the AGA collection (build/retro_aga)."
        echo "  --laced      Build the laced AGA collection instead (build/retro_aga_laced)"
        echo
        echo "Everything else is passed straight to start.sh, e.g.:"
        echo "  $(basename "$0") --rebuild        Rebuild from the archives already downloaded"
        echo "  $(basename "$0") --skip-update    Process what is queued, don't download"
        echo "  $(basename "$0") --laced --plan   Show what a laced build would do"
        echo
        echo "Run './start.sh --help' for the full option list."
        exit 0 ;;
esac

# --laced may appear anywhere in the arguments, not only first.
VARIANT="--aga"
ARGS=()
for arg in ${1+"$@"}; do
    case "$arg" in
        --laced) VARIANT="--aga-laced" ;;
        *)       ARGS+=("$arg") ;;
    esac
done

exec "$BASH" "$SCRIPT_DIR/start.sh" --sync "$VARIANT" ${ARGS[@]+"${ARGS[@]}"}
