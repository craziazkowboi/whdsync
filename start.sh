#!/usr/bin/env bash
# retroplay-suite: 2027.01.01.1   (every script in the set must carry the same stamp)
# Started as "sh all.sh"? On a Mac that is bash; on Linux it is a smaller shell
# that stops with "Syntax error". Either way, carry on in bash. (Plain sh only up to here.)
case "${BASH_VERSION:-}:${SHELLOPTS:-}" in :*|*posix*) [ -n "${RP_IN_BASH:-}" ] || { RP_IN_BASH=1; export RP_IN_BASH; exec bash "$0" ${1+"$@"}; } ;; esac; unset RP_IN_BASH
# Remember where the user ran this from, before any cd: retroplay.conf is
# looked for there first (see lib.sh).
RP_INVOKED_FROM="${RP_INVOKED_FROM:-$PWD}"; export RP_INVOKED_FROM
#
# Purpose: The front end: a menu, and one place to reach every command.
#   Options: --sync/--auto --plan --update --extract --merge --sort --quick
#            --rebuild --status --test-notify --doctor --setup --schedule
#            --no-amiga-names (skip the Amiga-safe names clean-up for one run)
#            --artwork-status/-plan/-sync/-verify/-rollback  (see artwork_sync.sh)
#            plus the variant and formatting options passed through to all.sh
# Run 'start.sh --help' for the authoritative, current list.
#

# Amiga Retroplay Archive Minimal CLI Dispatcher
# Copyright (c) 2025-2026 Craziazkowboi and whdsync contributors
# License: MIT - see LICENSE
#
# WHAT THIS SCRIPT DOES:
#   The main entry point for the whole toolkit - a single command line (or
#   interactive menu, if run with no options) that runs whichever of
#   update.sh / extract.sh / merge.sh / sort.sh you need, forwarding the
#   right options to each. --sync (--auto) runs the whole pipeline through
#   all.sh; the single-word actions (--update/--extract/--merge/--sort) run
#   just one step, for when you only need to redo part of the pipeline.
#   --quick / --preview-new also go through all.sh, building the dated batch
#   of new games without touching the collection. quick.sh itself is now a
#   compatibility shim around that, not a stage of its own.
#
#   Every option this script accepts is really just collected here and
#   then handed off to the relevant sub-script - see build_merge_args,
#   build_sort_args and build_extract_args further down
#   for exactly which options go where.

script_start_time=$(date +%s)

# Resolve to this script's own directory and work from there, regardless of
# where the caller's shell happened to be (previously this used bare "./x.sh"
# calls that only worked if you'd already cd'ed into the scripts' folder).
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

# --help is answered before any tool or locale checks (see below).
SHOW_HELP_ONLY=0
INSTALL_MISSING_TOOLS=0
_only=1        # --install-missing-tools on its own installs, and that is all
for _a in "$@"; do
    case "$_a" in
        --install-missing-tools) INSTALL_MISSING_TOOLS=1; RP_ALLOW_TOOL_INSTALL=1; export RP_ALLOW_TOOL_INSTALL ;;
        --color=*|--colour=*|--quiet|--verbose) ;;
        *) _only=0 ;;
    esac
done
if [ "$INSTALL_MISSING_TOOLS" -eq 1 ] && [ "$_only" -eq 1 ]; then exec "$BASH" "$SCRIPT_DIR/setup.sh" --tools; fi
unset _a _only

# --help anywhere on the line means help, not "run this, then show help":
# "./start.sh --sync --help" must never start a sync. The word after --help
# is a topic ("--help advanced") unless it is another option.
HELP_TOPIC=""
_prev=""
for _a in "$@"; do
    if [ "$SHOW_HELP_ONLY" -eq 1 ] && [ -z "$HELP_TOPIC" ] && [ "$_prev" = "--help" ]; then
        case "$_a" in -*) ;; *) HELP_TOPIC="$_a" ;; esac
    fi
    case "$_a" in -h|--help) SHOW_HELP_ONLY=1; _prev="--help"; continue ;; esac
    _prev="$_a"
done
unset _a _prev

