#!/usr/bin/env bash
# retroplay-suite: 2026.12.22.2   (every script in the set must carry the same stamp)
# Remember where the user ran this from, before any cd: retroplay.conf is
# looked for there first (see lib.sh).
RP_INVOKED_FROM="${RP_INVOKED_FROM:-$PWD}"; export RP_INVOKED_FROM
RP_ORIG_ARGS="$*"      # remembered for the lock record and the logs
# Unset variables are a bug (this is how the empty "Operating System:"
# line went unnoticed for so long), and a pipeline reports the first
# failure rather than the last. NOT -e: the pipeline deliberately
# tolerates non-zero from some commands and checks exit codes itself,
# and errexit would turn "3 archives could not be extracted" into
# "the whole build stopped".
set -u -o pipefail
#
# Purpose: Mirrors the Retroplay archives into downloads/, queues what is new,
#   retires superseded versions and tests new downloads.  Options: --dry-run --help
# Run 'update.sh --help' for the authoritative, current list.
#

# Amiga Retroplay - Update Script
#
# WHAT THIS SCRIPT DOES:
#   Mirrors the configured set of WHDLoad/HD_Loaders/JST directories from
#   the Retroplay FTP server, keeping only what's changed since last time
#   (wget --mirror skips anything already up to date). It then works out
#   exactly which files were newly added this run (by diffing a directory
#   listing taken before the download against one taken after), logs each
#   new file with a timestamp to update.log, and prints a per-directory and
#   grand-total count of new files.
#
#   This is the "check for updates" step of the pipeline - it does not
#   extract, merge artwork, or sort anything; that's extract.sh, merge.sh
#   and sort.sh respectively. quick.sh and start.sh --auto both call this
#   script first, before moving on to those later steps.
#
# Requirements: bash, GNU Wget 1.x (not Wget2, which has no FTP)

OS_TYPE="$(uname -s | tr '[:upper:]' '[:lower:]')"
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
# Always work from this script's own directory: the mirrored archive
# folders (HD_Loaders/, JST/, WHDLoad/) and update.log must live next to
# the other scripts, which is where start.sh/quick.sh/extract.sh look for
# them. Without this, running update.sh from another directory would start
# mirroring the whole archive there, and write an update.log that none of
# the other scripts would ever see.
cd "$SCRIPT_DIR" || { echo "ERROR: cannot cd to script directory: $SCRIPT_DIR" >&2; exit 1; }

# Shared helpers (retroplay.conf settings, dependency tracking, pending
# queues, disk-space checks...) live in lib.sh, next to this script.
if [ ! -f "$SCRIPT_DIR/lib.sh" ]; then
    echo "ERROR: lib.sh is missing from $SCRIPT_DIR - it ships with these scripts." >&2
    exit 1
fi
. "$SCRIPT_DIR/lib.sh"
rp_load_config
rp_banner "update.sh"

DRY_RUN=0
CHECK_ONLY=0
CALLED_FROM_ALL="${RP_CHILD:-0}"   # run as one stage of an all.sh pipeline
# A shift loop, not "for _arg in $@": options that take a separate value
# (--color never) need to consume two arguments, which a for loop cannot do.
while [ $# -gt 0 ]; do
    _arg="$1"
    case "$_arg" in
        --dry-run) DRY_RUN=1; shift ;;
        --check)   CHECK_ONLY=1; shift ;;
        --called-from-all) CALLED_FROM_ALL=1; shift ;;
        -h|--help)
            echo "Usage: $(basename "$0") [options]"
            echo
            echo "  Mirrors the Retroplay WHDLoad packs from the FTP server, logs new"
            echo "  files to update.log and queues them for processing."
            echo
            echo "  --dry-run       Ask the server what WOULD be downloaded, without"
            echo "                  downloading anything."
            echo "  --check         Is the server there, and does it let us in? Says why not."
            echo "  --quiet         Errors, warnings and the final result only."
            echo "  --verbose       More detail about each step."
            echo "  --color=MODE    auto (default), always or never. NO_COLOR is honoured."
            echo "  -h, --help      Show this help and exit."
            echo
            echo "  The folders mirrored are MIRROR_DIRS in retroplay.conf; currently:"
            rp_mirror_dirs | sed 's/^/      /'
            echo
            echo "  A download that stalls for DOWNLOAD_TIMEOUT seconds ($RP_DOWNLOAD_TIMEOUT) is given up and"
            echo "  tried again, up to DOWNLOAD_RETRIES ($RP_DOWNLOAD_RETRIES) times. There is no limit on how"
            echo "  long a download that keeps moving may take."
            echo
            echo "Exit codes: 0 = new files, 2 = nothing new, 3 = server/network error,"
            echo "            4 = setup or option problem."
            exit 0 ;;
        *)
            rp_common_opt "$1" "${2-}"; _co=$?
            case "$_co" in
                0) shift; continue ;;
                2) shift 2; continue ;;
            esac
            echo "Unknown option: $_arg (try --help)" >&2; exit 4 ;;
    esac