show_usage_and_exit() {
  # Everyday commands first, in the order someone actually reaches for them;
  # everything else grouped underneath. "--help advanced" prints the long
  # form. Every option that ever worked still works.
  echo
  echo "whdsync - Amiga Retroplay collection builder"
  echo "Version: ${RP_SUITE_VERSION} (release ${RP_RELEASE})"
  echo
  echo "Usage: $(basename "$0") [command] [options]"
  echo
  echo "Everyday"
  echo "  (no options)          Menu."
  echo "  --sync                Update and build the collections in retroplay.conf"
  echo "                        (VARIANTS), or the one you name.  (--auto is the old name.)"
  echo "  --plan                Show what a sync would do (and which names the"
  echo "                        clean-up would change); changes nothing."
  echo "  --status              Last run, each collection, the drive, the schedule."
  echo "  --doctor              Check the setup, and that the download server can be"
  echo "                        reached, and explain how to fix problems. Add --offline"
  echo "                        to leave the server alone."
  echo "  --setup               First-time setup."
  echo "  --schedule [options]  Set up or change the nightly run."
  echo
  echo "Choosing what to build"
  echo "  --aga --ecs --rtg --aga-laced --ecs-laced --set NAME"
  echo "  --dest PATH           Build somewhere other than the configured folder."
  echo "  --pfs --sfs --lnfs    Long filenames, 106 characters: PFS, SFS, and FFS with long"
  echo "                        filenames (the default)."
  echo "  --ffs                 The original FFS: 30 characters."
  echo "  --no-amiga-names      Skip the Amiga-safe names clean-up at the end of this run"
  echo "                        (on by default; AMIGA_NAMES in retroplay.conf)."
  echo
  echo "Artwork"
  echo "  --artwork-status --artwork-plan --artwork-sync --artwork-verify"
  echo "  --artwork-rollback NAME     Put back the previous version of one pack."
  echo "  --refresh-artwork           Rewrite artwork for every game, not just gaps."
  echo
  echo "When something looks wrong"
  echo "  --check-server        Can the download server be reached, and if not, why not."
  echo "  --why-build VARIANT   Why this collection would (or would not) be rebuilt."
  echo "  --why-artwork NAME    Where artwork for one game was looked for."
  echo "  --why-space           Where the disk space has gone."
  echo "  --why-queued NAME     Why an archive is (or is not) waiting to be processed."
  echo "  --show-failed         Archives that would not extract, and games with no artwork."
  echo "  --retry-failed        Try the set-aside archives once more."
  echo "  --unlock-stale        Clear a lock left by a run that no longer exists."
  echo "  --support-bundle      A file to send when asking for help (private values hidden)."
  echo "  --clean-backups       Delete saved state backups and previous artwork (asks first)."
  echo
  echo "Advanced"
  echo "  --rebuild --clean --skip-update --force --preview-new"
  echo "  --extract --merge --sort     One stage only, outside the queue."
  echo "  --art LIST --demo-art LIST --report-missing FILE"
  echo "  --skipchk --skip-variant-sort --detox --no-detox --amiga-names"
  echo "  --install-missing-tools --check-update --update-suite --previous-version --test-notify"
  echo "  --quiet --verbose --debug --color=auto|always|never --version"
  echo
  echo "  $(basename "$0") --help advanced      what each advanced option does"
  echo
  echo "Logs and the run report are in logs/ (last_run.log is the last run you"
  echo "started by hand). Only the most recent of each is kept."
  echo
  if [ "${1:-}" = "advanced" ]; then
      echo "Advanced options in full"
      echo "  --auto                Same as --sync (the older name)."
      echo "  --aga --ecs --rtg     Work on retro_aga / retro_ecs / retro_rtg."
      echo "  --aga-laced           Work on retro_aga_laced (the laced AGA artwork)."
      echo "  --ecs-laced           Work on retro_ecs_laced (the laced ECS artwork)."
      echo "                        On their own these pick the collection and the menu"
      echo "                        decides what to do; add --sync to build, or"
      echo "                        --refresh-artwork to redo its artwork now."
      echo "  --set NAME            Use the iGame_NAME artwork folder as the variant."
      echo "  --other-artwork DIR   Artwork of your own, for this run (ARTWORK_OTHER_DIR)."
      echo "  --other-artwork-use primary|fallback|no"
      echo "                        Try it before the packs, after them, or not at all."
      echo "  --jobs N              How many things to do at once, for this run."
      echo "  --update              Only download new archives."
      echo "  --extract             Only extract; does not queue or install."
      echo "  --merge               Only add artwork to a folder (--dest). With it,"
      echo "                        --only-missing leaves artwork already there alone."
      echo "  --sort                Only sort/clean names in a folder (--dest)."
      echo "  --preview-new         Build the dated folder of just the new games and"
      echo "                        leave the collection alone. (--quick is the old name.)"
      echo "  --rebuild             Rebuild from the archives already downloaded."
      echo "  --clean               Check for updates, then rebuild from scratch."
      echo "  --skip-update         Process what is already queued; do not download."
      echo "  --force               Also fill artwork gaps on collections already up to date."
      echo "  --art LIST            Artwork order for games and magazines,"
      echo "                        e.g. Screens,Covers,Titles."
      echo "  --demo-art LIST       Artwork order for demos."
      echo "  --report-missing FILE With --merge: list games that got no artwork."
      echo "  --skipchk             Skip the Amiga filename compliance check."
      echo "  --skip-variant-sort   Skip moving games into CD32/AGA/NTSC/MT32/CDTV"
      echo "                        and language folders."
      echo "  --detox / --no-detox  Force the detox pre-clean on or off."
      echo "  --amiga-names / --no-amiga-names"
      echo "                        Force the end-of-run names clean-up on or off for this"
      echo "                        run. It runs amiga_names.py over the collections and"
      echo "                        dated batches in build/, replacing accented letters and"
      echo "                        the characters # ? \\ in file and drawer names (- and +"
      echo "                        are legal on the Amiga and are left alone)."
      echo "                        What it changed is listed in logs/amiga_names.log."
      echo "  --install-missing-tools  Install whatever is missing now, and nothing else"
      echo "                        (the same as ./setup.sh --tools). With a command:"
      echo "                        before it, whatever AUTO_INSTALL says."
      echo "  --make-copyable       Take the write protection off the files in build/. The"
      echo "                        A314 can't open a protected file, so the Amiga could"
      echo "                        not copy it. Every run that builds does this too."
      echo "  --check-server        Log in to the download server and list one folder;"
      echo "                        nothing is downloaded. Says banned, busy, full, no"
      echo "                        answer and so on, and what to do. Exit code 0 means"
      echo "                        downloads will work, 3 that they would not."
      echo "  --doctor --offline    The setup check without asking the server."
      echo "  --check-update        Ask GitHub whether a newer version exists. Installs nothing."
      echo "  --update-suite        Download the newest version of whdsync itself from GitHub"
      echo "                        and install it. Settings and collections are not touched."
      echo "  --previous-version    Go back to the version before the last --update-suite."
      echo "                        It only reports; it never downloads or runs anything."
      echo "  --test-notify         Send a test notification."
      echo "  --quiet               Errors, warnings and the final result only."
      echo "  --verbose             More detail about what each stage is doing."
      echo "  --debug               Everything, including the sub-scripts' own debug."
      echo "  --color=MODE          auto (default), always, or never."
      echo "  --version             Print the version and exit."
      echo "  --exit                Exit immediately."
      echo
      echo "Exit codes: 0 done, 2 nothing to do, 3 network or server problem,"
      echo "            4 setup or option problem, 5 some archives failed, 130 interrupted."
      echo
      echo "Options are case-insensitive: --AGA and --aga both work."
      echo
  fi
  exit 0
}

# Artwork and helper commands are passed straight to the script that owns
# them, so there is one implementation of each (see artwork_sync.sh).
case "${1:-}" in
    --artwork-status|--artwork-plan|--artwork-sync|--artwork-verify|--artwork-rollback)
        _art_cmd="--${1#--artwork-}"; shift
        exec "$BASH" "$SCRIPT_DIR/artwork_sync.sh" "$_art_cmd" "$@" ;;
    --setup)    shift; exec "$BASH" "$SCRIPT_DIR/setup.sh" "$@" ;;
    --schedule) shift; exec "$BASH" "$SCRIPT_DIR/install_cron.sh" "$@" ;;
esac

# Shared helpers (retroplay.conf settings, dependency tracking, pending
# queues, disk-space checks...) live in lib.sh, next to this script.
if [ ! -f "$SCRIPT_DIR/lib.sh" ]; then
    echo "ERROR: lib.sh is missing from $SCRIPT_DIR - it ships with these scripts." >&2
    exit 1
fi
. "$SCRIPT_DIR/lib.sh"
# One colour decision for the whole suite (NO_COLOR, --color, terminal or not).
rp_set_colours
rp_load_config

# --version answers before anything else is printed (no banner, no checks).
for _a in "$@"; do
    case "$_a" in
        --version|-V) printf 'whdsync %s (suite %s)\n' "$RP_RELEASE" "$RP_SUITE_VERSION"; exit 0 ;;
    esac
done
unset _a
rp_banner "start.sh"
cd "$SCRIPT_DIR" || { echo "ERROR: cannot cd to script directory: $SCRIPT_DIR" >&2; exit 1; }
NEW_DIR="${SCRIPT_DIR}/new"

ulimit -n 16384

# DO NOT set -e here - we need to parse options first
set -uo pipefail


ACTION=""
MERGE_OPT=""
SET_OPT=""
SORT_OPT=""
DEST_OPT=""
ART_ORDER_OPT=""
DEMO_ART_OPT=""
MENU_DEST_OVERRIDE=""
DEBUG_MODE=0
NO_DETOX=0
SKIPCHK_OPT=0
SKIP_VARIANT_SORT_OPT=0
ONLY_MISSING_OPT=0
SKIP_UPDATE=0
CLEAN_OPT=0
MERGE_EXTRA_ARGS=()  # extra options passed straight to merge.sh
REBUILD_OPT=0        # --rebuild: rebuild from downloaded archives, no update check
PLAN_ONLY=0          # --plan: show what would happen, change nothing
PREVIEW_NEW=0        # --preview-new: hand --preview-new to the engine
JOBS_OPT=""          # --jobs N: how many things to do at once
FORCE_OPT=0          # --force: also run the artwork gap-fill on up-to-date variants
REPORT_MISSING_OPT=""  # --report-missing FILE (passed to merge.sh)
DETOX_EXPLICIT=""    # "yes"/"no" when --detox/--no-detox was given
AMIGA_NAMES_EXPLICIT=""  # "yes"/"no" when --amiga-names/--no-amiga-names was given
DELEGATED_AUTO=0
AUTO_EXIT=0
NOTHING_NEW_FALLBACK=0

# Colours come from lib.sh's single rp_set_colours decision (--color, NO_COLOR,
# terminal or not). These two used to be blanked here, right after that
# decision was made, which is why start.sh's own messages came out plain even
# with colour on.
OS_TYPE="$(uname -s | tr '[:upper:]' '[:lower:]')"

# Offers to build detox 3.0.1 from source on Linux/A314 (rp_build_detox in
# lib.sh, which setup.sh uses too). Without a question when installing was
# asked for or nobody is there to answer one.
offer_build_detox() {
  local reply
  if rp_someone_there && ! rp_may_install_tools; then
    printf 'Build and install detox 3.0.1 from source now? [y/N] '
    read -r reply
    case "$reply" in [Yy]*) : ;; *) return 1 ;; esac
  elif [ "${RP_AUTO_INSTALL:-auto}" = "no" ] || [ -n "${RP_NO_AUTO_INSTALL:-}" ]; then return 1
  elif ! rp_can_sudo; then rp_install_advice; return 1
  fi
  rp_build_detox
}

# Only showing the options? Then skip the tool and locale checks entirely -
# checking (or offering to install) tools is a poor welcome for someone just
# reading --help.
if [ "${SHOW_HELP_ONLY:-0}" = "1" ]; then
    show_usage_and_exit "${HELP_TOPIC:-}"
fi

# Commands that only read state (or tidy up a lock) never extract anything,
# so the archive-tool, unlzx, detox and locale checks below must not stand
# in their way. Without this, "./start.sh --doctor" - whose whole job is to
# explain how to install missing tools - refused to run because tools were
# missing, and so did --status, --plan, the --why-* commands and
# --unlock-stale.
NO_TOOLS_NEEDED=0
for _a in "$@"; do
    case "$_a" in
        --status|--doctor|--why-*|--show-failed|--retry-failed|--unlock-stale|\
        --plan|--dry-run|--check-server|--test-notify|--support-bundle|--clean-backups|--make-copyable)
            NO_TOOLS_NEEDED=1 ;;
    esac
done
unset _a

if [ "$NO_TOOLS_NEEDED" -eq 0 ]; then
# ----- Tool dependency check (lha, 7z, unar detox) -----
rp_auto_install wget lha 7z unar        # installs what is missing, where it may
missing=()
for tool in lha 7z unar; do
    if ! command -v "$tool" >/dev/null 2>&1; then
        missing+=("$tool")
    fi
done

if [ ${#missing[@]} -ne 0 ]; then
    echo "Missing tools: ${missing[*]}"
    still_missing=("${missing[@]}")
    rp_missing_hint | sed 's/^/  /'
    if [ ${#still_missing[@]} -ne 0 ]; then
        echo
        echo "Still missing: ${still_missing[*]}"
        if [ ! -t 0 ]; then
            echo "Note: this is an unattended run (e.g. cron), which starts with a minimal PATH."
            echo "If the tool works in your terminal, run ./install_cron.sh again from that"
            echo "terminal (or any script once, interactively) so its folder is remembered."
        fi

        if [[ "$OS_TYPE" == "darwin" ]]; then
            echo "Install via Homebrew (macOS): brew install ${still_missing[*]}"
            echo "Also: brew install coreutils (for greadlink)"
        else
            apt_names=()
            for t in "${still_missing[@]}"; do
                case "$t" in
                    lha) apt_names+=("lhasa") ;;
                    7z)  apt_names+=("p7zip-full") ;;
                    *)   apt_names+=("$t") ;;
                esac
            done
            echo "Or via apt (Linux): sudo apt install ${apt_names[*]}"
        fi
        exit 4
    fi
fi

# ----- unlzx check -----
# Not a reason to stop: it only matters for the few .lzx archives, and unar
# can usually open those too.
if ! command -v unlzx >/dev/null 2>&1; then
    rp_warn "unlzx is not installed - .lzx archives will be tried with unar instead (./setup.sh --tools can build it)"
fi
# ----- Detox version check (Debian/A314 only) -----
# This gate runs before normal option parsing (further below), so do a quick
# pre-scan of the raw arguments for --no-detox here rather than moving the
# whole dependency-check block after parsing.
_no_detox_requested=0
[ "$RP_USE_DETOX" = "no" ] && _no_detox_requested=1      # retroplay.conf default
for _a in "$@"; do
    case "$(printf '%s' "$_a" | tr '[:upper:]' '[:lower:]')" in
        --no-detox) _no_detox_requested=1 ;;
        --detox)    _no_detox_requested=0 ;;
    esac
done

if [ "$_no_detox_requested" -eq 1 ]; then
    :   # detox not wanted (--no-detox, or USE_DETOX=no in retroplay.conf)
elif [[ "$OS_TYPE" != "darwin" ]]; then
  detox_ok=0
  if command -v detox >/dev/null 2>&1; then
    DETOX_VER_RAW="$(detox -V 2>/dev/null || true)"
    DETOX_VER="$(printf '%s\n' "$DETOX_VER_RAW" | sed -n 's/[^0-9]*\([0-9]\+\.[0-9]\+\).*/\1/p')"
    if [ -n "$DETOX_VER" ] && ! awk "BEGIN{exit !($DETOX_VER < 3.0)}"; then
        detox_ok=1
    fi
  fi

  if [ "$detox_ok" -eq 0 ]; then
    if [ -n "${DETOX_VER_RAW:-}" ]; then
      echo "Detected detox version '$DETOX_VER_RAW' (need 3.0 or greater)."
    else
      echo "detox not found on this Debian/A314 system."
    fi
    if offer_build_detox; then
      echo "  detox is now available."
    else
      echo "Install Detox 3.0.1 manually with:"
      echo "  sudo apt install -y git autoconf automake bison flex gcc make pkg-config"
      echo "  wget https://github.com/dharple/detox/releases/download/v3.0.1/detox-3.0.1.tar.gz"
      echo "  tar xzf detox-3.0.1.tar.gz"
      echo "  cd detox-3.0.1"
      echo "  ./configure"
      echo "  make"
      echo "  sudo make install"
      echo "  detox -V"
      echo "Or skip detox entirely with --no-detox."
      exit 1
    fi
  fi