done
unset _arg _co

# The server's address is no longer written in here: DOWNLOAD_HOSTS and
# DOWNLOAD_PATH (retroplay.conf) say where to go, and section 18 of lib.sh
# has the server's own rules and turns its refusals into plain English.

if [ "$CHECK_ONLY" -eq 1 ]; then
    echo "Asking the Retroplay server for a listing (nothing is downloaded)..."
    if rp_server_check; then echo "Downloads should work."; exit 0; fi
    [ "$RP_DL_KIND" = tool ] && exit 4
    echo "Next: $(rp_download_advice "$RP_DL_KIND")"
    exit 3
fi

# ----- wget dependency check, with an offer to auto-install if missing -----
if ! command -v wget >/dev/null 2>&1; then
    echo "wget is not installed (required to download update archives)."
    # Only offer to install when explicitly asked: a run must not stop at a
    # sudo prompt (see rp_may_install_tools).
    rp_may_install_tools || rp_tool_missing_hint wget
    if [ -t 0 ] && rp_may_install_tools; then
        if [[ "$OS_TYPE" == "darwin" ]]; then
            printf 'Install it now via Homebrew (brew install wget)? [y/N] '
        else
            printf 'Install it now via apt (sudo apt install wget)? [y/N] '
        fi
        read -r reply
        case "$reply" in
            [Yy]*)
                if [[ "$OS_TYPE" == "darwin" ]]; then
                    _had=0; pkg_already_installed brew wget && _had=1
                    brew install wget && [ "$_had" -eq 0 ] && record_installed_dep "brew" "wget"
                else
                    _had=0; pkg_already_installed apt wget && _had=1
                    sudo apt-get update && sudo apt-get install -y wget && [ "$_had" -eq 0 ] && record_installed_dep "apt" "wget"
                fi
                ;;
        esac
    fi
fi
# A missing tool is a setup problem - NOT "nothing new" (exit 2). Being there
# is not enough: Wget2 and BusyBox also answer to "wget" and can't do this job.
WGET="$(rp_find_wget)" || { rp_error "$(rp_wget_problem)"; exit 4; }

# A heads-up, not a hard requirement of THIS script (update.sh only downloads
# WHDLoad/HD_Loaders/JST content) - it is here because if the artwork is
# missing, the later merge.sh step in the same pipeline run will have nothing
# to merge, and saying so now beats discovering it after a long download.
#
# (There used to be a hard-coded required_art_dirs list here as well. It was
# never read - rp_artwork_missing below is the single source of truth for
# which packs are wanted - and it had drifted out of date with the config.)
#
# Artwork check - the same one all.sh uses, so both agree on what is missing.
missing_art="$(rp_artwork_missing | tr '\n' ' ')"
if [ -n "$missing_art" ]; then
    echo "Artwork not installed yet for: $missing_art"
    if [ -x "$SCRIPT_DIR/artwork_sync.sh" ]; then
        echo "  Don't worry - all.sh downloads and installs these before it builds."
        echo "  To do it now:  ./start.sh --artwork-sync        (everything)"
        echo "             or:  ./start.sh --artwork-sync --for aga"
        echo "  Source: $RP_ARTWORK_SOURCE_URL"
    else
        echo "  artwork_sync.sh is missing, so these can't be fetched automatically."
    fi
    echo
fi

# Which server folders are mirrored comes from MIRROR_DIRS in retroplay.conf
# (it used to be a list written into this script, with one entry commented
# out for anyone who wanted it). rp_mirror_dirs has already dropped anything
# that is not a folder under WHDLoad/, HD_Loaders/ or JST/, and lib.sh falls
# back to the default list rather than mirroring nothing.
dirs=()
while IFS= read -r _md; do
    [ -n "$_md" ] && dirs+=("$_md")
done << MIRROR_EOF
$(rp_mirror_dirs)
MIRROR_EOF
unset _md
if [ "${#dirs[@]}" -eq 0 ]; then
    echo "ERROR: MIRROR_DIRS in retroplay.conf names no folder to mirror." >&2
    exit 4
fi
# Remote name for a local directory: "WHDLoad/Games" is published as
# "Commodore_Amiga_-_WHDLoad_-_Games" (spaces to underscores, "/" to "_-_").
remote_dir_for() {
    local t="Commodore_Amiga_-_${1//\//_-_}"
    printf '%s' "${t// /_}"
}