fi
fi   # NO_TOOLS_NEEDED

# Error handler to show which command failed
error_handler() {
  local line_no=$1
  local exit_code=$2
  echo
  echo "ERROR: Script failed at line $line_no with exit code $exit_code"
  echo "Last action: $ACTION"
  echo
  exit "$exit_code"
}

# Option parsing (Bash 3.2/macOS compatible)
while [ $# -gt 0 ]; do
  opt_lc="$(printf '%s' "$1" | tr '[:upper:]' '[:lower:]')"
  case "$opt_lc" in
    -h|--help)
      # Never reached in practice: --help anywhere on the line is answered
      # before the tool checks (SHOW_HELP_ONLY, above). There used to be a
      # second, older copy of the help text here, which had drifted from the
      # real one. One help text, one place.
      show_usage_and_exit "${2:-}"
      ;;
    --auto)
      ACTION="auto"
      shift
      ;;
    --update)
      ACTION="update"
      shift
      ;;
    --extract)
      ACTION="extract"
      shift
      ;;
    --merge)
      ACTION="merge"
      shift
      ;;
    --sort)
      ACTION="sort"
      shift
      ;;
    --quick)
      # The old name for --preview-new. Kept working, pointed at the engine.
      ACTION="auto"
      PREVIEW_NEW=1
      shift
      ;;
    --jobs)
      rp_require_option_value "$1" "$#" "${2:-}"
      RP_JOBS_OVERRIDE="$2"; export RP_JOBS_OVERRIDE
      JOBS_OPT="$2"
      shift 2
      ;;
    --preview-new)
      # The modern preview: the engine builds the dated batch of new games
      # and leaves the collection alone. Same lock, drive check, queue and
      # report as an ordinary run.
      ACTION="auto"
      PREVIEW_NEW=1
      shift
      ;;
    --ecs)
      MERGE_OPT="--ecs"
      shift
      ;;
    --aga)
      MERGE_OPT="--aga"
      shift
      ;;
    --rtg)
      MERGE_OPT="--rtg"
      shift
      ;;
    --ecs-laced)
      MERGE_OPT="--ecs-laced"
      shift
      ;;
    --aga-laced)
      MERGE_OPT="--aga-laced"
      shift
      ;;
    --set)
      rp_require_option_value "$1" "$#" "${2-}"
      SET_OPT="$2"
      shift 2
      ;;
    --ffs)
      SORT_OPT="--ffs"
      shift
      ;;
    --pfs|--sfs|--lnfs)
      SORT_OPT="$1"
      shift
      ;;
    -d|--dest)
      rp_require_option_value "$1" "$#" "${2-}"
      DEST_OPT="$2"
      shift 2
      ;;
    --art)
      rp_require_option_value "$1" "$#" "${2-}"
      ART_ORDER_OPT="$2"
      shift 2
      ;;
    --demo-art)
      rp_require_option_value "$1" "$#" "${2-}"
      DEMO_ART_OPT="$2"
      shift 2
      ;;
    --no-detox)
      NO_DETOX=1
      DETOX_EXPLICIT=no
      shift
      ;;
    --detox)
      NO_DETOX=0
      DETOX_EXPLICIT=yes
      shift
      ;;
    --no-amiga-names)
      # Passed to the engine (all.sh), which is where the clean-up runs.
      AMIGA_NAMES_EXPLICIT=no
      shift
      ;;
    --amiga-names)
      AMIGA_NAMES_EXPLICIT=yes
      shift
      ;;
    --sync)
      ACTION="auto"
      shift
      ;;
    --plan)
      ACTION="auto"
      PLAN_ONLY=1
      shift
      ;;
    --rebuild)
      ACTION="auto"
      REBUILD_OPT=1
      shift
      ;;
    --force)
      FORCE_OPT=1
      shift
      ;;
    --report-missing)
      rp_require_option_value "$1" "$#" "${2-}"
      REPORT_MISSING_OPT="$2"
      shift 2
      ;;
    --install-missing-tools)
      shift    # handled before the checks above; nothing more to do here
      ;;
    --check-server)
      exec "$BASH" "$SCRIPT_DIR/update.sh" --check
      ;;
    --doctor)
      shift
      exec "$BASH" "$SCRIPT_DIR/doctor.sh" ${1+"$@"}
      ;;
    --status)
      rp_print_status
      exit 0
      ;;
    --make-copyable)
      # For the A314: see rp_make_copyable. The Amiga program runs this when a
      # copy meets files it can't open.
      echo "Looking for files in build/ that the A314 can't open..."
      if rp_make_copyable "$RP_BUILD_ROOT"/retro "$RP_BUILD_ROOT"/retro_* "$RP_BUILD_ROOT"/new_*; then st=0; else st=4; fi
      echo "$RP_COPYABLE_FIXED file(s) and folder(s) opened up. Their contents were not changed."
      exit "$st"
      ;;
    --check-update)
      rp_check_for_update asked
      if [ "${RP_A314:-0}" = "1" ]; then             # for the window on the Amiga
        echo "@@whdsync-release=$RP_RELEASE,${RP_NEWEST:--}"
      fi
      if [ -z "$RP_NEWEST" ]; then echo "GitHub could not be reached, or did not say what the newest version is."; exit "$RP_EXIT_REMOTE"; fi
      [ "$(rp_version_cmp "$RP_NEWEST" "$RP_RELEASE")" = "1" ] || echo "whdsync $RP_RELEASE is the newest version."
      if [ "$(rp_version_cmp "$RP_NEWEST" "$RP_RELEASE")" = "1" ] && rp_is_interactive; then
        printf 'Install it now? (y/n) [n]: '
        read -r _reply
        case "$_reply" in [Yy]*) exec "$BASH" "$SCRIPT_DIR/start.sh" --update-suite ;; esac
      fi
      exit 0
      ;;
    --update-suite)
      rp_lock_for_stage "start.sh --update-suite"
      rp_update_suite "${2:-}"; st=$?
      rp_lock_release
      exit "$st"
      ;;
    --tidy-install)
      rp_tidy_install
      exit $?
      ;;
    --previous-version)
      rp_lock_for_stage "start.sh --previous-version"
      rp_previous_version; st=$?
      rp_lock_release
      exit "$st"
      ;;
    --test-notify)
      rp_test_notify
      exit $?
      ;;
    --why-build)
      rp_require_option_value "$1" "$#" "${2:-}"
      rp_why_build "$2"
      exit 0
      ;;
    --show-failed)
      rp_show_failed
      exit 0
      ;;
    --why-queued)
      # Read-only: which collections have this archive waiting, and why.
      rp_require_option_value "$1" "$#" "${2:-}"
      rp_why_queued "$2"
      exit $?
      ;;
    --clean-backups)
      # Deleting rollback data is never done by a build; only by asking.
      if [ "${2:-}" = "--yes" ]; then rp_clean_backups --yes; else rp_clean_backups; fi
      exit $?
      ;;
    --support-bundle)
      # A redacted archive of versions, settings, status and recent logs for
      # someone helping you. Nothing private and no game files go in it.
      rp_support_bundle
      exit $?
      ;;
    --retry-failed)
      rp_retry_failed
      exit $?
      ;;
    --why-space)
      rp_why_space
      exit 0
      ;;
    --why-artwork)
      # merge.sh already explains artwork matching; this is just the name
      # people look for, pointed at the same code.
      rp_require_option_value "$1" "$#" "${2:-}"
      exec "$BASH" "$SCRIPT_DIR/merge.sh" --why "$2"
      ;;
    --unlock-stale)
      # Shows who holds the run lock and removes it ONLY when the run that
      # took it is provably gone from this machine. A live lock, or one from
      # another machine, is never removed - it is reported and left alone.
      if [ ! -e "$RP_LOCK_FILE.d" ] && [ ! -f "$RP_LOCK_FILE.info" ]; then
        rp_ok "no lock is in place - nothing to unlock"
        exit 0
      fi
      echo "Run lock"
      echo "  File:     $RP_LOCK_FILE"
      [ -e "$RP_LOCK_FILE.d" ] && echo "  Folder:   $RP_LOCK_FILE.d"
      if [ -f "$RP_LOCK_FILE.info" ]; then
        # One line per fact, so the decision below can be checked by eye.
        echo "  PID:      $(rp_lock_field pid)"
        echo "  Machine:  $(rp_lock_field host)"
        echo "  Started:  $(rp_lock_field started)"
        echo "  Command:  $(rp_lock_field command)"
        _lver="$(rp_lock_field suite_version)"; _lrel="$(rp_lock_field release)"
        echo "  Scripts:  ${_lver:-not recorded (taken by a version before 0.5)}${_lrel:+ (release $_lrel)}"
        echo "  Run id:   $(rp_lock_field run_id)"
      else
        echo "  Held by:  unknown - no record file"
      fi
      _lpid="$(rp_lock_field pid)"; _lhost="$(rp_lock_field host)"
      if [ "$_lhost" != "$RP_LOCK_HOST" ]; then
        rp_warn "that lock was taken on '$_lhost', not on this machine ($RP_LOCK_HOST)"
        rp_info "  Nothing was removed. Check that machine before unlocking by hand."
        exit "$RP_EXIT_CONFIG"
      fi
      if [ -n "$_lpid" ] && rp_lock_owner_alive "$_lpid" "$(rp_lock_field command)"; then
        rp_warn "process $_lpid is still running $(rp_lock_field command | cut -d' ' -f1) - that run is alive, not stale"
        rp_info "  Nothing was removed. Wait for it to finish, or stop it yourself."
        exit "$RP_EXIT_CONFIG"
      fi
      if [ -n "$_lpid" ] && kill -0 "$_lpid" 2>/dev/null; then
        rp_info "  (process $_lpid exists, but it is running something else - the number was reused)"
      fi
      if [ ! -e "$RP_LOCK_FILE.d" ]; then
        rp_info "  There is only a leftover record file; flock itself holds no lock now."
      fi
      if rp_is_interactive; then
        printf 'That run is gone. Remove the lock? [y/N] '
        read -r _reply
        case "$_reply" in [Yy]*) ;; *) echo "Left alone."; exit 0 ;; esac
      fi
      rm -rf "$RP_LOCK_FILE.d"; rm -f "$RP_LOCK_FILE.info"
      rp_ok "stale lock removed - the next run can start"
      exit 0
      ;;
    --skipchk)
      SKIPCHK_OPT=1
      shift
      ;;
    --skip-variant-sort)
      SKIP_VARIANT_SORT_OPT=1
      shift
      ;;
    --refresh-artwork|--overwrite-artwork)
      MERGE_EXTRA_ARGS+=(--refresh-artwork)
      shift
      ;;
    --other-artwork)
      rp_require_option_value "$1" "$#" "${2-}"
      export RP_OTHER_DIR_OVERRIDE="$2"; rp_finish_other_artwork
      shift 2
      ;;
    --other-artwork-use)
      rp_require_option_value "$1" "$#" "${2-}"
      case "$2" in primary|first|fallback|last|no|off|none) ;;
        *) echo "--other-artwork-use takes primary, fallback or no (got '$2')" >&2; exit 4 ;; esac
      export RP_OTHER_USE_OVERRIDE="$2"; rp_finish_other_artwork
      shift 2
      ;;
    --only-missing)
      ONLY_MISSING_OPT=1
      shift
      ;;
    --debug)
      DEBUG_MODE=1
      RP_VERBOSITY=3; RP_DEBUG=1; export RP_VERBOSITY RP_DEBUG; rp_set_colours
      shift
      ;;
    --quiet)
      RP_VERBOSITY=0; export RP_VERBOSITY
      shift
      ;;
    --verbose)
      [ "$RP_VERBOSITY" -lt 2 ] && RP_VERBOSITY=2
      export RP_VERBOSITY
      shift
      ;;
    --color|--colour)
      rp_require_option_value "$1" "$#" "${2-}"
      RP_COLOR="$2"; export RP_COLOR; rp_set_colours
      shift 2
      ;;
    --color=*|--colour=*)
      RP_COLOR="${1#*=}"; export RP_COLOR; rp_set_colours
      shift
      ;;
    --exit)
      exit 0
      ;;
    --skip-update)
      SKIP_UPDATE=1
      shift
      ;;
    --clean)
      CLEAN_OPT=1
      shift
      ;;
    --nothing-new-fallback)
      # Internal only (not in --help): used when --auto's own update.sh call
      # found nothing new. Shows the same interactive menu, but exiting it
      # without a real choice (timeout or blank/0) propagates exit code 2
      # instead of 0, so a caller further up (e.g. all.sh) can still tell
      # "nothing new" apart from "did something" even after this handoff.
      NOTHING_NEW_FALLBACK=1
      shift
      ;;
    *)
      echo "Unknown option: $1"
      exit 4
      ;;
  esac