# ------------------------------------------------- talking to the server ---
DL_HOSTS=(); while IFS= read -r _h; do [ -n "$_h" ] && DL_HOSTS+=("$_h"); done << HOSTS_EOF
$(rp_download_hosts)
HOSTS_EOF
unset _h
DL_HOST_IDX=0        # the address in use; stays put once one has worked
DL_STOP=""           # set when it is pointless (or harmful) to ask again this run
DL_LAST_KIND=""; DL_LAST_REASON=""
# --cut-dirs: how many folders deep DOWNLOAD_PATH is, plus the pack's own.
_p="${RP_DOWNLOAD_PATH//[!\/]/}"; CUT_DIRS=$(( ${#_p} + 2 )); unset _p
# With --retr-symlinks wget fetches what a link on the server points to,
# instead of recreating a link that means nothing here. Probed once, as older
# builds lack the option. (Into a variable first: "wget --help | grep -q"
# under pipefail can report failure just because grep stopped reading early.)
WGET_OPTS="-nH --cut-dirs=$CUT_DIRS --tries=2 --waitretry=10 $(rp_wget_limits)"
_help="$("$WGET" --help 2>&1)"
case "$_help" in *--retr-symlinks*) WGET_OPTS="$WGET_OPTS --retr-symlinks" ;; esac
unset _help
[ "$RP_DOWNLOAD_PAUSE" -gt 0 ] && WGET_OPTS="$WGET_OPTS --wait=$RP_DOWNLOAD_PAUSE"

# count_done <log>: archives wget says it has finished writing, so far.
count_done() { grep -ciE -- '-> ".*\.(lha|lzx|zip)" \[' "$1" 2>/dev/null; }

# show_progress <log> <label> <seconds since anything happened>
# One line saying what wget is doing right now, read from its own log. It
# always says SOMETHING: connecting, logging in and reading a hundred folder
# listings used to look exactly like a script that had hung.
show_progress() {
    local n f what
    n="$(count_done "$1")"; f="$(grep -c '^--> LIST' "$1" 2>/dev/null)"
    what="$(tail -n 60 "$1" 2>/dev/null | tr -d '\r' | awk '
        /^--> USER/ { w = "logging in" }
        /^230/      { w = "logged in" }
        /^--> CWD/  { x = $0; sub(/\/$/, "", x); sub(/.*\//, "", x); w = (length(x) < 9) ? "reading " x : "reading folders" }
        /^--> RETR/ { w = "downloading" }
        END { print w }')"
    [ -n "$what" ] || { if [ "${f:-0}" -gt 0 ]; then what="working"; else what="connecting"; fi; }
    [ "${n:-0}" -gt 0 ] && what="$n downloaded, $what"
    [ "$3" -ge 10 ] && what="$what, waiting ${3}s"
    printf '\r%-*s | %-34.34s' "$maxlen" "$2" "$what"
}

# wget_once <log> <label> <url> <extra options...>  (in the current folder)
# wget runs in the background so that the line on screen can move while it
# works, and so that Ctrl-C is acted on at once. Its exit status comes back
# through a file: bash 3.2 (macOS) can forget a finished background job, and
# `wait` then answers 127 for a download that worked. LANGUAGE=C keeps wget's
# messages in English, which is what rp_download_diagnose reads; it does not
# affect file names.
wget_once() {
    local log="$1" label="$2" url="$3" pid st size last="" t0=$SECONDS ticks=0; shift 3
    rm -f "$log.st"
    # shellcheck disable=SC2086
    ( LANGUAGE=C "$WGET" -nv -S -a "$log" --mirror -np $WGET_OPTS ${1+"$@"} "$url" > /dev/null 2>&1
      echo "$?" > "$log.st" ) 9>&- &
    pid=$!
    if [ -t 1 ] && ! rp_quiet; then
        while [ ! -s "$log.st" ] && kill -0 "$pid" 2>/dev/null; do
            if [ $((ticks % 20)) -eq 0 ]; then
                size="$(wc -c < "$log" 2>/dev/null | tr -d ' ')"
                [ "$size" = "$last" ] || { last="$size"; t0=$SECONDS; }
                show_progress "$log" "$label" "$((SECONDS - t0))"
            fi
            rp_short_sleep; ticks=$((ticks + 1))
        done
    fi
    wait "$pid" 2>/dev/null
    st="$(cat "$log.st" 2>/dev/null)"; rm -f "$log.st"
    case "$st" in ''|*[!0-9]*) return 1 ;; esac
    return "$st"
}

# server_get <log> <label> <folder on the server> <extra wget options...>
# One folder, from whichever address works, with the retries that make sense
# for what went wrong:
#   banned      stop at once, and don't ask about the other folders either
#   busy        wait, same address (the other one shares the limit)
#   full        the next address, then wait and go round again, more patiently
#               than for anything else: a place comes free when someone finishes
#   dns/connect/data/login   the next address; when all have failed, wait and go
#               round again (login: don't - it will not change)
#   transfer    wait, same address; wget skips what already arrived
#   path        no retry: it will not appear by asking again
# Returns wget's status. DL_HOST is the address used.
server_get() {
    local log="$1" label="$2" folder="$3" attempt=1 tried=1 st tries nhosts="${#DL_HOSTS[@]}"; shift 3
    while :; do
        DL_HOST="${DL_HOSTS[$DL_HOST_IDX]}"
        [ "$DRY_RUN" -eq 1 ] || same_dates_for_host "$folder" "$DL_HOST"
        [ -s "$log.try" ] && cat "$log.try" >> "$log"      # left by an interrupted run
        : > "$log.try"
        wget_once "$log.try" "$label" "$(rp_download_url "$DL_HOST" "$folder")" ${1+"$@"}; st=$?
        cat "$log.try" >> "$log"
        rp_download_diagnose "$st" "$log.try"; rm -f "$log.try"
        # Of the addresses tried this time round, the most telling answer is
        # the one that is reported and that decides how patient to be.
        if [ "$tried" -eq 1 ] || [ "$(rp_download_rank "$RP_DL_KIND")" -gt "$(rp_download_rank "$DL_LAST_KIND")" ] || [ "$RP_DL_KIND" = ok ]; then
            DL_LAST_KIND="$RP_DL_KIND"; DL_LAST_REASON="$DL_HOST: $RP_DL_REASON"
        fi
        tries="$RP_DOWNLOAD_RETRIES"; [ "$DL_LAST_KIND" = full ] && tries=$((tries * 2))
        case "$RP_DL_KIND" in
            ok|path) return "$st" ;;
            banned) DL_STOP=1; return "$st" ;;
            dns|connect|data|login|full)
                if [ "$tried" -lt "$nhosts" ]; then
                    DL_HOST_IDX=$(( (DL_HOST_IDX + 1) % nhosts )); tried=$((tried + 1))
                    printf '\r%-*s | %s - trying %s\n' "$maxlen" "$label" "$DL_HOST: $RP_DL_REASON" "${DL_HOSTS[$DL_HOST_IDX]}"
                    continue
                fi
                if [ "$DL_LAST_KIND" = login ] || [ "$attempt" -ge "$tries" ]; then DL_STOP=1; return "$st"; fi
                DL_HOST_IDX=$(( (DL_HOST_IDX + 1) % nhosts )); tried=1 ;;
            *)
                if [ "$attempt" -ge "$RP_DOWNLOAD_RETRIES" ]; then
                    [ "$RP_DL_KIND" = busy ] && DL_STOP=1
                    return "$st"
                fi ;;
        esac
        attempt=$((attempt + 1))
        printf '\r%-*s | %s - trying again in %ds (%d of %d)\n' "$maxlen" "$label" "$DL_LAST_REASON" "$(( (attempt - 1) * ${RP_RETRY_WAIT:-30} ))" "$attempt" "$tries"
        sleep $(( (attempt - 1) * ${RP_RETRY_WAIT:-30} ))
    done
}

# same_dates_for_host <server folder> <host>   (in the local folder)
# wget fetches a file again when the server's copy is a different size OR has
# a later date. The mirror's dates need not match the main server's, so the
# first visit to a different address could download the entire collection
# again - thousands of files, and a certain ban. When the address differs
# from last time, what is here is stamped "now", which leaves only a changed
# size (a real change, or a part-file) as a reason to fetch it again.
same_dates_for_host() {
    local rec="$RP_STATE_DIR/download_host/$1"
    [ "$(cat "$rec" 2>/dev/null)" = "$2" ] && return 0
    find . -type f \( -iname '*.lha' -o -iname '*.lzx' -o -iname '*.zip' \) -exec touch {} + 2>/dev/null
    mkdir -p "$RP_STATE_DIR/download_host" 2>/dev/null
    printf '%s\n' "$2" | rp_atomic_write "$rec"
}

# Width of the "Checking for updates in: ..." column.
maxlen=0
for dir in "${dirs[@]}"; do
    msg="Checking for updates in: $dir"
    [ ${#msg} -gt "$maxlen" ] && maxlen=${#msg}
done

# say_why: the last failure and what to do about it; also kept for all.sh's
# report, the notification and --status.
say_why() {
    echo "  Why:  $DL_LAST_REASON" >&2
    echo "  Next: $(rp_download_advice "$DL_LAST_KIND")" >&2
    [ "$DRY_RUN" -eq 1 ] && return 0
    rp_state_init
    printf 'time=%s\nkind=%s\nreason=%s\nadvice=%s\n' "$(rp_ts)" "$DL_LAST_KIND" "$DL_LAST_REASON" \
        "$(rp_download_advice "$DL_LAST_KIND")" | rp_atomic_write "$RP_STATE_DIR/last_download_error"
}

# The one connection we are allowed may already be in use on this machine - by
# a wget left behind when an earlier run was killed, usually. Say so now; the
# server would only answer "maximum number of connections". (This run holds the
# run lock or changes nothing, so it cannot be a build that is still working.)
if _pid="$(rp_other_download)"; then
    DL_LAST_KIND=busy
    DL_LAST_REASON="a download from this server is already running on this machine (process $_pid)"
    rp_error "$DL_LAST_REASON"
    echo "  If it is left over from a run you stopped:  kill $_pid" >&2
    say_why
    exit 3
fi
unset _pid

# list_files: "ls -l" style lines on stdin -> "<size><TAB><name>" for archives.
# Finds the date (Nov 14 2023 / Nov 14 09:30) and takes the number before it
# and the name after it, so it does not care how many columns come first.
list_files() {
    tr -d '\r' | awk -v pre="$1" '
        /^-/ && match($0, / [A-Z][a-z][a-z] +[0-9]+ +([0-9]+:[0-9]+|[0-9][0-9][0-9][0-9]) /) {
            name = substr($0, RSTART + RLENGTH); n = split(substr($0, 1, RSTART - 1), f, " ")
            if (tolower(name) ~ /\.(lha|lzx|zip)$/) printf "%s\t%s%s\n", f[n], pre, name
        }'
}

if [ "$DRY_RUN" -eq 1 ]; then
    echo "Dry run: asking the server what would be downloaded (nothing is changed)."
    echo
    # wget fetches the folder listings and nothing else (-A with a name no
    # file has), over one connection per folder. This used to open a new
    # connection for every letter - well over a hundred in a few seconds, on
    # a server that allows one at a time and bans clients that look like bots.
    dry_tmp="$(mktemp -d "${TMPDIR:-/tmp}/whdsync_plan.XXXXXX")" || exit 4
    trap 'rp_reap_children; rm -rf -- "$dry_tmp"' EXIT
    trap 'exit 130' INT TERM
    dry_total=0; dry_kb=0; dry_failed=0
    for dir in "${dirs[@]}"; do
        if [ -n "$DL_STOP" ]; then printf '  %-20s not asked\n' "$dir"; continue; fi
        rm -rf -- "$dry_tmp/l"; mkdir -p "$dry_tmp/l"
        cd "$dry_tmp/l" || exit 4
        : > "$dry_tmp/log"
        if ! server_get "$dry_tmp/log" "  $dir" "$(remote_dir_for "$dir")" -A '.no-such-file' > "$dry_tmp/out"; then
            printf '  %-20s could not be read\n' "$dir"
            say_why; dry_failed=1; continue
        fi
        find . -name .listing | while IFS= read -r l; do
            l="${l#./}"; list_files "$dir/${l%.listing}" < "$l"
        done | sort > "$dry_tmp/remote"
        if [ -d "$RP_DOWNLOAD_ROOT/$dir" ]; then
            ( cd "$RP_DOWNLOAD_ROOT" && LC_ALL=C find -H "$dir" -type f -exec ls -ln {} + ) | list_files "" | sort > "$dry_tmp/local"
        else : > "$dry_tmp/local"; fi
        # On the server but not here with that name AND size: new or changed.
        comm -23 "$dry_tmp/remote" "$dry_tmp/local" > "$dry_tmp/want"
        n="$(grep -c . "$dry_tmp/want")"; kb="$(awk -F'\t' '{ s += $1 } END { printf "%d", s / 1024 }' "$dry_tmp/want")"
        printf '  %-20s %d to download (%d MB) of %d on the server\n' "$dir" "$n" "$(( kb / 1024 ))" "$(grep -c . "$dry_tmp/remote")"
        cut -f2 "$dry_tmp/want" | head -5 | sed 's/^/      /'
        [ "$n" -gt 5 ] && echo "      ...and $((n - 5)) more"
        dry_total=$((dry_total + n)); dry_kb=$((dry_kb + kb))
    done
    cd "$SCRIPT_DIR" || exit 4
    echo
    echo "Would download $dry_total file(s), $(( dry_kb / 1024 )) MB."
    [ "$dry_failed" -eq 1 ] && exit 3
    [ "$dry_total" -eq 0 ] && exit 2
    exit 0
fi

# Folders built by older versions of these scripts are adopted now, so
# anything downloaded below gets queued for them too.
rp_migrate_layout
# Everything below works inside the downloads folder, so paths recorded in
# update.log and in the queues stay WHDLoad/... exactly as before.
# Run by hand? Then this is the run, and it takes the same lock all.sh uses,
# so a download pass cannot overlap a nightly build that is already going.
rp_lock_for_stage "update.sh ${RP_ORIG_ARGS:-}"
# However this ends: stop wget, tidy the work files, let go of the lock.
cleanup_update() {
    local st=$?
    trap - EXIT INT TERM
    rp_reap_children
    ( cd "$RP_DOWNLOAD_ROOT" 2>/dev/null && rm -f before.txt after.txt wget_done.txt new_list.txt new_list.tmp \
        bad.txt gone.txt exempt_add.txt folder_archives.txt retire.txt )
    rp_lock_release
    exit "$st"
}
trap cleanup_update EXIT
trap 'printf "\n"; rp_warn "interrupted - finished downloads are kept, the next run carries on from here"; exit 130' INT TERM
mkdir -p "$RP_DOWNLOAD_ROOT" || exit 4
cd "$RP_DOWNLOAD_ROOT" || exit 4
rp_restore_state_if_lost
rp_adopt_configured_variants

SECONDS=0
mkdir -p "$RP_LOG_ROOT" 2>/dev/null
logfile="$RP_LOG_ROOT/update.log"
: > "$logfile"
failed_dirs=()
total_new_files=0   # grand total across every directory, printed in the final summary
pruned_count=0      # superseded archives removed (see loop below for the logic)

# One pass per configured directory: mirror it from the remote FTP server,
# then diff the file list from before/after that mirror to find out what's
# genuinely new (wget's own mirror mode doesn't tell us this directly).
first_dir=1
for dir in "${dirs[@]}"
do
    # A moment for the server to notice the last connection has closed: it
    # counts it until then, and only one is allowed.
    [ "$first_dir" -eq 1 ] || [ "${RP_RETRY_WAIT:-30}" -eq 0 ] || [ -n "$DL_STOP" ] || sleep 2
    first_dir=0
    # Banned, or no address answers: asking about the rest gets nowhere, and
    # for a ban it makes things worse.
    if [ -n "$DL_STOP" ]; then
        printf '%-*s | not checked\n' "$maxlen" "Checking for updates in: $dir"
        failed_dirs+=("$dir"); continue
    fi
    mkdir -p "$dir" > /dev/null || exit 1

    # Print padded initial progress message before download
    printf "%-${maxlen}s" "Checking for updates in: $dir"

    # Snapshot of what's already on disk, BEFORE downloading anything, so
    # we can later tell "already had it" apart from "wget just fetched it".
    # It is kept in the state folder until everything found has been queued.
    # A run cut short in between (Ctrl-C, a reboot, a power cut) leaves it
    # there, and the next run compares against IT: otherwise archives that had
    # already arrived would look like old ones, and never reach a collection.
    snap="$RP_STATE_DIR/mirror/${dir//\//_-_}"
    mkdir -p "$RP_STATE_DIR/mirror" || exit 4
    if [ ! -f "$snap.before" ]; then
        rm -f "$snap.log" "$snap.log.try"
        find -H "$dir" -type f | sort | rp_atomic_write "$snap.before"
    fi
    sort "$snap.before" > before.txt

    pushd "$dir" > /dev/null || exit 1

    # The remote WHDLoad pack path mirrors our local directory name, just
    # with spaces turned to underscores and a "Commodore_Amiga_-_" prefix,
    # and "/" swapped for "_-_" (e.g. "WHDLoad/Games" -> ..._-_WHDLoad_-_Games).
    dirpath="$(remote_dir_for "$dir")"

    # --mirror recurses and only re-fetches files that changed on the
    # server (by size/date), so re-running this is safe and cheap when
    # nothing new has been published. -nH/--cut-dirs keep the local layout
    # flat instead of recreating the remote path. The log has one line per
    # file wget finished writing: that tells us which files are new OR were
    # re-published under the same name - and which ones actually completed.
    # DOWNLOAD_TIMEOUT is wget's stall limit, not a cap on the whole mirror,
    # which on a first run legitimately takes hours. Retries: server_get.
    dl_log="$snap.log"             # carried on from, after an interrupted run
    touch "$dl_log"
    server_get "$dl_log" "Checking for updates in: $dir" "$dirpath"
    wget_status=$?

    popd > /dev/null || exit 1

    # Belt to --retr-symlinks' braces: whatever the mirror produced, no link
    # under downloads/ may point outside it. Extraction follows links, so one
    # pointing at $HOME or / is how a mirror becomes a write outside the
    # collection. Runs per directory, so a link is gone before anything reads it.
    rp_prune_escaping_symlinks "$RP_DOWNLOAD_ROOT/$dir"

    # Snapshot again AFTER downloading, so the before/after diff below
    # shows exactly what the mirror added.
    find -H "$dir" -type f | sort > after.txt

    # `comm -13` prints lines that are ONLY in the second file (after.txt),
    # i.e. genuinely new since the "before" snapshot - exactly the files
    # this run added, regardless of how many already existed.
    # Files wget reports as completely written (relative to the scripts' folder).
    # The folder is put in front by awk from the environment, not by sed: "&"
    # is special in a sed replacement, and "Beta & Unreleased" has one.
    sed -n 's/.* -> "\([^"]*\)" \[.*/\1/p' "$dl_log" | sed 's|^\./||' | grep -v '\.listing$' \
        | PRE="$dir/" awk '{ print ENVIRON["PRE"] $0 }' | sort -u > wget_done.txt
    if [ "$wget_status" -eq 0 ]; then
        # New files (listing diff) plus anything re-published under the same name.
        { comm -13 before.txt after.txt; cat wget_done.txt; } | sort -u > new_list.txt
    else
        # The transfer failed part-way: trust only files wget confirmed as
        # complete. A partial file is re-downloaded - and queued - next run.
        cp wget_done.txt new_list.txt
    fi

    # Guard: files clearly arrived but wget's log yielded nothing readable
    # (e.g. a different wget version's log format). New files are still
    # found from the listing, but re-published ones could be missed - say so.
    # Archives only: wget leaves its .listing index files in every folder, and
    # they used to be counted, logged and queued as if they were new games.
    grep -iE '\.(lha|lzx|zip)$' new_list.txt > new_list.tmp; mv new_list.tmp new_list.txt
    comm_n="$(comm -13 before.txt after.txt | grep -ciE '\.(lha|lzx|zip)$')"
    done_n="$(grep -c . wget_done.txt)"
    if [ "$wget_status" -eq 0 ] && [ "${comm_n:-0}" -gt 0 ] && [ "${done_n:-0}" -eq 0 ]; then
        echo "$(date '+%Y-%m-%d %H:%M:%S') WARNING: couldn't read wget's download log - files re-published under the same name may be missed" >> "$logfile"
        [ -n "${wget_log_warned:-}" ] || echo "Warning: couldn't read wget's download log (a different wget version?) - re-published files may be missed." >&2
        wget_log_warned=1
    fi

    # Test new downloads straight away, so a corrupt one is fetched again in
    # THIS run rather than failing extraction for several nights first.
    # VERIFY_DOWNLOADS: yes, no, or auto (= only batches of up to 100 files,
    # so a huge first download isn't slowed down - extraction checks those).
    verify_n="$(grep -c . new_list.txt)"; verify_n="${verify_n:-0}"
    if [ "$verify_n" -gt 0 ] && { [ "$RP_VERIFY_DOWNLOADS" = "yes" ] || { [ "$RP_VERIFY_DOWNLOADS" = "auto" ] && [ "$verify_n" -le 100 ]; }; }; then
        : > bad.txt
        while IFS= read -r nf; do
            [ -f "$nf" ] || continue
            rp_test_archive "$nf" || { printf '%s\n' "$nf" >> bad.txt; rm -f "$nf"; }
        done < new_list.txt
        if [ -s bad.txt ]; then
            sed "s|^|$(date '+%Y-%m-%d %H:%M:%S') CORRUPT download, fetching it again: |" bad.txt >> "$logfile"
            pushd "$dir" > /dev/null || exit 1
            server_get "$dl_log" "Checking for updates in: $dir" "$dirpath" || true
            popd > /dev/null || exit 1
            : > gone.txt
            while IFS= read -r nf; do
                if [ ! -f "$nf" ]; then
                    printf '%s\n' "$nf" >> gone.txt       # re-download failed: next run
                elif rp_test_archive "$nf"; then
                    echo "$(date '+%Y-%m-%d %H:%M:%S') re-downloaded OK: $nf" >> "$logfile"
                else
                    # Corrupt again - likely corrupt on the server. Kept and
                    # queued: extraction retries it and reports it by name.
                    echo "$(date '+%Y-%m-%d %H:%M:%S') STILL CORRUPT after re-downloading (server copy?): $nf" >> "$logfile"
                fi
            done < bad.txt
            if [ -s gone.txt ]; then
                grep -vxF -f gone.txt new_list.txt > new_list.tmp || true
                mv new_list.tmp new_list.txt
            fi
            rm -f gone.txt
        fi
        rm -f bad.txt
    fi
    # Everything below works on the whole batch at once - one timestamp, one
    # queue update and one retirement pass per folder - instead of several
    # processes per archive (a first download of thousands of archives used
    # to take minutes here; on a Pi Zero much longer).
    grep -v '^$' new_list.txt > new_list.tmp 2>/dev/null; mv new_list.tmp new_list.txt
    new_files="$(grep -c . new_list.txt 2>/dev/null)"; new_files="${new_files:-0}"
    if [ "$new_files" -gt 0 ]; then
        ts="$(date '+%Y-%m-%d %H:%M:%S')"
        sed "s|^|$ts |" new_list.txt >> "$logfile"

        # Queue them for every finished output folder; each stays queued
        # until that folder has actually absorbed it (see lib.sh).
        rp_queue_new_archives new_list.txt

        # Came back after being quarantined? Then the server still offers it:
        # exempt it from pruning, so it isn't re-downloaded and retired again
        # every run.
        exempt_file="$(rp_prune_exempt_file)"
        : > exempt_add.txt
        while IFS= read -r nf; do
            set -- old/*/"$nf"
            if [ -e "$1" ] && ! grep -qxF "$nf" "$exempt_file" 2>/dev/null; then
                printf '%s\n' "$nf" >> exempt_add.txt
                echo "$ts KEPT (server still offers it, no longer pruned): $nf" >> "$logfile"
            fi
        done < new_list.txt
        if [ -s exempt_add.txt ]; then
            rp_state_init
            { cat "$exempt_file" 2>/dev/null; cat exempt_add.txt; } | rp_atomic_write "$exempt_file"
        fi

        # Retire superseded archives. An archive is only an older version of
        # a new one when their names are IDENTICAL apart from the version
        # field AND its version is strictly lower (1.10 > 1.9 > 1.1) - so
        # _AGA / _CD32 / _HD / _68040 releases of a game are separate files
        # and never touched. Retired archives are quarantined in old/.
        sed 's|/[^/]*$||' new_list.txt | sort -u | while IFS= read -r gd; do
            find -H "$gd" -maxdepth 1 -type f \( -iname "*.lha" -o -iname "*.lzx" -o -iname "*.zip" \) 2>/dev/null
        done > folder_archives.txt
        : > "$exempt_file.check"; [ -f "$exempt_file" ] && cp "$exempt_file" "$exempt_file.check"
        rp_find_superseded "$exempt_file.check" new_list.txt folder_archives.txt > retire.txt
        rm -f "$exempt_file.check"
        while IFS="$(printf '\t')" read -r old_archive old_ver new_ver new_path; do
            [ -f "$old_archive" ] || continue
            q_dest="old/$(date '+%Y-%m-%d')/$old_archive"
            mkdir -p "${q_dest%/*}"
            if mv "$old_archive" "$q_dest"; then
                echo "$ts QUARANTINED (v$old_ver superseded by v$new_ver $new_path): $old_archive -> $q_dest" >> "$logfile"
                pruned_count=$((pruned_count + 1))
            fi
        done < retire.txt
        rm -f exempt_add.txt folder_archives.txt retire.txt
    fi

    # A failed wget with 0 "new files" looks identical to "already up to
    # date" unless we check its exit status - report the failure instead
    # of silently moving on.
    if [ "$wget_status" -ne 0 ]; then
        printf '\r%-*s | FAILED - %s\n' "$maxlen" "Checking for updates in: $dir" "$DL_LAST_REASON"
        failed_dirs+=("$dir")
        fail_kind="$DL_LAST_KIND"; fail_reason="$DL_LAST_REASON"
    else
        # Move cursor to start of line and re-print with count, lined up
        printf "\r%-${maxlen}s | %-34s\n" "Checking for updates in: $dir" "$new_files new files"
        total_new_files=$((total_new_files + new_files))
    fi

    rm -f before.txt after.txt wget_done.txt new_list.txt "$snap.before" "$dl_log"
done

# Quarantine folders (one per day) are deleted after OLD_ARCHIVE_DAYS days.
if [ -d old ]; then
    find old -mindepth 1 -maxdepth 1 -type d -mtime +"$RP_OLD_ARCHIVE_DAYS" \
        -exec rm -rf {} + 2>/dev/null
fi

# Format elapsed time: hours:minutes:seconds
hh=$((SECONDS/3600))
mm=$(((SECONDS%3600)/60))
ss=$((SECONDS%60))

# Exit code carries the outcome for a calling script (e.g. start.sh --auto)
# to react to, since these three cases call for different next steps:
#   3 = a wget error occurred - stop, don't trust "0 new" as meaningful,
#       and don't continue into extract/merge/sort.
#   2 = genuinely nothing new anywhere, no errors - nothing to process.
#   0 = at least one new file was found - proceed as normal.
# wget failures are checked FIRST and take priority over the "nothing new"
# case: a failed check means "0 new" there isn't trustworthy information,
# not a confirmed up-to-date state.
if [ "${#failed_dirs[@]}" -gt 0 ]; then
    echo
    echo "ERROR: ${#failed_dirs[@]} of ${#dirs[@]} folder(s) could not be checked:" >&2
    printf '  %s\n' "${failed_dirs[@]}" >&2
    DL_LAST_KIND="$fail_kind"; DL_LAST_REASON="$fail_reason"
    say_why
    echo "  Nothing you have was changed. To build from what is already downloaded:" >&2
    echo "    ./all.sh --skip-update" >&2
    exit 3
fi

rm -f "$RP_STATE_DIR/last_download_error"       # every folder was reached

if [ "$total_new_files" -eq 0 ]; then
    echo
    echo "No new archives available for download.  If you only want to merge"
    echo "artwork/sort your archive, then try:"
    echo
    echo "start.sh - will give you a menu of options"
    echo "merge.sh - merge artwork only"
    echo "sort.sh  - sort your archive into categories"
    echo
    echo "Have a nice day :)"
    exit 2
fi

rp_child_result "stage=update" "status=ok" "seconds=$SECONDS" \
    "new_archives=$total_new_files" "retired=$pruned_count"
echo
echo "Total new files across all directories: $total_new_files"
if [ "$pruned_count" -gt 0 ]; then
    echo "Superseded archives moved to old/: $pruned_count (see $logfile; kept for $RP_OLD_ARCHIVE_DAYS days)"
fi
printf "Elapsed time: %02d:%02d:%02d\n" "$hh" "$mm" "$ss"
# $logfile is already a full path; it used to be glued onto its own folder.
echo "See $logfile for details"
exit 0