done
unset opt_lc

# No action word on the command line, but options that only make sense for
# one stage? Then that stage is the action. Without this, options like
#   ./start.sh --aga-laced --refresh-artwork
# fell through to the interactive menu, which looks like the flags were
# ignored - and they were.
if [ -z "$ACTION" ]; then
  if [ "${#MERGE_EXTRA_ARGS[@]}" -gt 0 ] || [ "$ONLY_MISSING_OPT" -eq 1 ] \
     || [ -n "$REPORT_MISSING_OPT" ]; then
    # --refresh-artwork / --only-missing / --report-missing only mean anything
    # to the artwork merge, so that is the action.
    #
    # A BARE variant flag (./start.sh --rtg) deliberately does NOT imply an
    # action: it selects the collection and the menu still chooses what to do
    # with it. That has always been its meaning and scripts rely on it.
    ACTION="merge"
  fi
fi

# If no action was specified via CLI, show interactive menu
if [ -z "$ACTION" ]; then
  echo
  echo "Amiga Retroplay Archive Minimal CLI Dispatcher"
  echo "Version: ${RP_SUITE_VERSION}"
  if [ -n "$MERGE_OPT" ] || [ -n "$SET_OPT" ]; then
    # Otherwise a named variant with no action looks like the flag was ignored.
    echo "Working on: ${MERGE_OPT#--}${SET_OPT:+set $SET_OPT}   (pick what to do with it below)"
  fi
  echo
  rp_print_status short
  echo
  echo "Select an action:"
  echo "  1) Auto (update, extract, merge, sort, clean)"
  echo "  2) Update only"
  echo "  3) Extract only"
  echo "  4) Merge artwork"
  echo "  5) Sort languages"
  echo "  6) Preview the new games (collection left alone)"
  echo "  7) Rebuild from downloaded archives (no update check)"
  echo "  8) Check setup (doctor)"
  echo "  9) Show full status"
  echo " 10) Send a test notification"
  echo "  0) Exit"
  echo

  printf "Enter choice [0-10]: "
  # 3-minute timeout: if this menu is here because --auto's own update.sh
  # found nothing new (NOTHING_NEW_FALLBACK), don't wait forever for a
  # human who isn't there - and propagate that "nothing happened" outcome
  # as exit code 2 (matching update.sh's own convention) rather than a
  # plain 0, so a caller like all.sh can still tell this apart from a run
  # that actually did something.
  if ! read -t 180 -r menu_choice; then
    echo
    echo "No input received within 3 minutes."
    if [ "$NOTHING_NEW_FALLBACK" -eq 1 ]; then
      exit 2
    fi
    echo "Exiting."
    exit 0
  fi

  case "$menu_choice" in
    1)
      ACTION="auto"
      ;;
    2)
      ACTION="update"
      ;;
    3)
      ACTION="extract"
      ;;
    4)
      ACTION="merge"
      ;;
    5)
      ACTION="sort"
      ;;
    6)
      ACTION="auto"
      PREVIEW_NEW=1
      ;;
    7)
      ACTION="auto"
      REBUILD_OPT=1
      ;;
    8)
      exec "$BASH" "$SCRIPT_DIR/doctor.sh"
      ;;
    9)
      rp_print_status
      exit 0
      ;;
    10)
      rp_test_notify
      exit $?
      ;;
    0|"")
      echo "Exiting."
      if [ "$NOTHING_NEW_FALLBACK" -eq 1 ]; then
        exit 2
      fi
      exit 0
      ;;
    *)
      echo "Invalid choice: $menu_choice"
      exit 4
      ;;
  esac
fi

# NOW enable strict mode after parsing options and menu
set -e

# Set error trap
trap 'error_handler ${LINENO} $?' ERR

if [ "$NO_TOOLS_NEEDED" -eq 0 ]; then
# ----- Locale check (advice only) -----
# The same candidate lists extract.sh tries, through the same helper
# (rp_pick_locale), so what is said here is what will actually happen there.
# This used to demand C.UTF-8 and en_US.ISO-8859-1 by name and stop the run
# without them - on a machine with en_GB.UTF-8 and en_GB.ISO-8859-1, which
# extract.sh is perfectly happy with. Neither is a reason to stop any more:
# with no UTF-8 locale extract.sh falls back to C, and with no Latin-1 locale
# it skips that one pass. A few old archives may then extract with mangled
# names, so say so - once, with the fix - and carry on.
if [ "$(uname -s)" != "Darwin" ]; then
  if ! rp_pick_locale "${LANG:-}" en_AU.UTF-8 en_GB.UTF-8 en_US.UTF-8 C.UTF-8 C.utf8 >/dev/null 2>&1; then
    rp_warn "no UTF-8 locale is installed - carrying on with the plain C locale"
    echo "         A few archives with accented filenames may extract with odd names." >&2
    echo "         Fix: ./setup.sh   (or add C.UTF-8 UTF-8 to /etc/locale.gen and run sudo locale-gen)" >&2
  fi
  if ! rp_pick_locale en_AU.ISO-8859-1 en_GB.ISO-8859-1 en_US.ISO-8859-1 >/dev/null 2>&1; then
    rp_warn "no ISO-8859-1 locale is installed - a few old archives may extract with mangled filenames"
    echo "         Fix: ./setup.sh   (or add en_US ISO-8859-1 to /etc/locale.gen and run sudo locale-gen)" >&2
  fi
fi
fi   # NO_TOOLS_NEEDED

# ----- Helper function: Check if subscript exists -----
check_script() {
  local script_path="$1"
  if [ ! -f "$script_path" ]; then
    echo "ERROR: Required script not found: $script_path"
    echo "Script directory: $SCRIPT_DIR"
    exit 1
  fi
}

# ----- Helper function: Run subscript with debug output -----
# Resolves the script name against SCRIPT_DIR so this works no matter what
# directory the caller's shell was in when start.sh was invoked.
run_sub() {
  local script_rel="$1"
  shift
  local script_path="$SCRIPT_DIR/${script_rel#./}"

  if [ "$DEBUG_MODE" -eq 1 ]; then
    echo "[DEBUG] Running: $script_path $*"
  fi

  check_script "$script_path"

  "$BASH" "$script_path" "$@"
}

# Build the merge.sh argument list from whatever the user specified.
#
# NOTE: every one of these ends with `return 0`. Under `set -e`, a bare
# statement like `[ -n "$X" ] && arr+=(...)` makes the *whole function*
# return non-zero whenever that particular test is false - and since these
# are called as plain statements (not inside an `if`), that would abort the
# entire script right there. `return 0` guarantees a clean exit status
# regardless of which of the conditionals above it matched.
#
build_merge_args() {
  merge_args=()
  [ "${#MERGE_EXTRA_ARGS[@]}" -gt 0 ] && merge_args+=("${MERGE_EXTRA_ARGS[@]}")
  [ -n "$MERGE_OPT" ] && merge_args+=("$MERGE_OPT")
  [ -n "$SET_OPT" ] && merge_args+=(--set "$SET_OPT")
  [ -n "$ART_ORDER_OPT" ] && merge_args+=(--art "$ART_ORDER_OPT")
  [ -n "$DEMO_ART_OPT" ] && merge_args+=(--demo-art "$DEMO_ART_OPT")
  [ -n "$DEST_OPT" ] && merge_args+=(-d "$DEST_OPT")
  [ "$ONLY_MISSING_OPT" -eq 1 ] && merge_args+=(--only-missing)
  [ -n "$REPORT_MISSING_OPT" ] && merge_args+=(--report-missing "$REPORT_MISSING_OPT")
  [ "$DEBUG_MODE" -eq 1 ] && merge_args+=(--debug)
  return 0
}

# Build the sort.sh argument list. sort.sh tolerates an empty SORT_OPT.
build_sort_args() {
  sort_args=()
  [ -n "$SORT_OPT" ] && sort_args+=("$SORT_OPT")
  [ -n "$DEST_OPT" ] && sort_args+=(--dest "$DEST_OPT")
  [ "$NO_DETOX" -eq 1 ] && sort_args+=(--no-detox)
  [ "$SKIPCHK_OPT" -eq 1 ] && sort_args+=(--skipchk)
  [ "$SKIP_VARIANT_SORT_OPT" -eq 1 ] && sort_args+=(--skip-variant-sort)
  return 0
}

# Build the extract.sh argument list.
build_extract_args() {
  extract_args=()
  [ -n "$DEST_OPT" ] && extract_args+=(-d "$DEST_OPT")
  [ "$DEBUG_MODE" -eq 1 ] && extract_args+=(--debug)
  return 0
}

# (There used to be a build_quick_args here, and a "quick" action to go with
# it. Both were dead: --quick has run through the engine as --preview-new
# since quick.sh became a compatibility shim, so ACTION was never "quick".)

# Main dispatcher logic
#
# Announce progress as "Step N of TOTAL: scriptname" before running each
# sub-script, so it's clear how far through a multi-script run (like
# --auto's update -> extract -> merge -> sort) things are. TOTAL_STEPS
# depends on which ACTION was chosen - --auto runs 4 sub-scripts, every
# other single action runs exactly 1.
# Standalone --sort / --merge use the retroplay.conf defaults when no option
# was given (--auto passes only what was given explicitly - all.sh applies
# the config itself).
if [ "$ACTION" != "auto" ]; then
  [ -z "$SORT_OPT" ] && SORT_OPT="--$RP_FILESYSTEM"
  # (not for a merge: merge.sh knows the order for each set, e.g. ART_ORDER_RTG)
  [ -z "$ART_ORDER_OPT" ] && [ "$ACTION" != "merge" ] && ART_ORDER_OPT="$RP_ART_ORDER"
  [ -z "$DEMO_ART_OPT" ] && DEMO_ART_OPT="$RP_DEMO_ART_ORDER"
fi

case "$ACTION" in
  auto) TOTAL_STEPS=4 ;;
  *)    TOTAL_STEPS=1 ;;
esac
STEP_NUM=0

run_step() {
  local label="$1"
  shift
  STEP_NUM=$((STEP_NUM + 1))
  echo
  echo "===== Step $STEP_NUM of $TOTAL_STEPS: $label ====="
  run_sub "$@"
}

if [ "$ACTION" = "auto" ]; then
  # --auto (and --rebuild) run through all.sh - the pipeline engine - for
  # this one variant, so single-variant runs get exactly the same
  # protections as the full nightly run: queued downloads, resumable full
  # builds, disk-space checks, version-folder replacement, dated new_ batch
  # folders, the run report and the overlapping-run lock.
  engine_args=()
  case "$MERGE_OPT" in
    --aga|--ecs|--rtg|--aga-laced|--ecs-laced) engine_args+=("$MERGE_OPT") ;;
    *)
      if [ -n "$SET_OPT" ]; then engine_args+=(--set "$SET_OPT")
      # Nothing named: the collections in retroplay.conf (VARIANTS), which is
      # what all.sh builds when it is told nothing. This used to ask for one
      # called "default": a folder build/retro with the ECS artwork, whatever
      # the settings said, and nothing looks for games there. Only with --dest,
      # which takes one collection, and several in the settings, is it still used.
      elif [ -n "$DEST_OPT" ]; then
        # shellcheck disable=SC2086
        set -- $(printf '%s' "$RP_VARIANTS" | tr ',' ' ')
        [ "$#" -eq 1 ] || engine_args+=(--variants default)
      fi ;;
  esac
  [ -n "$DEST_OPT" ] && engine_args+=(--dest "$DEST_OPT")
  [ -n "$ART_ORDER_OPT" ] && engine_args+=(--art "$ART_ORDER_OPT")
  [ -n "$DEMO_ART_OPT" ] && engine_args+=(--demo-art "$DEMO_ART_OPT")
  [ -n "$SORT_OPT" ] && engine_args+=("$SORT_OPT")
  [ "$DETOX_EXPLICIT" = "no" ] && engine_args+=(--no-detox)
  [ "$DETOX_EXPLICIT" = "yes" ] && engine_args+=(--detox)
  [ "$AMIGA_NAMES_EXPLICIT" = "no" ] && engine_args+=(--no-amiga-names)
  [ "$AMIGA_NAMES_EXPLICIT" = "yes" ] && engine_args+=(--amiga-names)
  # --refresh-artwork is collected for the merge stage, and a sync runs that
  # stage inside all.sh - which has always accepted it. It used to stop here,
  # so "./aga.sh --refresh-artwork" built the collection and quietly left
  # every existing picture as it was.
  [ "${#MERGE_EXTRA_ARGS[@]}" -gt 0 ] && engine_args+=("${MERGE_EXTRA_ARGS[@]}")
  [ "$DEBUG_MODE" -eq 1 ] && engine_args+=(--debug)
  [ "$CLEAN_OPT" -eq 1 ] && engine_args+=(--clean)
  [ "$SKIP_UPDATE" -eq 1 ] && engine_args+=(--skip-update)
  [ "$REBUILD_OPT" -eq 1 ] && engine_args+=(--rebuild)
  [ "$FORCE_OPT" -eq 1 ] && engine_args+=(--force)
  [ "$PLAN_ONLY" -eq 1 ] && engine_args+=(--dry-run)
  [ "$PREVIEW_NEW" -eq 1 ] && engine_args+=(--preview-new)
  [ -n "$JOBS_OPT" ] && engine_args+=(--jobs "$JOBS_OPT")

  DELEGATED_AUTO=1
  if "$BASH" ./all.sh "${engine_args[@]}"; then AUTO_EXIT=0; else AUTO_EXIT=$?; fi
  [ "$AUTO_EXIT" -ne 0 ] && echo "Result: $(rp_exit_meaning "$AUTO_EXIT")"

  # Nothing new: offer the menu instead (interactive runs only).
  if [ "$AUTO_EXIT" -eq 2 ] && [ "$NOTHING_NEW_FALLBACK" -eq 0 ] && [ -t 0 ] \
     && [ "${RETROPLAY_ALL_SH:-}" != "1" ]; then
    echo
    echo "Nothing new to process - showing the menu instead."
    fallback_args=(--nothing-new-fallback)
    [ -n "$MERGE_OPT" ] && fallback_args+=("$MERGE_OPT")
    [ -n "$SET_OPT" ] && fallback_args+=(--set "$SET_OPT")
    [ -n "$DEST_OPT" ] && fallback_args+=(--dest "$DEST_OPT")
    [ -n "$ART_ORDER_OPT" ] && fallback_args+=(--art "$ART_ORDER_OPT")
    [ -n "$DEMO_ART_OPT" ] && fallback_args+=(--demo-art "$DEMO_ART_OPT")
    [ "$DETOX_EXPLICIT" = "no" ] && fallback_args+=(--no-detox)
    [ "$DEBUG_MODE" -eq 1 ] && fallback_args+=(--debug)
    exec "$BASH" ./start.sh "${fallback_args[@]}"
  fi

elif [ "$ACTION" = "merge" ]; then
  build_merge_args
  # Nothing named: every collection in the settings that has been built, each
  # with its own artwork. With none of them there, merge.sh explains.
  merge_these=()
  if [ -z "$MERGE_OPT" ] && [ -z "$SET_OPT" ] && [ -z "$DEST_OPT" ] && [ -z "$REPORT_MISSING_OPT" ]; then
    for _v in $(printf '%s' "$RP_VARIANTS" | tr ',' ' '); do
      [ -d "$RP_BUILD_ROOT/retro_$(rp_variant_suffix "$_v")" ] && merge_these+=("$_v")
    done
  fi
  if [ "${#merge_these[@]}" -gt 0 ]; then
    TOTAL_STEPS="${#merge_these[@]}"
    for _v in "${merge_these[@]}"; do
      run_step "merge.sh (retro_$(rp_variant_suffix "$_v"))" ./merge.sh --set "$(rp_variant_suffix "$_v")" \
        -d "$RP_BUILD_ROOT/retro_$(rp_variant_suffix "$_v")" "${merge_args[@]+"${merge_args[@]}"}"
    done
  else
    run_step "merge.sh" ./merge.sh "${merge_args[@]+"${merge_args[@]}"}"
  fi

elif [ "$ACTION" = "update" ]; then
  # Standalone --update: pass update.sh's own exit code straight through
  # rather than letting set -e's crash handler fire for its non-zero-but-
  # not-actually-broken outcomes (2 = nothing new, 3 = wget error) - its
  # own output already explains which case it was.
  if run_step "update.sh" ./update.sh; then
    update_status=0
  else
    update_status=$?
  fi
  exit "$update_status"
elif [ "$ACTION" = "extract" ]; then
  mkdir -p "$RP_DOWNLOAD_ROOT" 2>/dev/null
  build_extract_args
  run_step "extract.sh" ./extract.sh "${extract_args[@]+"${extract_args[@]}"}"
elif [ "$ACTION" = "sort" ]; then
  build_sort_args
  run_step "sort.sh" ./sort.sh "${sort_args[@]+"${sort_args[@]}"}"
else
  echo
  echo "No valid action resolved. Use -h or --help to see available options."
  echo
  exit 1
fi

# ----- Post-run log handling -----

# We never left SCRIPT_DIR (sub-scripts run as child processes, so their own
# internal `cd`s don't affect us) - this is just a defensive re-assertion.
cd "$SCRIPT_DIR" || true

# update.log is a useful standalone record of what was downloaded each run
# (not an error log), so it's handled separately from the error-log
# aggregation below: deleted only if genuinely empty, never merged away.
if [ -e "update.log" ] && [ ! -s "update.log" ]; then
    rm -f -- "update.log"
fi

# Candidate log files: an EXPLICIT list of the specific files the
# sub-scripts are known to produce, rather than a blanket "*.log" glob.
# A glob would also catch things that just happen to live in this same
# directory and end in .log but aren't ours to touch - most notably
# all_cron.log, which install_cron.sh sets up to accumulate cron output
# right here via `>>`; sweeping that into retroerror.log and deleting it
# would silently break the cron log the moment it existed.
mkdir -p "$RP_LOG_ROOT" 2>/dev/null
retro_log="$RP_LOG_ROOT/retroerror.log"
log_files=()
for f in "$RP_LOG_ROOT"/extract_errors.log "$RP_LOG_ROOT"/merge_errors.log "$RP_LOG_ROOT"/sort.log "$RP_LOG_ROOT"/amiga_filename_issues.log; do
    [ -f "$f" ] && log_files+=("$f")
done

# Delete 0‑byte log files and keep non‑empty ones for merging
non_empty_logs=()
for f in "${log_files[@]+"${log_files[@]}"}"; do
    if [ ! -s "$f" ]; then
        rm -f -- "$f"
    else
        non_empty_logs+=("$f")
    fi
done

# Merge remaining logs into retroerror.log with section headers. Under
# all.sh (RETROPLAY_ALL_SH=1), don't truncate first - all.sh resets this
# file once at the very start of its own run, and each variant (aga/ecs/
# rtg) then appends its own section here in turn, so the whole all.sh run
# ends with ONE combined log covering all three variants, rather than
# each variant's start.sh wiping out what the previous variant just wrote.
if [ "${RETROPLAY_ALL_SH:-}" != "1" ] && [ "$DELEGATED_AUTO" -ne 1 ]; then
    : > "$retro_log"
fi
for f in "${non_empty_logs[@]+"${non_empty_logs[@]}"}"; do
    {
        printf '===== %s =====\n' "$(basename "$f")"
        cat "$f"
        printf '\n\n'
    } >> "$retro_log"
done

# Delete the individual logs now that they're consolidated into $retro_log
# (same explicit list as above - never touches all_cron.log or anything
# else that happens to share this directory).
if [ -s "$retro_log" ]; then
  for f in "${log_files[@]+"${log_files[@]}"}"; do
    [ -e "$f" ] || continue
    rm -f -- "$f"
  done
fi

# retroerror.log itself: if this run genuinely had nothing to report, don't
# leave a 0-byte file sitting around.
if [ -e "$retro_log" ] && [ ! -s "$retro_log" ]; then
    rm -f -- "$retro_log"
fi

# Ask user whether to view or delete the error log (default: view) - but
# only if there's actually a terminal to ask on, AND we're not running as
# part of an all.sh pass. Under cron (or any other non-interactive run),
# stdin is closed/redirected, so `read` would return immediately with an
# empty answer, defaulting to "view" and trying to launch `less` with no
# controlling terminal - which fails and, under set -e, would crash the
# whole script right at the finish line even though everything before
# this point genuinely succeeded. Under all.sh specifically, even a
# genuinely attached terminal is skipped deliberately: prompting here
# would stall the pipeline after variant 1 waiting on input before
# variant 2 (ecs.sh) even starts, which defeats the entire point of
# all.sh being able to run straight through unattended.
if [ -s "$retro_log" ]; then
    echo
    echo "Error log has been written to: $retro_log"
    if [ "${RETROPLAY_ALL_SH:-}" = "1" ]; then
        echo "(running as part of all.sh - leaving it in place for review once all variants finish; view it with: less $retro_log)"
    elif [ -t 0 ]; then
        printf "View error log, delete it, or skip? [V/d/s]: "
        read -r log_choice
        case "${log_choice:-V}" in
            [Vv])
                ${PAGER:-less} "$retro_log"
                ;;
            [Dd])
                rm -f -- "$retro_log"
                echo "Error log deleted."
                ;;
            *)
                echo "Leaving error log in place."
                ;;
        esac
    else
        echo "(no terminal attached - leaving it in place; view it with: less $retro_log)"
    fi
fi

exit "$AUTO_EXIT"
