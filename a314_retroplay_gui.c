/*
 * a314_retroplay_gui.c - whdsync front end for the Amiga side of an A314
 *
 * Runs the whdsync scripts on the Raspberry Pi from a window on the Amiga,
 * shows what they print as it happens, and can copy the finished games
 * across.
 *
 * REQUIREMENTS
 *   Any Amiga with an A314 (or its software on a PiStorm), running
 *   Workbench 1.3, 2.0, 2.1, 3.0, 3.1, 3.5, 3.9 or 3.2.x. Nothing else: no
 *   MUI, no extra libraries. The window draws its own controls with calls
 *   that have been in the Kickstart ROM since 1.2, and takes the newer ones
 *   (the 3D colours of your palette, the ASL drawer requester, public
 *   screens) only after checking that the system has them. Every such call
 *   is behind "if (v36)"; tests/run_tests.sh checks that.
 *   It fits a 640 x 200 screen, and uses the extra room of a bigger one.
 *
 * WHAT IT DOES
 *   Simple         Build all, RTG, AGA or ECS with the settings in
 *                  retroplay.conf; check the download server; a page of
 *                  tools. Press Start.
 *   Advanced       Tick "Advanced" (bottom left): every task and option
 *                  start.sh has, and every everyday setting. "Save settings"
 *                  writes them to retroplay.conf in this program's folder.
 *   Tooltips       Rest the pointer on anything for a moment, or press Help.
 *
 * WHERE TO PUT IT
 *   In the whdsync main folder on the Pi share - the folder holding
 *   artwork/, build/ and downloads/ (for example PI0:whdsync). Then "Save
 *   settings" writes the retroplay.conf the scripts read, and the other
 *   folders are found without setting anything. Anywhere else works too:
 *   set the folders on the Set-up page.
 *
 * HOW A RUN REACHES THE PI
 *   <Pi command> python3 <scripts folder>/a314_run.py <script> <options>
 *   "Pi command" is whatever runs a Pi program from the Amiga shell - the
 *   A314 "pi" command by default.
 *
 *   The pi command insists on a console: it reads pr_CIS, refuses to start
 *   if that is not interactive, asks it for raw mode and waits on it for
 *   key presses. So this program IS the console it talks to. The two file
 *   handles given to the shell point at a message port of our own, and
 *   RunPackets() below answers the DOS packets that arrive there. What the
 *   Pi prints is shown the moment it is written, no temporary file is
 *   needed, and Stop can "type" Ctrl-C, which interrupts the run on the Pi
 *   itself. The same packets have worked since AmigaDOS 1.2.
 *   Every run has its own console (struct Con). One that will not end is let
 *   go of: its console goes on answering it, while the window is free again.
 *
 *   Mount Pi first sees whether the Pi answers, because the A314's file
 *   system gives up for good when it is mounted too early, and then hands the
 *   Amiga's own Mount command the entry it finds, or one made here.
 *
 *   The pi command always ends with return code 0, whatever happened on the
 *   Pi. a314_run.py therefore prints the script's real exit code as its last
 *   line, which is read here and not shown.
 *
 * BUILDING
 *   amiga/build.sh builds the A314RetroplayGUI supplied with Debian's
 *   m68k-linux-gnu-gcc and the NDK 3.x includes; see that file. With an
 *   Amiga compiler (these lines are not what the supplied one was made with):
 *   vbcc:   vc +kick13 -O2 a314_retroplay_gui.c -lamiga -o A314RetroplayGUI
 *   SAS/C:  sc DATA=FAR a314_retroplay_gui.c LINK LIB lib:amiga.lib
 *              TO A314RetroplayGUI
 *   gcc:    m68k-amigaos-gcc -O2 -mcrt=nix13 a314_retroplay_gui.c
 *              -o A314RetroplayGUI
 *
 *   Written in plain C89: no // comments, no compound literals, no snprintf.
 *   All string handling goes through the bounded helpers below;
 *   tests/run_tests.sh compiles this file on the build machine and runs
 *   those, the settings code and the command lines it builds.
 *
 * Copyright (c) 2025-2026 Craziazkowboi and whdsync contributors
 * License: MIT - see LICENSE
 */

#include <exec/types.h>
#include <exec/memory.h>
#include <exec/ports.h>
#include <exec/io.h>
#include <exec/libraries.h>
#include <devices/timer.h>
#include <devices/inputevent.h>
#include <dos/dos.h>
#include <dos/dosextens.h>
#include <dos/filehandler.h>
#include <dos/dostags.h>
#include <graphics/gfxbase.h>
#include <graphics/gfxmacros.h>
#include <graphics/displayinfo.h>
#include <graphics/rastport.h>
#include <graphics/text.h>
#include <intuition/intuition.h>
#include <intuition/intuitionbase.h>
#include <intuition/screens.h>
#include <libraries/asl.h>
#include <utility/tagitem.h>
#include <workbench/startup.h>
#include <workbench/workbench.h>

#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <proto/console.h>
#include <proto/asl.h>
#include <proto/wb.h>
/* icon.library: its own header brings in too much of datatypes.library */
struct DiskObject *GetDiskObject(STRPTR name);
struct DiskObject *GetDefDiskObject(LONG type);
LONG PutDiskObject(STRPTR name, struct DiskObject *icon);
void FreeDiskObject(struct DiskObject *icon);

#include <string.h>

#define APP_RELEASE  "0.9.11"
const char versionTag[] = "$VER: A314RetroplayGUI 0.9.11 (1.1.2027)";

/* Room for the ASL requester and a deep drawer walk. SAS/C and libnix read
   this; the icon asks for the same from Workbench. */
long __stack = 16384;

/* ------------------------------------------------------------------ */
/* Files and sizes                                                     */
/* ------------------------------------------------------------------ */
/* retroplay.conf is in the whdsync folder (see SetConfPaths()); the rest is
   in this program's own folder, mostly the same one. SetPaths() puts "PROGDIR:" in front on
   2.0 and later; 1.3 has no PROGDIR:, so there the program makes its folder
   the current one and the names are used as they are. */
#define CMD_SIZE    1024
#define PATH_SIZE   256
#define N_CONF     "retroplay.conf"
#define N_CONFNEW  "retroplay.conf.new"
#define N_CONFBAK  "retroplay.conf.bak"
#define N_PREFS    "A314RetroplayGUI.prefs"
#define N_COPYLOG  "A314RetroplayGUI_copylog.txt"
#define N_OUTPUT   "A314RetroplayGUI_output.txt"
#define N_PROGRAM  "A314RetroplayGUI"
static char fProgram[40];
static char fConf[PATH_SIZE], fConfNew[PATH_SIZE], fConfBak[PATH_SIZE], fPrefs[40], fCopyLog[48], fOutput[48];

#define RC_SENTINEL   "@@whdsync-exit="
#define RUNNER        "a314_run.py"
#define TEMP_NAME     "A314GUI.tmp"

#define RAW_SIZE    256
#define LINE_SIZE   512
#define MAX_LOG     500
#define MAX_CHOICE  10
#define MAX_LIST    8
#define COPY_BUF    32768

struct IntuitionBase *IntuitionBase = NULL;
struct GfxBase *GfxBase = NULL;
struct Library *AslBase = NULL, *IconBase = NULL, *WorkbenchBase = NULL;
struct Device *ConsoleDevice = NULL;

/* A second process of ours starts in ChildMain(), without the register SAS/C
   keeps its data in. */
#ifdef __SASC
#define SAVEDS __saveds
#else
#define SAVEDS
#endif

/* TRUE on 2.0 (V36) and later. Nothing newer than Kickstart 1.2 may be
   called unless this is set. */
static BOOL v36 = FALSE;

/* ================================================================== */
/* Bounded string helpers.                                             */
/* Every one of these is compiled and run on the build machine by      */
/* tests/run_tests.sh, so they use nothing but <string.h> and BOOL.    */
/* ================================================================== */

/* Copies src into dst (dstSize bytes, always terminated).
   TRUE when all of it fitted; FALSE when it had to be cut short. */
BOOL CopyStr(char *dst, const char *src, int dstSize)
{
    int i;
    if (dstSize <= 0) return FALSE;
    for (i = 0; i < dstSize - 1 && src[i]; i++) dst[i] = src[i];
    dst[i] = 0;
    return src[i] == 0 ? TRUE : FALSE;
}

/* Appends src to the string in dst. Same rules as CopyStr. */
BOOL AppendStr(char *dst, const char *src, int dstSize)
{
    int len = (int)strlen(dst);
    if (len >= dstSize - 1) return src[0] == 0 ? TRUE : FALSE;
    return CopyStr(dst + len, src, dstSize - len);
}

/* dir + name, with a "/" only where one is needed: not after a volume or
   assign ("DH0:"), not after a "/" already there, not with no dir at all.
   FALSE when the result did not fit (out then holds a cut-short path,
   which callers must not use). */
BOOL JoinPath(const char *dir, const char *name, char *out, int outSize)
{
    int len = (int)strlen(dir);
    if (!CopyStr(out, dir, outSize)) return FALSE;
    if (len > 0 && dir[len - 1] != ':' && dir[len - 1] != '/') {
        if (!AppendStr(out, "/", outSize)) return FALSE;
    }
    return AppendStr(out, name, outSize);
}

/* Text that goes to the Pi - into a command line or into retroplay.conf -
   may only hold characters that mean nothing to the Amiga shell, the Pi's
   shell or the settings file: letters, digits, space and / . _ - + , : = @
   % ~. Everything else is refused rather than escaped: quotes, $, `, ;
   (a comment in an AmigaDOS script), * (AmigaDOS's escape character),
   wildcards, redirection, brackets and control characters. */
BOOL IsSafeFieldText(const char *s)
{
    const char *ok = " /._-+,:=@%~";
    for (; *s; s++) {
        unsigned char c = (unsigned char)*s;
        if (c >= 'a' && c <= 'z') continue;
        if (c >= 'A' && c <= 'Z') continue;
        if (c >= '0' && c <= '9') continue;
        if (c != 0 && strchr(ok, c) != NULL) continue;
        return FALSE;
    }
    return TRUE;
}

/* Appends a number (no printf: SAS/C 6 has no snprintf). */
BOOL AppendNum(char *dst, long n, int dstSize)
{
    char tmp[16];
    int i = 15;
    BOOL neg = n < 0 ? TRUE : FALSE;
    unsigned long u = neg ? (unsigned long)(-n) : (unsigned long)n;
    tmp[i] = 0;
    do { tmp[--i] = (char)('0' + (int)(u % 10)); u /= 10; } while (u && i > 1);
    if (neg) tmp[--i] = '-';
    return AppendStr(dst, tmp + i, dstSize);
}

/* Reads a whole number; FALSE when s is not one (empty, or other text). */
BOOL ParseLong(const char *s, long *out)
{
    long v = 0;
    BOOL neg = FALSE, any = FALSE;
    while (*s == ' ') s++;
    if (*s == '-') { neg = TRUE; s++; }
    while (*s >= '0' && *s <= '9') { v = v * 10 + (*s - '0'); s++; any = TRUE; }
    while (*s == ' ') s++;
    if (!any || *s) return FALSE;
    *out = neg ? -v : v;
    return TRUE;
}

/* ================================================================== */
/* Choices offered on the pages                                        */
/* ================================================================== */

/* ================================================================== */
/* Choices offered on the pages                                        */
static const char *const vVariants[] = { "aga", "ecs", "rtg", "aga-laced", "ecs-laced", NULL };
static const char *const lVariants[] = { "AGA", "ECS", "RTG", "AGA laced", "ECS laced", NULL };
static const char *const vMirror[] = { "HD_Loaders/Games", "JST/Games", "WHDLoad/Magazines",
                                       "WHDLoad/Demos", "WHDLoad/Games",
                                       "WHDLoad/Games/Beta & Unreleased", NULL };
static const char *const lMirror[] = { "HD Loaders", "JST", "Magazines", "Demos", "Games",
                                       "Betas", NULL };
static const char *const vFs[] = { "pfs", "ffs", NULL };
static const char *const lFs[] = { "PFS/SFS/FFS - Long Filenames",
                                   "Original FFS - 30 characters", NULL };
static const char *const vOther[] = { "primary", "fallback", "no", NULL };
static const char *const lOther[] = { "First, before the packs", "Last, after the packs", "Not now", NULL };
static const char *const vArtSync[] = { "auto", "ask", "no", NULL };
static const char *const lArtSync[] = { "Automatically",
                                        "Only packs I don't have yet",
                                        "Never", NULL };
static const char *const vOrder[] = { "Screens,Covers,Titles", "Screens,Titles,Covers",
                                      "Covers,Screens,Titles", "Covers,Titles,Screens",
                                      "Titles,Screens,Covers", "Titles,Covers,Screens", NULL };
static const char *const lOrder[] = { "Screens, Covers, Titles", "Screens, Titles, Covers",
                                      "Covers, Screens, Titles", "Covers, Titles, Screens",
                                      "Titles, Screens, Covers", "Titles, Covers, Screens", NULL };
static const char *const vLocal[] = { "ask", "keep-local", "backup-and-replace", "fail", NULL };
static const char *const lLocal[] = { "Ask (or keep mine)", "Keep mine",
                                      "Back mine up, then replace it", "Stop the run", NULL };
static const char *const vFail[] = { "warn-and-continue", "fail", NULL };
static const char *const lFail[] = { "Carry on with what I have", "Stop the run", NULL };
static const char *const vVerify[] = { "auto", "yes", "no", NULL };
static const char *const lVerify[] = { "Up to 100 files at once", "Always", "Never", NULL };
static const char *const vNice[] = { "auto", "no", NULL };
static const char *const lNice[] = { "When nobody is watching", "Never", NULL };
static const char *const vNew[] = { "yes", "auto", "no", NULL };
static const char *const lNew[] = { "Ask me first", "Install them by themselves", "Don't look", NULL };
static const char *const vInstall[] = { "auto", "yes", "no", NULL };
static const char *const lInstall[] = { "On a Pi, by itself", "Always, by itself", "Never, only tell me", NULL };
/* ================================================================== */
/* The settings in retroplay.conf this window manages                  */
/* ================================================================== */
enum { K_BOOL, K_CHOICE, K_NUM, K_TEXT, K_LIST, K_DERIVED };
enum { PG_NONE = -1, PG_COLL = 3, PG_ART = 4, PG_DL = 5, PG_SRV = 6, PG_SYS = 7 };   /* = P_COLL and so on, below */
#define SF_AUTOZERO 1     /* K_NUM: 0 on the slider is "auto" in the file */
#define SF_EMPTYDEF 2     /* K_TEXT: left empty means the default (written out) */
#define SF_DRAWER   4     /* K_TEXT: with a button that lets you pick a drawer */

struct Widget;
struct Setting {
    const char *key;
    int page;
    int kind;
    const char *label;
    const char *help;
    const char *def;                 /* the built-in default (lib.sh) */
    const char *const *values;       /* K_CHOICE values / K_LIST tokens */
    const char *const *labels;       /* what the window shows for them */
    long min, max, scale;            /* K_NUM: slider range; file = slider x scale */
    const char *fmt;                 /* K_NUM: slider text */
    const char *sep;                 /* K_LIST: written between tokens */
    int flags;
    /* filled in at run time */
    struct Widget *obj;
    struct Widget *box[MAX_LIST];
    char raw[RAW_SIZE];              /* the value as it is in the file now */
    long init;                       /* the widget state that value shows as */
    int nvalues;
    const char *cyc[MAX_CHOICE + 2];
    char keepLabel[48];
    char newRaw[RAW_SIZE];           /* used while saving */
    BOOL dirty, written;             /* used while saving */
};

static struct Setting settings[] = {
    /* -------- Collections -------- */
    { "VARIANTS", PG_COLL, K_LIST, "Collections to build",
      "Each one is a complete collection of its own on the Pi's\ndrive. The artwork packs they need are fetched to match.\n(VARIANTS)",
      "aga ecs rtg aga-laced ecs-laced", vVariants, lVariants, 0, 0, 0, NULL, " ", 0 },
    { "FILESYSTEM", PG_COLL, K_CHOICE, "Amiga filesystem",
      "What your games drive has; in brackets: what was found for\n\"Copy into\". Original FFS (DOS\\0 to 5): 30 characters. LNFS\nis FFS with long filenames (DOS\\7). (FILESYSTEM)",
      "pfs", vFs, lFs, 0, 0, 0, NULL, NULL, 0 },
    { "AMIGA_NAMES", PG_COLL, K_BOOL, "Make names Amiga-safe",
      "At the end of a run: accented letters lose their accents,\n# ? and \\ become _. - and + are kept. (AMIGA_NAMES)",
      "yes", NULL, NULL, 0, 0, 0, NULL, NULL, 0 },
    { "USE_DETOX", PG_COLL, K_BOOL, "Clean names with detox",
      "Run detox over the names before sorting. (USE_DETOX)",
      "no", NULL, NULL, 0, 0, 0, NULL, NULL, 0 },
    { "KEEP_NEW_BATCHES", PG_COLL, K_NUM, "New-game folders kept",
      "How many dated folders of new games to keep in\nbuild/new_<variant>/. (KEEP_NEW_BATCHES)",
      "14", NULL, NULL, 1, 60, 1, "%ld", NULL, 0 },
    { "OUTPUT_ROOT", PG_COLL, K_TEXT, "Build on (Pi folder)",
      "Where build/ goes on the Pi - \".\" is the whdsync folder,\nor e.g. /mnt/ssd/retroplay for a USB drive. (OUTPUT_ROOT)",
      ".", NULL, NULL, 0, 0, 0, NULL, NULL, SF_EMPTYDEF },
    { "MIRROR_DIRS", PG_COLL, K_LIST, "Get from the server",
      "Which Retroplay folders are mirrored. (MIRROR_DIRS)",
      "HD_Loaders/Games, JST/Games, WHDLoad/Magazines, WHDLoad/Demos, WHDLoad/Games",
      vMirror, lMirror, 0, 0, 0, NULL, ", ", 0 },
    { "ARTWORK_PACKS", PG_NONE, K_DERIVED, NULL, NULL,
      "AGA ECS RTG AGA_Laced ECS_Laced", NULL, NULL, 0, 0, 0, NULL, " ", 0 },
    /* -------- Artwork -------- */
    { "ARTWORK_OTHER_DIR", PG_ART, K_TEXT, "Other artwork folder",
      "Pictures of your own: a drawer on the Pi's drive with one\nfor each game in it, or laid out like a pack. Empty: none.\n(ARTWORK_OTHER_DIR)",
      "", NULL, NULL, 0, 0, 0, NULL, NULL, SF_DRAWER },
    { "ARTWORK_OTHER_USE", PG_ART, K_CHOICE, "Use other artwork",
      "First: your picture is used wherever you have one.\nLast: only for games that no pack has a picture of.\n(ARTWORK_OTHER_USE)",
      "fallback", vOther, lOther, 0, 0, 0, NULL, NULL, 0 },
    { "ARTWORK_SYNC", PG_ART, K_CHOICE, "Update artwork packs",
      "When a run fetches newer artwork packs. Missing packs\nare always fetched. (ARTWORK_SYNC)",
      "auto", vArtSync, lArtSync, 0, 0, 0, NULL, NULL, 0 },
    { "ARTWORK_CHECK_INTERVAL_HOURS", PG_ART, K_NUM, "Look for new packs every",
      "How long to wait before asking the server for newer\npacks again. (ARTWORK_CHECK_INTERVAL_HOURS)",
      "24", NULL, NULL, 1, 168, 1, "%ld hours", NULL, 0 },
    { "ART_ORDER", PG_ART, K_CHOICE, "Artwork order: games",
      "Which picture iGame shows first. (ART_ORDER)",
      "Screens,Covers,Titles", vOrder, lOrder, 0, 0, 0, NULL, NULL, 0 },
    { "ART_ORDER_RTG", PG_ART, K_CHOICE, "Artwork order: RTG",
      "The order for the RTG collection. (ART_ORDER_RTG)",
      "Covers,Screens,Titles", vOrder, lOrder, 0, 0, 0, NULL, NULL, 0 },
    { "DEMO_ART_ORDER", PG_ART, K_CHOICE, "Artwork order: demos",
      "Which picture iGame shows first for demos. (DEMO_ART_ORDER)",
      "Titles,Screens,Covers", vOrder, lOrder, 0, 0, 0, NULL, NULL, 0 },
    { "ARTWORK_LOCAL_CHANGE_POLICY", PG_ART, K_CHOICE, "A pack I changed myself",
      "What an artwork update does with a pack of your own.\n(ARTWORK_LOCAL_CHANGE_POLICY)",
      "ask", vLocal, lLocal, 0, 0, 0, NULL, NULL, 0 },
    { "GAPFILL_DAYS", PG_ART, K_NUM, "Fill gaps at least every",
      "Games without a picture are looked at again this often,\neven when nothing else is new. (GAPFILL_DAYS)",
      "7", NULL, NULL, 1, 60, 1, "%ld days", NULL, 0 },
    { "ARTWORK_FETCH", PG_ART, K_BOOL, "Search for missing art",
      "Ask the command below for pictures no pack has.\n(ARTWORK_FETCH)",
      "no", NULL, NULL, 0, 0, 0, NULL, NULL, 0 },
    { "ARTWORK_FETCH_COMMAND", PG_ART, K_TEXT, "Search command (Pi)",
      "Called as: <command> \"<game>\" \"<output image>\".\n(ARTWORK_FETCH_COMMAND)",
      "", NULL, NULL, 0, 0, 0, NULL, NULL, 0 },
    { "ARTWORK_FETCH_LIMIT", PG_ART, K_NUM, "Searches per run",
      "The most pictures to search for in one run.\n(ARTWORK_FETCH_LIMIT)",
      "25", NULL, NULL, 1, 200, 1, "%ld", NULL, 0 },
    /* -------- Downloads -------- */
    { "ARTWORK_FAILURE_POLICY", PG_DL, K_CHOICE, "If an update fails",
      "What to do when newer artwork can't be fetched.\n(ARTWORK_FAILURE_POLICY)",
      "warn-and-continue", vFail, lFail, 0, 0, 0, NULL, NULL, 0 },
    { "ARTWORK_KEEP_BACKUPS", PG_DL, K_NUM, "Previous packs kept",
      "For --artwork-rollback. (ARTWORK_KEEP_BACKUPS)",
      "2", NULL, NULL, 0, 10, 1, "%ld", NULL, 0 },
    { "ARTWORK_TIMEOUT", PG_DL, K_NUM, "Time limit per pack",
      "0 = no limit. (ARTWORK_TIMEOUT)",
      "3600", NULL, NULL, 0, 240, 60, "%ld min", NULL, 0 },
    { "VERIFY_DOWNLOADS", PG_DL, K_CHOICE, "Test new downloads",
      "A damaged download is fetched again in the same run.\n(VERIFY_DOWNLOADS)",
      "auto", vVerify, lVerify, 0, 0, 0, NULL, NULL, 0 },
    { "MAX_EXTRACT_ATTEMPTS", PG_DL, K_NUM, "Tries for a bad archive",
      "After this many failures an archive is set aside.\nTools can retry it. (MAX_EXTRACT_ATTEMPTS)",
      "3", NULL, NULL, 1, 10, 1, "%ld", NULL, 0 },
    { "OLD_ARCHIVE_DAYS", PG_DL, K_NUM, "Keep replaced files for",
      "A game file that was replaced by a newer one is kept\nthis long, just in case. (OLD_ARCHIVE_DAYS)",
      "30", NULL, NULL, 1, 365, 1, "%ld days", NULL, 0 },
    { "MIN_FREE_MB", PG_DL, K_NUM, "Always leave free",
      "A run stops before the Pi's drive has less than this\nmuch room left. (MIN_FREE_MB)",
      "1024", NULL, NULL, 0, 100, 1024, "%ld GB", NULL, 0 },
    { "SPACE_FACTOR", PG_DL, K_NUM, "Room for each archive",
      "The space an unpacked game needs, as a multiple of its\narchive. (SPACE_FACTOR)",
      "3", NULL, NULL, 1, 10, 1, "%ld x", NULL, 0 },
    /* -------- Server -------- */
    { "DOWNLOAD_HOSTS", PG_SRV, K_TEXT, "Server addresses",
      "The download server's addresses, in the order to try them,\nwith a comma between. Empty = the usual two.\n(DOWNLOAD_HOSTS)",
      "ftp2.grandis.nu, ftp.grandis.nu", NULL, NULL, 0, 0, 0, NULL, NULL, SF_EMPTYDEF },
    { "DOWNLOAD_PATH", PG_SRV, K_TEXT, "Folder on the server",
      "Where the packs are on the server. Empty = the usual one.\n(DOWNLOAD_PATH)",
      "Retroplay WHDLoad Packs", NULL, NULL, 0, 0, 0, NULL, NULL, SF_EMPTYDEF },
    { "DOWNLOAD_RETRIES", PG_SRV, K_NUM, "Download attempts",
      "How many times to try a download that fails.\nA ban is never retried. (DOWNLOAD_RETRIES)",
      "3", NULL, NULL, 1, 10, 1, "%ld", NULL, 0 },
    { "DOWNLOAD_TIMEOUT", PG_SRV, K_NUM, "Give up when silent for",
      "Seconds with nothing arriving. A download that keeps\nmoving is never cut short. (DOWNLOAD_TIMEOUT)",
      "60", NULL, NULL, 10, 600, 1, "%ld s", NULL, 0 },
    { "DOWNLOAD_PAUSE", PG_SRV, K_NUM, "Pause between files",
      "Seconds to wait after each file. Kinder to the server\non a very long first download. (DOWNLOAD_PAUSE)",
      "0", NULL, NULL, 0, 30, 1, "%ld s", NULL, 0 },
    /* -------- System -------- */
    { "JOBS", PG_SYS, K_NUM, "Jobs at once (0 = auto)",
      "How many things the Pi does at once. (JOBS)",
      "auto", NULL, NULL, 0, 16, 1, "%ld", NULL, SF_AUTOZERO },
    { "NICE", PG_SYS, K_CHOICE, "Run gently",
      "Lower priority, so the Pi stays usable. (NICE)",
      "auto", vNice, lNice, 0, 0, 0, NULL, NULL, 0 },
    { "RUN_LOG", PG_SYS, K_BOOL, "Keep logs/last_run.log",
      "A copy of a run started at the Pi's own terminal. What this\nwindow runs is on the Output page. (RUN_LOG)",
      "yes", NULL, NULL, 0, 0, 0, NULL, NULL, 0 },
    { "STATE_BACKUP", PG_SYS, K_BOOL, "Back up the queue",
      "Save the list of waiting archives before each run.\n(STATE_BACKUP)",
      "no", NULL, NULL, 0, 0, 0, NULL, NULL, 0 },
    { "AUTO_INSTALL", PG_SYS, K_CHOICE, "Install what is missing",
      "Before a run, let the Pi install any tool it needs and\ndoes not have. It never waits for a password.\n(AUTO_INSTALL)",
      "auto", vInstall, lInstall, 0, 0, 0, NULL, NULL, 0 },
    { "UPDATE_CHECK", PG_SYS, K_CHOICE, "New versions",
      "Once a day this window looks on GitHub for a newer whdsync.\nIt can install it, on the Pi and here. (UPDATE_CHECK)",
      "yes", vNew, lNew, 0, 0, 0, NULL, NULL, 0 },
    { "NTFY_TOPIC", PG_SYS, K_TEXT, "ntfy topic",
      "Notifications through ntfy.sh when a run fails. (NTFY_TOPIC)",
      "", NULL, NULL, 0, 0, 0, NULL, NULL, 0 },
    { "NOTIFY_EMAIL", PG_SYS, K_TEXT, "E-mail address",
      "Needs a working 'mail' command on the Pi. (NOTIFY_EMAIL)",
      "", NULL, NULL, 0, 0, 0, NULL, NULL, 0 },
    { "NOTIFY_ON_SUCCESS", PG_SYS, K_BOOL, "Notify me of success too",
      "Send a notification when a run works, not only when\nit fails. (NOTIFY_ON_SUCCESS)",
      "no", NULL, NULL, 0, 0, 0, NULL, NULL, 0 },
    { NULL, 0, 0, NULL, NULL, NULL, NULL, NULL, 0, 0, 0, NULL, NULL, 0 }
};

/* The window's own choices                                            */
/* ================================================================== */
static const char *const simpleEntries[] = { "All of them", "RTG", "AGA", "ECS", NULL };
static const char *const simpleScripts[] = { "all.sh", "rtg.sh", "aga.sh", "ecs.sh" };
static const char *const simpleSuffix[]  = { NULL, "rtg", "aga", "ecs" };

enum { T_SYNC, T_PLAN, T_PREVIEW, T_REBUILD, T_UPDATE, T_EXTRACT, T_MERGE, T_SORT };
static const char *const taskEntries[] = {
    "Update and build", "Show what a run would do", "Build just the new games",
    "Rebuild from the downloads", "Download only", "Extract only",
    "Artwork only", "Sort and check names only", NULL };

#define TB(t) (1L << (t))
#define M_BUILDS (TB(T_SYNC) | TB(T_PLAN) | TB(T_PREVIEW) | TB(T_REBUILD))
#define M_ALL    0xFFL

static const char *const variantEntries[] = { "As in settings", "AGA", "ECS", "RTG",
                                              "AGA laced", "ECS laced", NULL };
static const char *const variantSuffix[]  = { NULL, "aga", "ecs", "rtg", "aga_laced", "ecs_laced" };
static const char *const fsEntries[]    = { "As in settings", "PFS/SFS/FFS long", "Original FFS", NULL };
static const char *const detoxEntries[] = { "As in settings", "Use detox", "Don't use detox", NULL };
static const char *const orderEntries[] = { "As in settings", "Screens, Covers, Titles",
                                            "Screens, Titles, Covers", "Covers, Screens, Titles",
                                            "Covers, Titles, Screens", "Titles, Screens, Covers",
                                            "Titles, Covers, Screens", NULL };
static const char *const copyVariantEntries[] = { "AGA", "ECS", "RTG", "AGA laced", "ECS laced", NULL };
static const char *const copyVariantSuffix[]  = { "aga", "ecs", "rtg", "aga_laced", "ecs_laced" };
/* The folders sort.sh makes inside WHDLoad. The first four are on the Build
   page too, being the ones most often left out. */
#define N_DIRS 9
static const char *const dirNames[N_DIRS] = {
    "Languages", "AGA", "CD32", "CDTV", "NTSC", "MT32", "Games", "Demos", "Magazines" };
static const char *const dirHelp[N_DIRS] = {
    "Copy WHDLoad/Languages: the games in other languages\nthan English. Nothing already copied is deleted.",
    "Copy WHDLoad/AGA: games that need an A1200, A4000 or\nCD32. Nothing already copied is deleted.",
    "Copy WHDLoad/CD32: the CD32 versions of games.\nNothing already copied is deleted.",
    "Copy WHDLoad/CDTV: the CDTV versions of games.\nNothing already copied is deleted.",
    "Copy WHDLoad/NTSC: games for American Amigas.\nNothing already copied is deleted.",
    "Copy WHDLoad/MT32: games for a Roland MT-32.\nNothing already copied is deleted.",
    "Copy WHDLoad/Games: all the other games.",
    "Copy WHDLoad/Demos.",
    "Copy WHDLoad/Magazines." };
static const char *const copyModeEntries[] = { "The latest new games only",
                                               "Full copy: the whole collection",
                                               "Update only what I already have", NULL };
static const char *const showEntries[] = { "A window you can resize", "The whole Workbench screen", "A screen of its own", NULL };
static const char *const removedEntries[] = { "Move them to whdsync_removed", "Delete them", NULL };

/* One-off options on the Task page: which tasks each applies to. */
enum { O_SKIPUPDATE, O_CLEAN, O_FORCE, O_REFRESH, O_ONLYMISSING, O_NONAMES,
       O_SKIPCHK, O_SKIPVSORT, O_DEBUG, O_COUNT };
static const char *const optLabels[O_COUNT] = {
    "Don't download", "Rebuild from scratch", "Fill artwork gaps",
    "Rewrite all artwork", "Only games with no artwork", "Skip Amiga-safe names",
    "Skip the filename check", "Skip the variant sort", "Debug output" };
static const char *const optHelp[O_COUNT] = {
    "Process what is already downloaded. (--skip-update)",
    "Check for updates, then build again from nothing. (--clean)",
    "Also fill artwork gaps when nothing else is new. (--force)",
    "Write artwork for every game, not only the gaps.\n(--refresh-artwork)",
    "Leave existing artwork alone. (--only-missing)",
    "Skip the names clean-up at the end, this run only.\n(--no-amiga-names)",
    "Skip the Amiga filename check. (--skipchk)",
    "Don't move games into CD32/AGA/NTSC/language folders.\n(--skip-variant-sort)",
    "Print everything, including each stage's own detail.\n(--debug)" };
static const long optMask[O_COUNT] = {
    TB(T_SYNC) | TB(T_PLAN) | TB(T_PREVIEW),
    TB(T_SYNC),
    M_BUILDS,
    TB(T_SYNC) | TB(T_PREVIEW) | TB(T_REBUILD) | TB(T_MERGE),
    TB(T_MERGE),
    M_BUILDS,
    TB(T_SORT),
    TB(T_SORT),
    M_ALL };
#define MASK_VARIANT  (M_BUILDS | TB(T_MERGE))
#define MASK_FS       (M_BUILDS | TB(T_SORT))
#define MASK_DETOX    (TB(T_SYNC) | TB(T_PREVIEW) | TB(T_REBUILD) | TB(T_SORT))
#define MASK_ART      (M_BUILDS | TB(T_MERGE))
#define MASK_JOBS     (M_ALL & ~TB(T_UPDATE))
#define MASK_DEST     (M_BUILDS | TB(T_EXTRACT) | TB(T_MERGE) | TB(T_SORT))
#define MASK_COPY     (TB(T_SYNC) | TB(T_PREVIEW) | TB(T_REBUILD))

/* ================================================================== */

/* ================================================================== */
/* AmigaDOS, from 1.3 up                                               */
/* 1.3 has no FGets, FPuts, SetFileDate, AllocVec or message port       */
/* calls, so these small stand-ins are used on every version.          */
/* ================================================================== */
static struct MsgPort *MakePort(void)
{
    struct MsgPort *p;
    BYTE sig = AllocSignal(-1);
    if (sig == -1) return NULL;
    p = (struct MsgPort *)AllocMem(sizeof *p, MEMF_PUBLIC | MEMF_CLEAR);
    if (!p) { FreeSignal(sig); return NULL; }
    p->mp_Node.ln_Type = NT_MSGPORT;
    p->mp_Flags = PA_SIGNAL;
    p->mp_SigBit = (UBYTE)sig;
    p->mp_SigTask = FindTask(NULL);
    p->mp_MsgList.lh_Head = (struct Node *)&p->mp_MsgList.lh_Tail;
    p->mp_MsgList.lh_Tail = NULL;
    p->mp_MsgList.lh_TailPred = (struct Node *)&p->mp_MsgList.lh_Head;
    return p;
}

static void FreePort(struct MsgPort *p)
{
    if (!p) return;
    FreeSignal(p->mp_SigBit);
    FreeMem(p, sizeof *p);
}

/* Close() only says whether it worked since 2.0. */
static BOOL CloseOK(BPTR fh)
{
    LONG ok = Close(fh);
    return (!v36 || ok) ? TRUE : FALSE;
}

/* Reads lines through a buffer. One file at a time, except that saving the
   settings reads one while it writes another. */
struct Reader { BPTR fh; int at, have; char buf[512]; };
static struct Reader reader;

static BOOL OpenLines(const char *name)
{
    reader.fh = Open((STRPTR)name, MODE_OLDFILE);
    reader.at = reader.have = 0;
    return reader.fh ? TRUE : FALSE;
}

static void CloseLines(void) { if (reader.fh) Close(reader.fh); reader.fh = 0; }

/* The next line with its newline, or as much of it as fits. NULL at the end. */
static char *GetLine(char *out, int size)
{
    int n = 0;
    while (n < size - 1) {
        if (reader.at >= reader.have) {
            reader.have = (int)Read(reader.fh, reader.buf, sizeof reader.buf);
            reader.at = 0;
            if (reader.have <= 0) { reader.have = 0; break; }
        }
        out[n] = reader.buf[reader.at++];
        if (out[n++] == '\n') break;
    }
    out[n] = 0;
    return n ? out : NULL;
}

/* TRUE when it was all written */
static BOOL PutText(BPTR fh, const char *s)
{
    LONG n = (LONG)strlen(s);
    return Write(fh, (APTR)s, n) == n ? TRUE : FALSE;
}

/* Sets a file's date. Before 2.0 the filing system has to be asked by hand. */
static void DateFile(const char *path, struct DateStamp *ds)
{
    struct StandardPacket *sp;
    struct MsgPort *port, *handler;
    UBYTE *b;
    int n = (int)strlen(path), i;
    if (v36) { SetFileDate((STRPTR)path, ds); return; }
    handler = (struct MsgPort *)DeviceProc((STRPTR)path);
    if (!handler || n > 254 || (port = MakePort()) == NULL) return;
    sp = (struct StandardPacket *)AllocMem(sizeof *sp + 256, MEMF_PUBLIC | MEMF_CLEAR);
    if (sp) {
        b = (UBYTE *)(((ULONG)(sp + 1) + 3) & ~3UL);
        b[0] = (UBYTE)n;
        for (i = 0; i < n && i < 250; i++) b[i + 1] = (UBYTE)path[i];
        sp->sp_Msg.mn_Node.ln_Name = (char *)&sp->sp_Pkt;
        sp->sp_Pkt.dp_Link = &sp->sp_Msg;
        sp->sp_Pkt.dp_Port = port;
        sp->sp_Pkt.dp_Type = ACTION_SET_DATE;
        sp->sp_Pkt.dp_Arg2 = IoErr();              /* the lock DeviceProc left */
        sp->sp_Pkt.dp_Arg3 = MKBADDR(b);
        sp->sp_Pkt.dp_Arg4 = (LONG)ds;
        PutMsg(handler, &sp->sp_Msg);
        WaitPort(port);
        GetMsg(port);
        FreeMem(sp, sizeof *sp + 256);
    }
    FreePort(port);
}

/* Is what stands before the colon there: a drive, a disk or an assign? Asked
   of the list DOS keeps, because Lock() would put up "Please insert volume".
   A path without one is in the current drawer, which always is. */
static BOOL NameThere(const char *path)
{
    struct RootNode *root = (struct RootNode *)((struct DosLibrary *)DOSBase)->dl_Root;
    struct DeviceList *d;
    BOOL found = FALSE;
    int n = 0, i;
    while (path[n] && path[n] != ':') n++;
    if (!path[n] || n == 0 || !root || (n == 7 && !strncmp(path, "PROGDIR", 7))) return TRUE;
    Forbid();
    d = (struct DeviceList *)BADDR(((struct DosInfo *)BADDR(root->rn_Info))->di_DevInfo);
    while (d && !found) {
        const UBYTE *b = (const UBYTE *)BADDR(d->dl_Name);
        if (b && b[0] == n) {
            for (i = 0; i < n; i++) {
                int x = b[i + 1], y = (UBYTE)path[i];
                if (x >= 'a' && x <= 'z') x -= 32;
                if (y >= 'a' && y <= 'z') y -= 32;
                if (x != y) break;
            }
            if (i == n) found = TRUE;
        }
        d = (struct DeviceList *)BADDR(d->dl_Next);
    }
    Permit();
    return found;
}

static BOOL Exists(const char *path)
{
    BPTR lock;
    if (!NameThere(path)) return FALSE;
    lock = Lock((STRPTR)path, ACCESS_READ);
    if (lock) UnLock(lock);
    return lock ? TRUE : FALSE;
}

static void SetPaths(void)
{
    const char *d = v36 ? "PROGDIR:" : "";
    CopyStr(fProgram, d, sizeof fProgram); AppendStr(fProgram, N_PROGRAM, sizeof fProgram);
    CopyStr(fPrefs, d, sizeof fPrefs);     AppendStr(fPrefs, N_PREFS, sizeof fPrefs);
    CopyStr(fCopyLog, d, sizeof fCopyLog); AppendStr(fCopyLog, N_COPYLOG, sizeof fCopyLog);
    CopyStr(fOutput, d, sizeof fOutput);   AppendStr(fOutput, N_OUTPUT, sizeof fOutput);
}

/* ================================================================== */
/* The controls                                                        */
/* Every control in the window is one struct Widget, drawn and clicked  */
/* by the code below. Nothing outside this section draws anything.     */
/* ================================================================== */
enum { P_BUILD, P_TASK, P_RUN, P_COLL, P_ART, P_DL, P_SERVER, P_SYS, P_COPY,
       P_TOOLS, P_SETUP, P_OUT, P_HELP, P_COUNT };
#define PB(p)      (1L << (p))
#define PB_BAR     (1L << 30)          /* the row of buttons at the bottom */
#define PB_SMALL   (1L << 29)          /* what a window too small for the pages has */

enum { W_NOTE, W_CHECK, W_CHOICE, W_NUM, W_STR, W_BIG, W_BUTTON, W_PANEL, W_PREVIEW, W_VIEW };
#define WF_OFF     1                   /* greyed out */
#define WF_DRAWER  2                   /* W_STR with a drawer button */
#define WF_GROUP   4                   /* W_CHECK in a grid beside a label */
#define WF_WIDE    8                   /* W_CHECK in a grid over the full width */
#define WF_LEAD    16                  /* first of its group: draws the label */

struct Widget {
    short type, flags;
    short cols, rows;                  /* how many share a row; rows it is high */
    long pages;
    const char *label, *help;
    const char *group;                 /* WF_LEAD: the label of the whole group */
    const char *const *items;          /* W_CHOICE */
    long val, min, max;
    const char *fmt;                   /* W_NUM: text with one %ld */
    char *buf;                         /* W_STR */
    int size;
    int cur, off;                      /* W_STR: cursor, first character shown */
    int id;                            /* what a button does */
    short x, y, w, h;                  /* where it is now */
};

#define MAX_WIDGETS 150
static struct Widget wid[MAX_WIDGETS];
static int nwid = 0;

static struct Widget *rdTask, *cyVariant, *strOther, *cyFsSetting, *cyFs, *cyDetox, *cyArt, *cyDemoArt;
static struct Widget *slJobs, *strDest, *chkOpt[O_COUNT];
static struct Widget *rdSimple, *txSimpleCmd, *txTaskCmd, *txRunCmd, *txConf;
static struct Widget *strPiCmd, *strDrive, *strPiHome, *strPiScripts, *strBase, *strBuild, *cyCopyVariant, *cyCopyMode, *cyRemoved;
static struct Widget *chkCopyAfter, *strCopyDest, *chkDir[N_DIRS];
static struct Widget *btStart, *btStop, *btCopy, *btStatus, *btServer, *btHide, *btSave;
static struct Widget *smStop, *smHide, *smBig, *cyShow, *chkClear, *cyUpdates, *txDest;
static struct Widget *vwOut, *vwHelp, *pnServer;

static struct Window *win = NULL;
static struct Screen *pubScreen = NULL, *ownScreen = NULL;
static BOOL small = FALSE;             /* the window is too small for the pages */
static int fullW = 0, fullH = 0;       /* the least size that shows them */
static struct TextFont *topaz = NULL;
static int page = P_BUILD;
static BOOL advanced = FALSE;
static struct Widget *focus = NULL;    /* the control the keyboard works on */
static struct Widget *held = NULL;     /* the control under a held mouse button */
static int heldPart = 0;
static BOOL showFocus = FALSE;         /* set once Tab has been used */

/* Colours: numbers of pens on the screen the window is on */
static int pBack = 0, pText = 1, pShine = 1, pShadow = 2, pFill = 3, pFillText = 2, pHi = 1;

static int fw = 8, fh = 8, fbase = 6;  /* the font's cell */
static int rowH = 12, ctlH = 10, headH = 0;
static int navX, navY, navW, navH;
static int conX, conY, conW, conH;
static int barY, statY, labW;

/* What is in front of the page: only one thing at a time */
enum { OV_NONE, OV_DROP, OV_ASK, OV_PICK };
static int overlay = OV_NONE;
static int ovX, ovY, ovW, ovH, ovSel = -1;

static char statusText[LINE_SIZE] = "Ready";
static char serverLine[7][100];
static int serverLines = 0, serverState = 0;   /* 0 never, 1 asking, 2 works, 3 doesn't */

/* The Output page's lines */
static char *logLine[MAX_LOG];
static int nLog = 0, logTop = 0;
static BOOL logFollow = TRUE, viewDirty = FALSE;
static int helpTop = 0;

static void DrawPage(void);
static void DrawWidget(struct Widget *w);
static void OnChange(struct Widget *w);
static void DoAction(int id);
static void HideTip(void);
static void SetStatus(const char *text);
static BOOL HandleEvents(BOOL wait);
static void DrawSmall(void);
static void RewrapLog(void);
static BOOL ComeBack(void);
static void SmallWindow(BOOL on);
static void KeepRoom(BOOL full);

/* ------------------------------------------------------------ values */
static long V(const struct Widget *w)          { return w ? w->val : 0; }
static const char *T(const struct Widget *w)   { return (w && w->buf) ? w->buf : ""; }

static BOOL OnPage(const struct Widget *w)
{
    if (small) return (w->pages & PB_SMALL) ? TRUE : FALSE;
    if (w->pages & PB_BAR) return TRUE;
    return (w->pages & PB(page)) ? TRUE : FALSE;
}

static void Redraw(struct Widget *w)
{
    if (win && overlay == OV_NONE && OnPage(w)) DrawWidget(w);
}

static void SetV(struct Widget *w, long v)
{
    if (!w || w->val == v) return;
    w->val = v;
    Redraw(w);
}

static void SetT(struct Widget *w, const char *s)
{
    if (!w || !w->buf || !strcmp(w->buf, s)) return;
    CopyStr(w->buf, s, w->size);
    w->cur = w->off = 0;
    Redraw(w);
}

static void SetOff(struct Widget *w, BOOL off)
{
    if (!w || ((w->flags & WF_OFF) != 0) == (off != 0)) return;
    if (off) w->flags |= WF_OFF; else w->flags &= ~WF_OFF;
    if (off && focus == w) focus = NULL;
    Redraw(w);
}

/* ----------------------------------------------------------- drawing */
static BOOL blank = FALSE;      /* all under this is blank already: a plain
                                   Amiga draws slowly, so don't blank it twice */
static void Box(int x, int y, int w, int h, int pen)
{
    if (w <= 0 || h <= 0 || (blank && pen == pBack)) return;
    SetAPen(win->RPort, pen);
    RectFill(win->RPort, x, y, x + w - 1, y + h - 1);
}

/* A 3D edge: raised, or sunk in. The upright lines are two pixels wide,
   because pixels are tall and thin on the usual Workbench screens. */
static void Bevel(int x, int y, int w, int h, BOOL sunk)
{
    int a = sunk ? pShadow : pShine, b = sunk ? pShine : pShadow;
    Box(x, y, w, 1, a);
    Box(x, y, 2, h, a);
    Box(x + 1, y + h - 1, w - 1, 1, b);
    Box(x + w - 1, y, 1, h, b);
    Box(x + w - 2, y + 1, 1, h - 1, b);
}

/* n characters of s, then blanks up to n: replaces what was there without
   a flicker. */
static void TextPad(int x, int y, const char *s, int n, int fg, int bg)
{
    int len = (int)strlen(s);
    struct RastPort *rp = win->RPort;
    if (n <= 0) return;
    if (len > n) len = n;
    SetAPen(rp, fg);
    SetBPen(rp, bg);
    SetDrMd(rp, JAM2);
    Move(rp, x, y + fbase);
    if (len) Text(rp, (STRPTR)s, len);
    if (len < n) Box(x + len * fw, y, (n - len) * fw, fh, bg);
}

static void TextAt(int x, int y, const char *s, int max, int fg)
{
    int len = (int)strlen(s);
    if (len > max) len = max;
    if (len <= 0) return;
    SetAPen(win->RPort, fg);
    SetDrMd(win->RPort, JAM1);
    Move(win->RPort, x, y + fbase);
    Text(win->RPort, (STRPTR)s, len);
}

static void Ghost(int x, int y, int w, int h)
{
    static UWORD pat[2] = { 0x4444, 0x1111 };
    struct RastPort *rp = win->RPort;
    SetAPen(rp, pBack);
    SetDrMd(rp, JAM1);
    SetAfPt(rp, pat, 1);
    RectFill(rp, x, y, x + w - 1, y + h - 1);
    SetAfPt(rp, NULL, 0);
}

static void Button(int x, int y, int w, int h, const char *label, BOOL down, BOOL off, char *hotOut)
{
    char t[48];
    int i, n = 0, hot = -1, tx, ty = y + (h - fh) / 2;
    for (i = 0; label[i] && n < (int)sizeof t - 1; i++) {
        if (label[i] == '_') hot = n;
        else t[n++] = label[i];
    }
    t[n] = 0;
    if (hotOut) *hotOut = hot >= 0 ? t[hot] : 0;
    if (n > (w - 4) / fw) n = (w - 4) / fw;
    tx = x + (w - n * fw) / 2;
    Box(x + 2, y + 1, w - 4, h - 2, down ? pFill : pBack);
    Bevel(x, y, w, h, down);
    TextAt(tx, ty, t, n, down ? pFillText : pText);
    if (hot >= 0 && hot < n && ty + fh < y + h - 1)
        Box(tx + hot * fw, ty + fbase + 1, fw - 1, 1, down ? pFillText : pText);
    if (off) Ghost(x + 2, y + 1, w - 4, h - 2);
}

static void ArrowDown(int x, int y, int pen)
{
    int i;
    for (i = 0; i < 4; i++) Box(x + i, y + i, 8 - 2 * i, 1, pen);
}

/* A number put into its slider text: "%ld hours" and the like. */
static void NumText(const struct Widget *w, char *out, int size)
{
    const char *p = strstr(w->fmt, "%ld");
    out[0] = 0;
    if (!p) { CopyStr(out, w->fmt, size); return; }
    AppendNum(out, w->val, size);
    AppendStr(out, p + 3, size);
}

#define NUMCH 10                        /* room for a slider's text */
static int CtlX(const struct Widget *w) { return w->x + labW; }
static int CtlW(const struct Widget *w) { return w->w - labW; }
static int BtnW(void)                   { return fw + 12; }

/* The slider's bar between its two buttons */
static void NumParts(const struct Widget *w, int *bx, int *bw)
{
    *bx = CtlX(w) + BtnW() + 2;
    *bw = CtlW(w) - 2 * BtnW() - 4 - NUMCH * fw - 6;
}

static int StrChars(const struct Widget *w)
{
    return (CtlW(w) - 8 - ((w->flags & WF_DRAWER) ? BtnW() + 8 : 0)) / fw;
}

static void DrawStr(struct Widget *w)
{
    int x = CtlX(w), cw = CtlW(w), n = StrChars(w), len = (int)strlen(w->buf);
    int ty = w->y + (ctlH - fh) / 2;
    char c[2];
    if (w->flags & WF_DRAWER) {
        int bx = x + cw - BtnW() - 6;
        cw -= BtnW() + 8;
        Button(bx, w->y, BtnW() + 6, ctlH, "..", (held == w && heldPart == 1) ? TRUE : FALSE,
               (w->flags & WF_OFF) ? TRUE : FALSE, NULL);
    }
    if (w->cur > len) w->cur = len;
    if (w->cur < w->off) w->off = w->cur;
    if (w->cur >= w->off + n) w->off = w->cur - n + 1;
    if (focus != w && w->off > 0 && len < n) w->off = 0;
    if (ctlH > fh + 2) {
        Box(x + 2, w->y + 1, cw - 4, (ctlH - fh) / 2 - 1, pBack);
        Box(x + 2, ty + fh, cw - 4, w->y + ctlH - 1 - ty - fh, pBack);
    }
    Bevel(x, w->y, cw, ctlH, TRUE);
    TextPad(x + 4, ty, w->buf + w->off, n, pText, pBack);
    if (focus == w && win) {
        c[0] = w->cur < len ? w->buf[w->cur] : ' ';
        c[1] = 0;
        TextPad(x + 4 + (w->cur - w->off) * fw, ty, c, 1, pFillText, pFill);
    }
    if (w->flags & WF_OFF) Ghost(x + 2, w->y + 1, cw - 4, ctlH - 2);
}

/* The lines of a W_VIEW, and how far it is scrolled */
static int ViewCount(const struct Widget *w);
static const char *ViewLine(const struct Widget *w, int n);
static int *ViewTop(const struct Widget *w)   { return w == vwHelp ? &helpTop : &logTop; }
static int ViewRows(const struct Widget *w)   { return (w->h - 4) / (fh + 1); }
static int ViewCols(const struct Widget *w)   { return (w->w - 8 - 18) / fw; }

static void ViewLimit(const struct Widget *w)
{
    int max = ViewCount(w) - ViewRows(w), *top = ViewTop(w);
    if (max < 0) max = 0;
    if (w == vwOut && logFollow) *top = max;
    if (*top > max) *top = max;
    if (*top < 0) *top = 0;
}

static void DrawView(struct Widget *w)
{
    int i, rows = ViewRows(w), cols = ViewCols(w), n = ViewCount(w), top;
    int bx = w->x + w->w - 18, by = w->y + ctlH, bh = w->h - 2 * ctlH, kh, ky;
    ViewLimit(w);
    top = *ViewTop(w);
    Bevel(w->x, w->y, w->w - 20, w->h, TRUE);
    for (i = 0; i < rows; i++) {
        const char *s = top + i < n ? ViewLine(w, top + i) : "";
        BOOL head = (s[0] == '\1') ? TRUE : FALSE;     /* a heading on the Help page */
        TextPad(w->x + 4, w->y + 2 + i * (fh + 1), head ? s + 1 : s, cols, head ? pHi : pText, pBack);
    }
    Button(bx, w->y, 18, ctlH, "", (held == w && heldPart == 1) ? TRUE : FALSE, FALSE, NULL);
    for (i = 0; i < 4; i++) Box(bx + 8 - i, w->y + (ctlH - 4) / 2 + i, 2 + 2 * i, 1, pText);
    Button(bx, w->y + w->h - ctlH, 18, ctlH, "", (held == w && heldPart == 2) ? TRUE : FALSE, FALSE, NULL);
    ArrowDown(bx + 5, w->y + w->h - ctlH + (ctlH - 4) / 2, pText);
    Bevel(bx, by, 18, bh, TRUE);
    bh -= 2; by++;
    kh = n > rows ? bh * rows / n : bh;
    if (kh < 6) kh = 6;
    ky = n > rows ? (int)((long)(bh - kh) * top / (n - rows)) : 0;
    Box(bx + 2, by, 14, ky, pBack);
    Box(bx + 2, by + ky, 14, kh, pFill);
    Box(bx + 2, by + ky + kh, 14, bh - ky - kh, pBack);
}

/* Text broken over lines of n characters, at spaces where there are any.
   Returns the number of lines used. */
static int DrawWrapped(int x, int y, int n, int rows, const char *s, int pen)
{
    char line[128];
    int row = 0, i, brk;
    if (n > (int)sizeof line - 1) n = sizeof line - 1;
    while (row < rows) {
        for (i = 0, brk = 0; s[i] && s[i] != '\n' && i < n; i++) if (s[i] == ' ') brk = i;
        if (!s[i] || s[i] == '\n') brk = i;
        else if (s[i] == ' ' || brk == 0) brk = i;
        CopyStr(line, s, brk + 1);
        TextPad(x, y + row * (fh + 1), line, n, pen, pBack);
        row++;
        s += brk;
        if (*s == ' ' || *s == '\n') s++;
        if (!*s) break;
    }
    for (i = row; i < rows; i++) TextPad(x, y + i * (fh + 1), "", n, pen, pBack);
    return row;
}

static void DrawPanel(struct Widget *w)
{
    static const char *const heads[] = {
        "Not asked yet. Press \"Check server\" to find out whether downloads will work.",
        "Asking the server... this can take up to a minute.",
        "The server is working. Downloads will work.",
        "Downloads would not work just now:" };
    int n = (w->w - 16) / fw, i, y = w->y + 3, rows = (w->h - 6) / (fh + 1), used;
    Box(w->x + 2, w->y + 1, w->w - 4, w->h - 2, pBack);
    Bevel(w->x, w->y, w->w, w->h, TRUE);
    used = DrawWrapped(w->x + 8, y, n, serverState == 0 ? 2 : 1, heads[serverState],
                       serverState >= 2 ? pHi : pText);
    for (i = 0; i < serverLines && used < rows; i++) {
        /* a long line takes as many rows as it needs, if they are there */
        int need = ((int)strlen(serverLine[i]) + n - 1) / n;
        if (need < 1) need = 1;
        if (need > rows - used) need = rows - used;
        used += DrawWrapped(w->x + 8, y + used * (fh + 1), n, need, serverLine[i], pText);
    }
}

static void DrawWidget(struct Widget *w)
{
    char t[80];
    int ty = w->y + (ctlH - fh) / 2, x, cw, i;
    BOOL off = (w->flags & WF_OFF) ? TRUE : FALSE;
    BOOL down = held == w ? TRUE : FALSE;

    if (!win) return;
    switch (w->type) {
    case W_CHOICE: case W_NUM: case W_STR:
        TextPad(w->x, ty, w->label, labW / fw - 1, pText, pBack);
        break;
    }
    switch (w->type) {
    case W_NOTE:
        DrawWrapped(w->x, w->y + 1, w->w / fw, (w->rows * rowH) / (fh + 1), w->label, pText);
        break;
    case W_CHECK:
        if (w->flags & WF_LEAD) TextPad(conX, ty, w->group, labW / fw - 1, pText, pBack);
        x = w->x;
        if (!(w->flags & (WF_GROUP | WF_WIDE))) {       /* label at the left, box in the column */
            TextPad(w->x, ty, w->label, labW / fw - 1, pText, pBack);
            x = CtlX(w);
        }
        Box(x + 2, w->y + 1, 18, ctlH - 2, pBack);
        Bevel(x, w->y, 22, ctlH, FALSE);
        if (w->val) {                                   /* the tick */
            int bot = w->y + ctlH - 3, n = ctlH - 5;
            for (i = 0; i < n; i++) Box(x + 10 + i, bot - i, 2, 1, pText);
            for (i = 0; i < 3; i++) Box(x + 9 - i, bot - 1 - i, 2, 1, pText);
        }
        if (w->flags & (WF_GROUP | WF_WIDE))
            TextAt(x + 27, ty, w->label, (w->w - 27) / fw, pText);
        if (off) Ghost(x, w->y, w->w - (x - w->x), ctlH);
        break;
    case W_CHOICE:
        x = CtlX(w); cw = CtlW(w);
        Box(x + 2, w->y + 1, cw - 4, ctlH - 2, pBack);
        Bevel(x, w->y, cw, ctlH, FALSE);
        for (i = 0; i < w->val && w->items[i]; i++) ;
        if (w->items[i]) TextAt(x + 6, ty, w->items[i], (cw - 32) / fw, pText);
        Box(x + cw - 22, w->y + 2, 1, ctlH - 4, pShadow);
        Box(x + cw - 21, w->y + 2, 1, ctlH - 4, pShine);
        ArrowDown(x + cw - 15, w->y + (ctlH - 4) / 2, pText);
        if (off) Ghost(x + 2, w->y + 1, cw - 4, ctlH - 2);
        break;
    case W_NUM: {
        int bx, bw, k;
        NumParts(w, &bx, &bw);
        x = CtlX(w);
        Button(x, w->y, BtnW(), ctlH, "-", (down && heldPart == 1) ? TRUE : FALSE, off, NULL);
        Button(bx + bw + 2, w->y, BtnW(), ctlH, "+", (down && heldPart == 2) ? TRUE : FALSE, off, NULL);
        Bevel(bx, w->y, bw, ctlH, TRUE);
        k = (int)((bw - 4 - 12) * (w->val - w->min) / (w->max > w->min ? w->max - w->min : 1));
        Box(bx + 2, w->y + 1, k, ctlH - 2, pBack);
        Box(bx + 2 + k, w->y + 1, 12, ctlH - 2, pFill);
        Box(bx + 14 + k, w->y + 1, bw - 16 - k, ctlH - 2, pBack);
        if (off) Ghost(bx + 2, w->y + 1, bw - 4, ctlH - 2);
        NumText(w, t, sizeof t);
        TextPad(bx + bw + 2 + BtnW() + 6, ty, t, NUMCH, pText, pBack);
        break; }
    case W_STR:
        DrawStr(w);
        break;
    case W_BIG:                                         /* one of a row of choices */
        cw = w->w / w->cols;
        for (i = 0; i < w->cols; i++)
            Button(w->x + i * cw, w->y, cw - 4, w->h, w->items[i], w->val == i ? TRUE : FALSE, off, NULL);
        break;
    case W_BUTTON:
        Button(w->x, w->y, w->w, w->h, w->label, down, off, NULL);
        break;
    case W_PANEL:
        DrawPanel(w);
        break;
    case W_PREVIEW:
        Bevel(w->x, w->y, w->w, w->h, TRUE);
        DrawWrapped(w->x + 6, w->y + 2, (w->w - 12) / fw, (w->h - 4) / (fh + 1), w->buf, pText);
        break;
    case W_VIEW:
        DrawView(w);
        break;
    }
    /* The keyboard's place, once the keyboard is being used */
    if (showFocus && focus == w && w->type != W_STR) {
        int fx = w->x, fwid = w->w;
        if (w->type == W_CHOICE || w->type == W_NUM) { fx = CtlX(w); fwid = CtlW(w); }
        else if (w->type == W_CHECK) { fx = (w->flags & (WF_GROUP | WF_WIDE)) ? w->x : CtlX(w); fwid = 22; }
        else if (w->type == W_BIG) { fwid = w->w / w->cols - 4; fx = w->x + (int)w->val * (w->w / w->cols); }
        if (w->type != W_VIEW) {
            int pen = w->type == W_BIG ? pFillText : pFill;
            Box(fx + 3, w->y + w->h - 2, fwid - 6, 1, pen);
            Box(fx + 3, w->y + 1, fwid - 6, 1, pen);
        }
    }
}

/* The list of pages down the left side */
static const char *const pageName[P_COUNT] = {
    "Build", "Task", "This run", "Collections", "Artwork", "Downloads", "Server", "System",
    "Copy", "Tools", "Set-up", "Output", "Help" };
static const char *const pageHead[P_COUNT] = {
    "Build your games", "What to do this time", "Just for this run",
    "Which collections to build", "Artwork shown in iGame", "Downloads and disk space",
    "The download server", "How the Pi works, and notifications", "Copying games to this Amiga",
    "Reports and small jobs", "How this Amiga reaches the Pi", "What the Pi says", "Help" };
#define PAGES_SIMPLE   (PB(P_BUILD) | PB(P_COPY) | PB(P_SERVER) | PB(P_TOOLS) | PB(P_SETUP) | PB(P_OUT) | PB(P_HELP))
#define PAGES_ADVANCED (PB(P_COUNT) - 1 - PB(P_BUILD))
static int navPage[P_COUNT], navCount = 0;

static void NavList(void)
{
    long show = advanced ? PAGES_ADVANCED : PAGES_SIMPLE;
    int i;
    navCount = 0;
    for (i = 0; i < P_COUNT; i++) if (show & PB(i)) navPage[navCount++] = i;
}

static int NavRow(void) { int r = navH / 13; return r > rowH + 2 ? rowH + 2 : r; }

static void DrawNav(void)
{
    int i, r = NavRow(), y;
    Bevel(navX, navY, navW, navH, TRUE);
    for (i = 0; i < 12; i++) {
        BOOL on = (i < navCount && navPage[i] == page) ? TRUE : FALSE;
        y = navY + 1 + i * r;
        Box(navX + 2, y, navW - 4, r, on ? pFill : pBack);
        if (i < navCount)
            TextAt(navX + 10, y + (r - fh) / 2, pageName[navPage[i]], (navW - 14) / fw, on ? pFillText : pText);
    }
    y = navY + 1 + 12 * r;
    Box(navX + 2, y, navW - 4, navY + navH - 1 - y, pBack);
    Box(navX + 6, y - 1, navW - 12, 1, pShadow);
    Box(navX + 8, y + 1, 14, r - 3, pBack);
    Bevel(navX + 8, y + 1, 18, r - 2, FALSE);
    if (advanced) {
        int n = r - 5, bot = y + r - 3;
        for (i = 0; i < n; i++) Box(navX + 15 + i, bot - 1 - i, 2, 1, pText);
        Box(navX + 13, bot - 2, 2, 1, pText);
        Box(navX + 12, bot - 3, 2, 1, pText);
    }
    TextAt(navX + 30, y + (r - fh) / 2, "Advanced", (navW - 32) / fw, pText);
    if ((r - fh) / 2 + fbase + 2 < r) Box(navX + 30, y + (r - fh) / 2 + fbase + 1, fw - 1, 1, pText);
}

/* While something is going on the status line is a progress bar with the text
   on it: the colour of the title bar fills it from the left. When nobody can
   say how far it is, a block of that colour goes to and fro behind the text.
   With nothing going on it has that colour all over. */
#define BAR_NONE (-2)
#define BAR_BUSY (-1)
static int barPct = BAR_NONE, barStep = 0;

/* n characters of the line from the first'th on, with blanks after its end */
static void StatusPart(int x, int first, int n, int fg, int bg)
{
    int len = (int)strlen(statusText);
    if (n > 0) TextPad(x + first * fw, statY + 2, first < len ? statusText + first : "", n, fg, bg);
}

/* The colours of one row of it, or of its ends: coloured from a to b */
static void StatusRow(int x, int y, int w, int h, int a, int b)
{
    Box(x, y, a, h, pBack);
    Box(x + a, y, b - a, h, pFill);
    Box(x + b, y, w - b, h, pBack);
}

static int Within(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

static void DrawStatus(void)
{
    int x, w, a, b, n, ca, cb, c, y = statY + 2;
    char one[2];
    if (!win) return;
    x = win->BorderLeft + 6;
    w = win->Width - win->BorderLeft - win->BorderRight - 12;
    a = 0;
    b = w;
    if (barPct == BAR_BUSY) {
        int len = w / 5, room = w - len;
        a = barStep * fw * 2 % (2 * room);
        if (a > room) a = 2 * room - a;
        b = a + len;
    } else if (barPct != BAR_NONE) b = (int)((long)w * barPct / 100);

    n = (w - 12) / fw;                                   /* characters that fit; 6 dots before them */
    StatusRow(x, y - 1, w, 1, a, b);
    StatusRow(x, y + fh, w, 1, a, b);
    StatusRow(x, y, 6, fh, Within(a, 0, 6), Within(b, 0, 6));
    c = 6 + n * fw;
    StatusRow(x + c, y, w - c, fh, Within(a - c, 0, w - c), Within(b - c, 0, w - c));

    /* Whole characters are written with their background, so nothing flickers;
       one that an edge goes through is drawn over both colours. */
    ca = Within((a - 6 + fw - 1) / fw, 0, n);            /* the first one all on the colour */
    if (a <= 6) ca = 0;
    cb = b <= 6 ? 0 : Within((b - 6) / fw, 0, n);        /* and the first one that is not */
    if (cb < ca) cb = ca;
    StatusPart(x + 6, 0, ca, pText, pBack);
    StatusPart(x + 6, ca, cb - ca, pFillText, pFill);
    StatusPart(x + 6, cb, n - cb, pText, pBack);
    one[1] = 0;
    for (c = ca - 1; c <= cb; c += cb - ca + 1) {
        int cx = 6 + c * fw;
        if (c < 0 || c >= n || b <= cx || a >= cx + fw || (a <= cx && b >= cx + fw)) continue;
        StatusRow(x + cx, y, fw, fh, Within(a - cx, 0, fw), Within(b - cx, 0, fw));
        one[0] = c < (int)strlen(statusText) ? statusText[c] : ' ';
        TextAt(x + cx, y, one, 1, pText);
    }
}

static void DrawStatusLine(void)
{
    Bevel(win->BorderLeft + 4, statY, win->Width - win->BorderLeft - win->BorderRight - 8, fh + 4, TRUE);
    DrawStatus();
}

/* The text and the bar together, drawn once. pct 0 to 100, BAR_BUSY or
   BAR_NONE; text NULL: as it is. */
static void SetStatusBar(const char *text, int pct)
{
    BOOL same = (pct == barPct && pct != BAR_BUSY) ? TRUE : FALSE;
    if (pct > 100) pct = 100;
    barPct = pct;
    if (pct == BAR_BUSY) barStep++;
    if (text && strcmp(text, statusText)) { CopyStr(statusText, text, sizeof statusText); same = FALSE; }
    if (!same && win && overlay == OV_NONE) DrawStatus();
}

static void SetBar(int pct) { SetStatusBar(NULL, pct); }

/* ------------------------------------------------------------ layout */
static void PlacePage(void)
{
    int i, x, col = 0, lastCols = 0, row = 0, top = conY + headH;
    for (i = 0; i < nwid; i++) {
        struct Widget *w = &wid[i];
        if ((w->pages & PB_BAR) || !(w->pages & PB(page))) continue;
        if (w->cols > 1 && w->type != W_BIG) {
            if (w->cols != lastCols || col >= w->cols || (w->flags & WF_LEAD)) {
                if (lastCols > 1) row++;
                col = 0;
                lastCols = w->cols;
            }
            x = conX + ((w->flags & WF_GROUP) ? labW : 0);
            w->w = (conW - (x - conX)) / w->cols - (w->type == W_BUTTON ? 8 : 0);
            w->x = x + col * ((conW - (x - conX)) / w->cols);
            w->y = top + row * rowH;
            w->h = ctlH;
            col++;
            continue;
        }
        if (lastCols > 1) row++;
        lastCols = 0;
        w->x = conX;
        w->w = conW;
        w->y = top + row * rowH;
        w->h = w->rows * rowH - (rowH - ctlH);
        if (w->type == W_VIEW) w->h = conY + conH - w->y;
        row += w->rows;
    }
}

/* The height of the window with rows of r pixels, and with a heading or not */
static int WindowHeight(int bars, int rows, int r, BOOL head)
{
    return bars + 2 + rows * r + (head ? fh + 8 : 0) + 3 + (fh + 6) + 2 + (fh + 5) + 1;
}

/* The tallest rows that fit a window of h pixels, a heading above them if there
   is room. FALSE: not even the smallest rows do. */
static BOOL FitRows(int bars, int h)
{
    int r;
    for (r = fh + 8; r > fh + 4 && WindowHeight(bars, 12, r, TRUE) > h; r--) ;
    headH = WindowHeight(bars, 12, r, TRUE) <= h ? fh + 8 : 0;
    if (!headH) for (r = fh + 8; r > fh + 3 && WindowHeight(bars, 12, r, FALSE) > h; r--) ;
    rowH = r;
    ctlH = r - 2;
    return WindowHeight(bars, 12, r, headH ? TRUE : FALSE) <= h ? TRUE : FALSE;
}

#define FULL_W (75 * fw + 30)          /* inside the borders */

static void Layout(void)
{
    static const int share[7] = { 7, 6, 10, 8, 14, 7, 15 };
    struct Widget *bar[7];
    int n = 7, bars = win->BorderTop + win->BorderBottom, hadW = conW;
    int ix = win->BorderLeft, iy = win->BorderTop, i, x, total = 0, room;
    int iw = win->Width - win->BorderLeft - win->BorderRight;
    int ih = win->Height - win->BorderTop - win->BorderBottom;
    int btnH = fh + 6;

    fullW = FULL_W + win->BorderLeft + win->BorderRight;
    fullH = WindowHeight(bars, 12, fh + 3, FALSE);
    small = (!FitRows(bars, win->Height) || win->Width < fullW) ? TRUE : FALSE;
    if (small) focus = NULL;
    statY = iy + ih - fh - 5;
    barY = statY - btnH - 2;
    if (small) {
        bar[0] = smStop; bar[1] = smHide; bar[2] = smBig;
        n = 3;
        navX = ix + 4;
        navY = iy + 2;
    } else {
        navX = ix + 4;
        navY = iy + 2;
        navW = 13 * fw + 10;
        navH = barY - 3 - navY;
        conX = navX + navW + 10;
        conY = navY;
        conW = ix + iw - 6 - conX;
        conH = navH;
        labW = 26 * fw;
        PlacePage();
        if (hadW > conW) RewrapLog();
        bar[0] = btStart; bar[1] = btStop; bar[2] = btCopy;
        bar[3] = btStatus; bar[4] = btServer; bar[5] = btHide; bar[6] = btSave;
    }

    for (i = 0; i < n; i++) total += small ? 1 : share[i];
    room = iw - 8 - (n - 1) * 4;
    for (i = 0, x = navX; i < n; i++) {
        bar[i]->x = x;
        bar[i]->y = barY;
        bar[i]->w = i == n - 1 ? ix + iw - 4 - x : room * (small ? 1 : share[i]) / total;
        bar[i]->h = btnH;
        x += bar[i]->w + 4;
    }
}

static void DrawPage(void)
{
    static char title[80];
    int i;
    if (!win || small) return;
    HideTip();
    PlacePage();
    Box(conX - 6, conY, conW + 8, conH + 1, pBack);
    blank = TRUE;
    if (headH) {
        TextAt(conX, conY + 1, pageHead[page], conW / fw, pHi);
        Box(conX, conY + fh + 3, conW, 1, pShadow);
        Box(conX, conY + fh + 4, conW, 1, pShine);
    }
    for (i = 0; i < nwid; i++)
        if (!(wid[i].pages & PB_BAR) && (wid[i].pages & PB(page))) DrawWidget(&wid[i]);
    blank = FALSE;
    CopyStr(title, "whdsync " APP_RELEASE " - ", sizeof title);
    AppendStr(title, pageHead[page], sizeof title);
    SetWindowTitles(win, (UBYTE *)title, (UBYTE *)-1);
}

static void DrawAll(void)
{
    int i, ix, iw;
    if (!win) return;
    if (small) { DrawSmall(); return; }
    ix = win->BorderLeft;
    iw = win->Width - win->BorderLeft - win->BorderRight;
    Box(ix, win->BorderTop, iw, win->Height - win->BorderTop - win->BorderBottom, pBack);
    blank = TRUE;
    DrawNav();
    DrawPage();
    blank = TRUE;
    for (i = 0; i < nwid; i++) if (wid[i].pages & PB_BAR) DrawWidget(&wid[i]);
    blank = FALSE;
    DrawStatusLine();
}

static void CheckBase(void);

static void GoPage(int p)
{
    if (page == P_SETUP) CheckBase();        /* another whdsync folder: its settings */
    focus = NULL;
    held = NULL;
    page = p;
    if (!strncmp(statusText, "First time", 10)) SetStatus("Ready");
    if (win && !small && overlay == OV_NONE) { DrawNav(); DrawPage(); }
}

/* ----------------------------------------------------- status and log */
static void SetStatus(const char *text)
{
    if (!strcmp(text, statusText)) return;
    CopyStr(statusText, text, sizeof statusText);
    if (win && overlay == OV_NONE) DrawStatus();
}

static int LogCols(void)
{
    int n = conW ? (conW - 26) / fw : 60;
    return n < 20 ? 20 : n;
}

static void AddLogPiece(const char *s, int len, BOOL more)
{
    int ind = more ? 2 : 0, total = 1 + ind + len + 1;     /* 255 at the most */
    char *p = (char *)AllocMem(total, MEMF_PUBLIC);
    if (!p) return;
    p[0] = (char)total;                                    /* for FreeMem */
    if (more) p[1] = p[2] = ' ';
    CopyStr(p + 1 + ind, s, len + 1);
    if (nLog == MAX_LOG) {
        int i;
        FreeMem(logLine[0], (ULONG)(UBYTE)logLine[0][0]);
        for (i = 1; i < MAX_LOG; i++) logLine[i - 1] = logLine[i];
        nLog--;
        if (!logFollow && logTop > 0) logTop--;
    }
    logLine[nLog++] = p;
    viewDirty = TRUE;
}

/* Adds a line to the Output page, broken at spaces where it is too long. */
static void AddLog(const char *line)
{
    int cols = LogCols(), len, brk;
    BOOL more = FALSE;
    if (cols > 200) cols = 200;
    while (*line == ' ' && (int)strlen(line) > cols) line++;
    for (;;) {
        int room = more ? cols - 2 : cols;
        len = (int)strlen(line);
        if (len <= room) { AddLogPiece(line, len, more); return; }
        for (brk = room; brk > room / 2 && line[brk] != ' '; brk--) ;
        if (line[brk] != ' ') brk = room;
        AddLogPiece(line, brk, more);
        line += brk;
        while (*line == ' ') line++;
        if (!*line) return;
        more = TRUE;
    }
}

static void AddLog2(const char *a, const char *b)
{
    static char line[LINE_SIZE];
    CopyStr(line, a, sizeof line);
    AppendStr(line, b, sizeof line);
    AddLog(line);
}

#define RULE "----------------------------------------------------------"

/* The page has become narrower: the lines made before are broken again */
static void RewrapLog(void)
{
    char **old;
    int i, n = nLog;
    if (!n || !(old = (char **)AllocMem((ULONG)n * sizeof *old, MEMF_PUBLIC))) return;
    for (i = 0; i < n; i++) old[i] = logLine[i];
    nLog = 0;
    for (i = 0; i < n; i++) {
        AddLog(old[i] + 1);
        FreeMem(old[i], (ULONG)(UBYTE)old[i][0]);
    }
    FreeMem(old, (ULONG)n * sizeof *old);
}

/* A window too small for the pages shows the end of the output instead, with
   three buttons and the status line. */
static int TailPart(const char *s, int cols)
{
    int len = (int)strlen(s), brk;
    if (len <= cols || !strncmp(s, "----", 4)) return len;     /* (a rule is just cut off) */
    for (brk = cols; brk > cols / 2 && s[brk] != ' '; brk--) ;
    return s[brk] == ' ' ? brk + 1 : cols;
}

static void DrawTail(void)
{
    char part[256];
    int x = win->BorderLeft + 4, y = navY, w = win->Width - win->BorderLeft - win->BorderRight - 8;
    int h = barY - 3 - y, rows = (h - 4) / (fh + 1), cols = (w - 10) / fw, i, need = 0, row = 0, skip, len;
    Bevel(x, y, w, h, TRUE);
    if (cols < 1) return;
    for (i = nLog; i > 0 && need < rows; ) {
        const char *s = logLine[--i] + 1;
        do { need++; s += TailPart(s, cols); } while (*s);
    }
    skip = need > rows ? need - rows : 0;
    for (; i < nLog; i++) {
        const char *s = logLine[i] + 1;
        do {
            len = TailPart(s, cols);
            CopyStr(part, s, len + 1);
            if (skip > 0) skip--;
            else TextPad(x + 5, y + 2 + row++ * (fh + 1), part, cols, pText, pBack);
            s += len;
        } while (*s);
    }
    for (; row < rows; row++) TextPad(x + 5, y + 2 + row * (fh + 1), "", cols, pText, pBack);
}

static void DrawSmall(void)
{
    int i;
    Box(win->BorderLeft, win->BorderTop, win->Width - win->BorderLeft - win->BorderRight,
        win->Height - win->BorderTop - win->BorderBottom, pBack);
    DrawTail();
    for (i = 0; i < nwid; i++) if (wid[i].pages & PB_SMALL) DrawWidget(&wid[i]);
    DrawStatusLine();
    SetWindowTitles(win, (UBYTE *)"whdsync " APP_RELEASE, (UBYTE *)-1);
}

static void FlushViews(void)
{
    if (!viewDirty) return;
    viewDirty = FALSE;
    if (win && small) { if (overlay == OV_NONE) DrawTail(); return; }
    if (win && page == P_OUT && overlay == OV_NONE) DrawWidget(vwOut);
}

static void FreeLog(void)
{
    while (nLog > 0) { nLog--; FreeMem(logLine[nLog], (ULONG)(UBYTE)logLine[nLog][0]); }
}

static void ClearLog(void)
{
    FreeLog();
    logTop = 0;
    logFollow = viewDirty = TRUE;
}

/* ----------------------------------------------------------- tooltips */
/* A small window of its own without a border, opened without being made
   the active one, so what is under it comes back by itself. */
static struct Window *tip = NULL;
static struct Widget *hover = NULL;
static int hoverTicks = 0;

static void HideTip(void)
{
    if (tip) { CloseWindow(tip); tip = NULL; }
    hoverTicks = 0;
}

static void ShowTip(const char *text, int px, int py)
{
    struct NewWindow nw;
    const char *p, *e;
    int lines = 0, wide = 0, w, h, x, y, len;
    int bg = pShine, fg = (v36 || pShadow != pShine) ? pShadow : pText;
    if (tip || !text || !text[0]) return;
    for (p = text; ; p = e + 1) {
        for (e = p; *e && *e != '\n'; e++) ;
        if (e - p > wide) wide = (int)(e - p);
        lines++;
        if (!*e) break;
    }
    w = wide * fw + 12;
    h = lines * (fh + 1) + 5;
    x = win->LeftEdge + px + 8;
    y = win->TopEdge + py + 14;
    if (x + w > win->WScreen->Width) x = win->WScreen->Width - w;
    if (y + h > win->WScreen->Height) y = win->TopEdge + py - h - 6;
    if (x < 0 || y < 0 || w > win->WScreen->Width) return;
    memset(&nw, 0, sizeof nw);
    nw.LeftEdge = x; nw.TopEdge = y; nw.Width = w; nw.Height = h;
    nw.DetailPen = nw.BlockPen = 0xFF;
    nw.Flags = WFLG_BORDERLESS | WFLG_SMART_REFRESH | WFLG_NOCAREREFRESH;
    nw.Type = CUSTOMSCREEN;
    nw.Screen = win->WScreen;
    if (!v36 || (win->WScreen->Flags & SCREENTYPE) == WBENCHSCREEN) nw.Type = WBENCHSCREEN;
    if (ownScreen) nw.Type = CUSTOMSCREEN;
    if (v36 && !ownScreen) {
        struct TagItem tags[2];
        tags[0].ti_Tag = WA_PubScreen; tags[0].ti_Data = (ULONG)win->WScreen;
        tags[1].ti_Tag = TAG_DONE; tags[1].ti_Data = 0;
        nw.Type = PUBLICSCREEN;
        tip = OpenWindowTagList(&nw, tags);
    } else {
        tip = OpenWindow(&nw);
    }
    if (!tip) return;
    SetFont(tip->RPort, win->RPort->Font);
    SetAPen(tip->RPort, fg);
    RectFill(tip->RPort, 0, 0, w - 1, h - 1);
    SetAPen(tip->RPort, bg);
    RectFill(tip->RPort, 2, 1, w - 3, h - 2);
    SetAPen(tip->RPort, fg);
    SetDrMd(tip->RPort, JAM1);
    for (p = text, y = 3; ; p = e + 1, y += fh + 1) {
        for (e = p; *e && *e != '\n'; e++) ;
        len = (int)(e - p);
        Move(tip->RPort, 6, y + fbase);
        if (len) Text(tip->RPort, (STRPTR)p, len);
        if (!*e) break;
    }
}

/* -------------------------------------------------- what is in front */
static void CloseOverlay(void)
{
    int was = overlay, i;
    overlay = OV_NONE;
    if (!win) return;
    if (was == OV_DROP) {
        DrawPage();
        for (i = 0; i < nwid; i++) if (OnPage(&wid[i]) && (wid[i].pages & PB_BAR)) DrawWidget(&wid[i]);
        DrawStatus();
    } else {
        DrawAll();
    }
}

static void OverlayBox(void)
{
    Box(ovX, ovY, ovW, ovH, pBack);
    Bevel(ovX, ovY, ovW, ovH, FALSE);
    Box(ovX + 4, ovY + ovH, ovW, 2, pShadow);           /* its shadow */
    Box(ovX + ovW, ovY + 3, 4, ovH, pShadow);
}

/* --- the list a choice drops down --- */
static struct Widget *dropFor = NULL;
static int dropCount = 0;

static void DrawDropRow(int i)
{
    int y = ovY + 2 + i * (fh + 3);
    BOOL on = i == ovSel ? TRUE : FALSE;
    Box(ovX + 2, y, ovW - 4, fh + 3, on ? pFill : pBack);
    TextAt(ovX + 6, y + 1, dropFor->items[i], (ovW - 10) / fw, on ? pFillText : pText);
}

static void OpenDrop(struct Widget *w)
{
    int i;
    HideTip();
    dropFor = w;
    for (dropCount = 0; w->items[dropCount]; dropCount++) ;
    ovSel = (int)w->val;
    ovX = CtlX(w); ovW = CtlW(w) - 4;
    ovH = dropCount * (fh + 3) + 4;
    ovY = w->y + ctlH;
    if (ovY + ovH + 2 > conY + conH) ovY = w->y - ovH - 2;
    if (ovY < conY) ovY = conY + conH - ovH - 2;
    if (ovY < win->BorderTop) ovY = win->BorderTop;
    overlay = OV_DROP;
    OverlayBox();
    for (i = 0; i < dropCount; i++) DrawDropRow(i);
}

static int DropAt(int mx, int my)
{
    int i = (my - ovY - 2) / (fh + 3);
    if (mx < ovX || mx >= ovX + ovW || my < ovY + 2 || i < 0 || i >= dropCount) return -1;
    return i;
}

static void DropMove(int i)
{
    int old = ovSel;
    if (i < 0 || i >= dropCount || i == ovSel) return;
    ovSel = i;
    if (old >= 0) DrawDropRow(old);
    DrawDropRow(i);
}

static void DropDone(int i)
{
    struct Widget *w = dropFor;
    CloseOverlay();
    if (i >= 0 && i != w->val) { SetV(w, i); OnChange(w); }
}

/* --- a question, with up to four buttons --- */
static const char *askText;
static long askUnseen = 0;          /* the answer when there is no window: tests */
static char askBtn[4][32], askHot[4];
static int askN = 0, askAnswer = -1, askBX[4], askBW[4], askBY;

static void DrawAskButton(int i, BOOL down)
{
    Button(askBX[i], askBY, askBW[i], fh + 6, askBtn[i], down, FALSE, &askHot[i]);
}

static void DrawAsk(void)
{
    const char *p = askText, *e;
    int y = ovY + 8, i;
    static char line[100];
    OverlayBox();
    for (;; p = e + 1, y += fh + 2) {
        for (e = p; *e && *e != '\n'; e++) ;
        CopyStr(line, p, (e - p) + 1 < (int)sizeof line ? (int)(e - p) + 1 : (int)sizeof line);
        TextAt(ovX + 14, y, line, (ovW - 28) / fw, pText);
        if (!*e) break;
    }
    for (i = 0; i < askN; i++) DrawAskButton(i, FALSE);
}

/* Where the question and its buttons are in the window as it is now */
static void PlaceAsk(void)
{
    const char *p, *e;
    int lines = 1, wide = 0, n, i, j, total = 0, x;
    for (p = askText; ; p = e + 1) {
        for (e = p; *e && *e != '\n'; e++) ;
        if (e - p > wide) wide = (int)(e - p);
        if (!*e) break;
        lines++;
    }
    for (i = 0; i < askN; i++) {
        for (n = 0, j = 0; askBtn[i][j]; j++) if (askBtn[i][j] != '_') n++;
        askBW[i] = n * fw + 24;
        total += askBW[i] + 8;
    }
    ovW = wide * fw + 28;
    if (total + 20 > ovW) ovW = total + 20;
    ovH = lines * (fh + 2) + fh + 6 + 22;
    ovX = (win->Width - ovW) / 2;
    ovY = win->BorderTop + (win->Height - win->BorderTop - ovH) / 2;
    if (ovX < win->BorderLeft) ovX = win->BorderLeft;
    askBY = ovY + ovH - fh - 6 - 7;
    if (askN == 1) askBX[0] = ovX + (ovW - askBW[0]) / 2;
    else for (i = 0, x = ovX + 10; i < askN; i++) {
        askBX[i] = i == askN - 1 ? ovX + ovW - 10 - askBW[i] : x;
        x += askBW[i] + 8;
    }
}

/* Shows text with the buttons given as "_Yes|_No" and waits. The answer is
   counted from 1, and the last button is 0. In the background, or in a window
   too small for it, whdsync first comes up in full. */
static long Ask(const char *gadgets, const char *text)
{
    const char *p, *e;
    BOOL wasSmall = FALSE;
    int i;
    askText = text;
    if (!win) ComeBack();
    if (!win) return askUnseen;
    if (overlay != OV_NONE) CloseOverlay();
    HideTip();
    held = NULL;
    if (small) { wasSmall = TRUE; SmallWindow(FALSE); }
    if (!win) return askUnseen;
    for (p = gadgets, askN = 0; askN < 4; p = e + 1) {
        for (e = p; *e && *e != '|'; e++) ;
        CopyStr(askBtn[askN], p, (e - p) + 1 < 32 ? (int)(e - p) + 1 : 32);
        askN++;
        if (!*e) break;
    }
    PlaceAsk();
    askAnswer = -1;
    ovSel = -1;
    overlay = OV_ASK;
    KeepRoom(TRUE);
    DrawAsk();
    while (askAnswer < 0 && overlay == OV_ASK) HandleEvents(TRUE);
    CloseOverlay();
    KeepRoom(FALSE);
    if (wasSmall && win && !small) SmallWindow(TRUE);
    i = askAnswer < 0 ? askN - 1 : askAnswer;
    return i == askN - 1 ? 0 : i + 1;
}

/* --- choosing a drawer, or a screen mode, where there is no ASL requester
   for it (1.3; 2.x for the modes) --- */
#define PICK_MAX  150
#define PICK_NAME 48
static BOOL pickModes = FALSE;          /* it is a list of screen modes */
static int pickMode = -1;               /* the one clicked */
static char *pickList = NULL;           /* PICK_MAX names */
static char pickPath[PATH_SIZE];
static int pickN = 0, pickTop = 0, pickRows = 8, pickDone = 0;   /* 1 use it, 2 cancel */
static int pickBX[3], pickBW[3], pickBY;
static const char *const pickBtn[3] = { "_Use this drawer", "_Go up", "_Cancel" };

static void PickAdd(const char *name)
{
    int i, j;
    if (pickN >= PICK_MAX || !name[0]) return;
    for (i = 0; i < pickN && strcmp(pickList + i * PICK_NAME, name) < 0; i++) ;
    for (j = pickN; j > i; j--)
        memcpy(pickList + j * PICK_NAME, pickList + (j - 1) * PICK_NAME, PICK_NAME);
    CopyStr(pickList + i * PICK_NAME, name, PICK_NAME);
    pickN++;
}

/* The drawers in pickPath, or the disks and assigned names when it is "" */
static void PickRead(void)
{
    pickN = pickTop = 0;
    if (!pickPath[0]) {
        /* The list of devices, as DosBase has held it since 1.0. Names are
           copied out with task switching off, because the list can change. */
        struct DosInfo *di = (struct DosInfo *)
            BADDR(((struct RootNode *)((struct DosLibrary *)DOSBase)->dl_Root)->rn_Info);
        struct DeviceList *dl;
        Forbid();
        for (dl = (struct DeviceList *)BADDR(di->di_DevInfo); dl; dl = (struct DeviceList *)BADDR(dl->dl_Next)) {
            const UBYTE *b = (const UBYTE *)BADDR(dl->dl_Name);
            char name[PICK_NAME];
            int n, i;
            if (dl->dl_Type != DLT_VOLUME && dl->dl_Type != DLT_DIRECTORY) continue;
            if (dl->dl_Type == DLT_VOLUME && !dl->dl_Task) continue;     /* not in a drive now */
            n = b[0];
            if (n > PICK_NAME - 2) n = PICK_NAME - 2;
            for (i = 0; i < n; i++) name[i] = (char)b[i + 1];
            name[n] = ':';
            name[n + 1] = 0;
            PickAdd(name);
        }
        Permit();
    } else {
        struct FileInfoBlock *fib = (struct FileInfoBlock *)AllocMem(sizeof *fib, MEMF_PUBLIC);
        BPTR lock = Lock((STRPTR)pickPath, ACCESS_READ);
        if (fib && lock && Examine(lock, fib))
            while (ExNext(lock, fib)) if (fib->fib_DirEntryType > 0) PickAdd((const char *)fib->fib_FileName);
        if (lock) UnLock(lock);
        if (fib) FreeMem(fib, sizeof *fib);
    }
}

static void PickUp(void)
{
    int n = (int)strlen(pickPath);
    if (n && pickPath[n - 1] == '/') n--;
    if (n && pickPath[n - 1] == ':') n = 0;
    while (n > 0 && pickPath[n - 1] != '/' && pickPath[n - 1] != ':') n--;
    if (n > 1 && pickPath[n - 1] == '/') n--;
    pickPath[n] = 0;
    PickRead();
}

static void DrawPick(BOOL all)
{
    int i, n = (ovW - 40) / fw;
    if (all) {
        OverlayBox();
        TextAt(ovX + 10, ovY + 5, pickModes ? "Click the resolution whdsync's own screen should have."
               : "Open a drawer by clicking its name, then \"Use this drawer\".", (ovW - 16) / fw, pText);
        Bevel(ovX + 8, ovY + fh + 10, ovW - 16, fh + 4, TRUE);
        Bevel(ovX + 8, ovY + 2 * fh + 18, ovW - 16, pickRows * (fh + 2) + 4, TRUE);
        for (i = pickModes ? 2 : 0; i < 3; i++)
            Button(pickBX[i], pickBY, pickBW[i], fh + 6, pickBtn[i], FALSE, (i == 0 && !pickPath[0]) ? TRUE : FALSE, NULL);
    }
    TextPad(ovX + 14, ovY + fh + 12, pickPath[0] ? pickPath : pickModes ? "Name, and size in pixels" : "(choose a disk)", (ovW - 28) / fw, pHi, pBack);
    for (i = 0; i < pickRows; i++) {
        const char *s = pickTop + i < pickN ? pickList + (pickTop + i) * PICK_NAME : "";
        if (pickN == 0 && i == 0) s = pickPath[0] ? "(no drawers inside this one)" : "";
        TextPad(ovX + 14, ovY + 2 * fh + 20 + i * (fh + 2), s, n, pText, pBack);
    }
    ArrowDown(ovX + ovW - 24, ovY + 2 * fh + 18 + pickRows * (fh + 2) - 4, pickTop + pickRows < pickN ? pText : pBack);
    for (i = 0; i < 4; i++) Box(ovX + ovW - 21 - i, ovY + 2 * fh + 21 + i, 2 + 2 * i, 1, pickTop > 0 ? pText : pBack);
}

static void PickClick(int mx, int my)
{
    int i, y0 = ovY + 2 * fh + 20;
    for (i = 0; i < 3; i++)
        if (mx >= pickBX[i] && mx < pickBX[i] + pickBW[i] && my >= pickBY && my < pickBY + fh + 6) {
            if (pickModes && i < 2) return;
            if (i == 0 && pickPath[0]) pickDone = 1;
            else if (i == 1) { PickUp(); DrawPick(TRUE); }
            else if (i == 2) pickDone = 2;
            return;
        }
    i = (my - y0) / (fh + 2);
    if (my < y0 || i >= pickRows || mx < ovX + 8 || mx > ovX + ovW - 8) return;
    if (mx > ovX + ovW - 32) {                          /* the arrows at the right */
        if (i < pickRows / 2) pickTop -= pickRows - 1; else pickTop += pickRows - 1;
        if (pickTop > pickN - pickRows) pickTop = pickN - pickRows;
        if (pickTop < 0) pickTop = 0;
        DrawPick(FALSE);
        return;
    }
    if (pickModes) {
        if (pickTop + i < pickN) { pickMode = pickTop + i; pickDone = 1; }
    } else if (pickTop + i < pickN) {
        static char next[PATH_SIZE];
        if (JoinPath(pickPath, pickList + (pickTop + i) * PICK_NAME, next, sizeof next)) {
            CopyStr(pickPath, next, sizeof pickPath);
            PickRead();
            DrawPick(TRUE);
        }
    }
}

static void PlacePick(void)
{
    int i, x;
    ovW = 62 * fw;
    if (ovW > win->Width - 20) ovW = win->Width - 20;
    ovH = win->Height - win->BorderTop - 20;
    pickRows = (ovH - 3 * fh - 36) / (fh + 2);
    if (pickRows > 16) pickRows = 16;
    ovH = pickRows * (fh + 2) + 3 * fh + 36;
    ovX = (win->Width - ovW) / 2;
    ovY = win->BorderTop + (win->Height - win->BorderTop - ovH) / 2;
    pickBY = ovY + ovH - fh - 10;
    for (i = 0, x = ovX + 8; i < 3; i++) {
        pickBW[i] = ((int)strlen(pickBtn[i]) - 1) * fw + 20;
        pickBX[i] = i == 2 ? ovX + ovW - 8 - pickBW[i] : x;
        x += pickBW[i] + 8;
    }
}

/* Shows the list and waits. TRUE: something was chosen. */
static BOOL PickRun(void)
{
    BOOL wasSmall = small;
    if (small) SmallWindow(FALSE);
    if (!win) return FALSE;
    HideTip();
    PlacePick();
    pickDone = 0;
    overlay = OV_PICK;
    KeepRoom(TRUE);
    DrawPick(TRUE);
    while (!pickDone && overlay == OV_PICK) HandleEvents(TRUE);
    CloseOverlay();
    KeepRoom(FALSE);
    if (wasSmall && win && !small) SmallWindow(TRUE);
    return pickDone == 1 ? TRUE : FALSE;
}

/* What was in front of the page, once more, after the window has changed */
static void RedrawOverlay(void)
{
    if (!win || small) return;
    if (overlay == OV_ASK) { PlaceAsk(); DrawAsk(); }
    else if (overlay == OV_PICK) { PlacePick(); DrawPick(TRUE); }
}

static BOOL PickDrawerOwn(const char *start, char *out, int size)
{
    BPTR lock;
    BOOL ok;
    pickList = (char *)AllocMem(PICK_MAX * PICK_NAME, MEMF_PUBLIC);
    if (!pickList) return FALSE;
    CopyStr(pickPath, start, sizeof pickPath);
    lock = pickPath[0] ? Lock((STRPTR)pickPath, ACCESS_READ) : 0;
    if (lock) UnLock(lock); else pickPath[0] = 0;
    PickRead();
    pickModes = FALSE;
    ok = PickRun();
    FreeMem(pickList, PICK_MAX * PICK_NAME);
    pickList = NULL;
    if (!ok) return FALSE;
    return CopyStr(out, pickPath, size);
}

static BOOL PickDrawer(const char *title, const char *start, char *out, int size)
{
    if (v36 && !AslBase) AslBase = OpenLibrary((STRPTR)"asl.library", 36);
    if (v36 && AslBase) {
        struct FileRequester *fr;
        struct TagItem tags[5];
        BOOL ok = FALSE;
        tags[0].ti_Tag = ASLFR_TitleText;     tags[0].ti_Data = (ULONG)title;
        tags[1].ti_Tag = ASLFR_InitialDrawer; tags[1].ti_Data = (ULONG)start;
        tags[2].ti_Tag = ASLFR_Window;        tags[2].ti_Data = (ULONG)win;
        tags[3].ti_Tag = ASLFR_DrawersOnly;   tags[3].ti_Data = TRUE;   /* V38; 2.x ignores it */
        tags[4].ti_Tag = TAG_DONE;            tags[4].ti_Data = 0;
        fr = (struct FileRequester *)AllocAslRequest(ASL_FileRequest, tags);
        if (fr) {
            if (AslRequest(fr, NULL)) ok = CopyStr(out, (const char *)fr->fr_Drawer, size);
            FreeAslRequest(fr);
            return ok;
        }
    }
    return PickDrawerOwn(start, out, size);
}

/* ------------------------------------------------------ mouse and keys */
static struct Widget *WidgetAt(int mx, int my)
{
    int i;
    for (i = 0; i < nwid; i++) {
        struct Widget *w = &wid[i];
        if (!OnPage(w)) continue;
        if (mx >= w->x && mx < w->x + w->w && my >= w->y && my < w->y + w->h) return w;
    }
    return NULL;
}

static void Focus(struct Widget *w)
{
    struct Widget *old = focus;
    if (w == old) return;
    focus = w;
    if (old) Redraw(old);
    if (w) Redraw(w);
}

static void StepNum(struct Widget *w, long by)
{
    long v = w->val + by;
    if (v < w->min) v = w->min;
    if (v > w->max) v = w->max;
    if (v != w->val) { SetV(w, v); OnChange(w); }
}

static void ScrollView(struct Widget *w, int by)
{
    int *top = ViewTop(w), old = *top, max = ViewCount(w) - ViewRows(w);
    if (w == vwOut) logFollow = FALSE;
    *top += by;
    ViewLimit(w);
    if (w == vwOut && *top >= max) logFollow = TRUE;
    if (*top != old) Redraw(w);
}

static void BrowseOther(struct Widget *w);
static BOOL NamesReady(int id);

static void BrowseFor(struct Widget *w)
{
    static char path[PATH_SIZE];
    if (w == strOther) { BrowseOther(w); return; }
    if (!PickDrawer(w->label, w->buf, path, sizeof path)) return;
    SetT(w, path);
    OnChange(w);
    if (w == strCopyDest) NamesReady(0);
}

static void DragTo(struct Widget *w, int mx, int my)
{
    if (w->type == W_NUM && heldPart == 3) {
        int bx, bw;
        long v;
        NumParts(w, &bx, &bw);
        v = w->min + ((long)(mx - bx - 8) * (w->max - w->min) + (bw - 16) / 2) / (bw - 16);
        if (v < w->min) v = w->min;
        if (v > w->max) v = w->max;
        if (v != w->val) { SetV(w, v); OnChange(w); }
    } else if (w->type == W_VIEW && heldPart == 3) {
        int bh = w->h - 2 * ctlH, extra = ViewCount(w) - ViewRows(w);
        if (extra > 0) ScrollView(w, (int)((long)(my - w->y - ctlH) * extra / bh) - *ViewTop(w));
    }
}

static void Click(int mx, int my, BOOL shift)
{
    struct Widget *w;
    int i;
    showFocus = FALSE;
    if (!small && mx >= navX && mx < navX + navW && my >= navY && my < navY + navH) {
        i = (my - navY - 1) / NavRow();
        if (i < 12 && i < navCount) GoPage(navPage[i]);
        else if (i >= 12) DoAction(-1);
        return;
    }
    w = WidgetAt(mx, my);
    if (!w || (w->flags & WF_OFF)) { Focus(NULL); return; }
    heldPart = 0;
    switch (w->type) {
    case W_CHECK:
        Focus(w);
        if (!(w->flags & (WF_GROUP | WF_WIDE)) && mx > CtlX(w) + 40) return;
        SetV(w, !w->val);
        OnChange(w);
        return;
    case W_CHOICE:
        if (mx < CtlX(w)) return;
        Focus(w);
        if (shift) {                      /* as a cycle gadget: straight to the next */
            for (i = 0; w->items[i]; i++) ;
            SetV(w, (w->val + 1) % i);
            OnChange(w);
        } else OpenDrop(w);
        return;
    case W_BIG:
        Focus(w);
        i = (mx - w->x) / (w->w / w->cols);
        if (i < w->cols) { SetV(w, i); OnChange(w); }
        return;
    case W_STR:
        if (mx < CtlX(w)) return;
        if ((w->flags & WF_DRAWER) && mx >= CtlX(w) + CtlW(w) - BtnW() - 6) { held = w; heldPart = 1; Redraw(w); return; }
        w->cur = w->off + (mx - CtlX(w) - 4) / fw;
        if (w->cur < 0) w->cur = 0;
        if (w->cur > (int)strlen(w->buf)) w->cur = (int)strlen(w->buf);
        if (focus == w) Redraw(w); else Focus(w);
        return;
    case W_NUM: {
        int bx, bw;
        NumParts(w, &bx, &bw);
        if (mx < CtlX(w)) return;
        Focus(w);
        held = w;
        if (mx < bx) { heldPart = 1; StepNum(w, -1); }
        else if (mx >= bx + bw && mx < bx + bw + 2 + BtnW()) { heldPart = 2; StepNum(w, 1); }
        else if (mx < bx + bw) { heldPart = 3; DragTo(w, mx, my); }
        else held = NULL;
        if (held) Redraw(w);
        return; }
    case W_VIEW:
        Focus(w);
        if (mx < w->x + w->w - 18) return;
        held = w;
        if (my < w->y + ctlH) { heldPart = 1; ScrollView(w, -3); }
        else if (my >= w->y + w->h - ctlH) { heldPart = 2; ScrollView(w, 3); }
        else { heldPart = 3; DragTo(w, mx, my); }
        Redraw(w);
        return;
    case W_BUTTON:
        held = w;
        Redraw(w);
        return;
    }
    Focus(NULL);
}

static void Release(int mx, int my)
{
    struct Widget *w = held;
    if (!w) return;
    held = NULL;
    Redraw(w);
    if (w->flags & WF_OFF) return;
    if (WidgetAt(mx, my) != w) return;            /* slid off it: changed their mind */
    if (w->type == W_BUTTON) DoAction(w->id);
    else if (w->type == W_STR && heldPart == 1) BrowseFor(w);
}

/* Ten times a second while the window is active */
static void Tick(int mx, int my)
{
    struct Widget *w;
    static int lastX = -1, lastY = -1;
    if (overlay == OV_DROP) { DropMove(DropAt(mx, my)); return; }
    if (overlay != OV_NONE) return;
    if (held) {
        if (held->type == W_NUM && heldPart < 3) StepNum(held, heldPart == 1 ? -1 : 1);
        else if (held->type == W_VIEW && heldPart < 3) ScrollView(held, heldPart == 1 ? -3 : 3);
        else DragTo(held, mx, my);
        return;
    }
    w = WidgetAt(mx, my);
    if (w != hover) { HideTip(); hover = w; }
    if (mx != lastX || my != lastY) { if (!tip) hoverTicks = 0; lastX = mx; lastY = my; }
    else if (w && w->help && ++hoverTicks == 7) ShowTip(w->help, mx, my);
}

static void NextFocus(int dir)
{
    int i = focus ? (int)(focus - wid) : (dir > 0 ? -1 : nwid), n;
    showFocus = TRUE;
    for (n = 0; n < nwid; n++) {
        i += dir;
        if (i >= nwid) i = 0;
        if (i < 0) i = nwid - 1;
        if (!OnPage(&wid[i]) || (wid[i].flags & WF_OFF)) continue;
        if (wid[i].type == W_NOTE || wid[i].type == W_PANEL || wid[i].type == W_PREVIEW) continue;
        if (wid[i].type == W_STR) wid[i].cur = (int)strlen(wid[i].buf);
        Focus(&wid[i]);
        return;
    }
}

static void EditKey(struct Widget *w, int code, int ch, BOOL shift, BOOL ami)
{
    int len = (int)strlen(w->buf), i;
    if (code == CURSORLEFT)       w->cur = shift ? 0 : (w->cur > 0 ? w->cur - 1 : 0);
    else if (code == CURSORRIGHT) w->cur = shift ? len : (w->cur < len ? w->cur + 1 : len);
    else if (ami && (ch == 'x' || ch == 'X')) { w->buf[0] = 0; w->cur = 0; OnChange(w); }
    else if (code == 0x41) {                                         /* Backspace */
        if (w->cur == 0) return;
        for (i = w->cur - 1; i < len; i++) w->buf[i] = w->buf[i + 1];
        w->cur--;
        OnChange(w);
    } else if (code == 0x46) {                                       /* Del */
        if (w->cur >= len) return;
        for (i = w->cur; i < len; i++) w->buf[i] = w->buf[i + 1];
        OnChange(w);
    } else if (ch >= 32 && ch != 127 && !(ch >= 128 && ch < 160) && len < w->size - 1) {
        for (i = len + 1; i > w->cur; i--) w->buf[i] = w->buf[i - 1];
        w->buf[w->cur++] = (char)ch;
        OnChange(w);
    } else return;
    Redraw(w);
}

/* The letter underlined on each button of the bottom row */
static BOOL HotKey(int ch)
{
    int i, j;
    if (ch >= 'A' && ch <= 'Z') ch += 32;
    if (ch == 'a' && !small) { DoAction(-1); return TRUE; }          /* Advanced */
    for (i = 0; i < nwid; i++) {
        const char *l = wid[i].label;
        if (wid[i].type != W_BUTTON || !OnPage(&wid[i]) || (wid[i].flags & WF_OFF)) continue;
        for (j = 0; l[j]; j++) {
            int c = l[j + 1];
            if (l[j] != '_') continue;
            if (c >= 'A' && c <= 'Z') c += 32;
            if (c == ch) { DoAction(wid[i].id); return TRUE; }
        }
    }
    return FALSE;
}

static void Key(int code, int ch, UWORD qual)
{
    BOOL shift = (qual & (IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT)) ? TRUE : FALSE;
    BOOL ami = (qual & (IEQUALIFIER_LCOMMAND | IEQUALIFIER_RCOMMAND)) ? TRUE : FALSE;
    struct Widget *w = focus;
    int i;

    HideTip();
    if (overlay == OV_ASK) {
        if (code == 0x44 || code == 0x43) askAnswer = 0;                 /* Return */
        else if (code == 0x45) askAnswer = askN - 1;                     /* Esc */
        else for (i = 0; i < askN; i++) if (askHot[i] && ((ch | 32) == (askHot[i] | 32))) askAnswer = i;
        return;
    }
    if (overlay == OV_DROP) {
        if (code == 0x45) DropDone(-1);
        else if (code == CURSORUP) DropMove(ovSel - 1);
        else if (code == CURSORDOWN) DropMove(ovSel + 1);
        else if (code == 0x44 || code == 0x43 || code == 0x40) DropDone(ovSel);
        return;
    }
    if (overlay == OV_PICK) {
        if (code == 0x45) pickDone = 2;
        else if ((code == 0x44 || code == 0x43) && pickPath[0]) pickDone = 1;
        else if (code == CURSORUP && pickTop > 0) { pickTop--; DrawPick(FALSE); }
        else if (code == CURSORDOWN && pickTop + pickRows < pickN) { pickTop++; DrawPick(FALSE); }
        return;
    }
    if (code == 0x42) { NextFocus(shift ? -1 : 1); return; }             /* Tab */
    if (code == 0x5F) {                                                  /* Help */
        if (w && w->help) ShowTip(w->help, w->x + 30, w->y);
        else if (hover && hover->help) ShowTip(hover->help, win->MouseX, win->MouseY);
        else if (!small) GoPage(P_HELP);
        return;
    }
    if (small && ((code >= 0x50 && code <= 0x59) || code == CURSORUP || code == CURSORDOWN)) return;
    if (code >= 0x50 && code <= 0x59) {                                  /* F1 to F10 */
        i = code - 0x50 + (shift ? 10 : 0);
        if (i < navCount) GoPage(navPage[i]);
        return;
    }
    if (w && w->type == W_STR) {
        if (code == 0x44 || code == 0x43 || code == 0x45) { Focus(NULL); return; }
        if (!ami || ch == 'x' || ch == 'X') { EditKey(w, code, ch, shift, ami); return; }
    }
    if (ami) { HotKey(ch); return; }
    if (w && showFocus && (code == 0x40 || code == 0x44)) {              /* Space, Return */
        if (w->type == W_CHECK) { SetV(w, !w->val); OnChange(w); return; }
        if (w->type == W_CHOICE) { OpenDrop(w); return; }
        if (w->type == W_BUTTON) { DoAction(w->id); return; }
    }
    if (w && w->type == W_NUM && (code == CURSORLEFT || code == CURSORRIGHT)) {
        StepNum(w, code == CURSORLEFT ? -1 : 1);
        return;
    }
    if (w && w->type == W_BIG && (code == CURSORLEFT || code == CURSORRIGHT)) {
        i = (int)w->val + (code == CURSORLEFT ? -1 : 1);
        if (i >= 0 && i < w->cols) { SetV(w, i); OnChange(w); }
        return;
    }
    if (code == CURSORUP || code == CURSORDOWN) {
        struct Widget *view = page == P_OUT ? vwOut : page == P_HELP ? vwHelp : NULL;
        if (view) {
            i = shift ? ViewRows(view) - 1 : 1;
            ScrollView(view, code == CURSORUP ? -i : i);
            return;
        }
        for (i = 0; i < navCount && navPage[i] != page; i++) ;
        i += code == CURSORUP ? -1 : 1;
        if (i >= 0 && i < navCount) GoPage(navPage[i]);
        return;
    }
    if (ch) HotKey(ch);
}

/* ================================================================== */
/* Reading retroplay.conf (the same rules lib.sh uses)                 */
/* ================================================================== */
static struct Setting *FindSetting(const char *key, int keyLen)
{
    struct Setting *s;
    for (s = settings; s->key; s++) {
        if ((int)strlen(s->key) == keyLen && strncmp(s->key, key, keyLen) == 0) return s;
    }
    return NULL;
}

/* For a settings line, where its key starts and how long it is.
   Comments, blank lines and anything not KEY=... give 0. */
static int LineKey(const char *line, const char **keyOut)
{
    const char *p = line, *k;
    while (*p == ' ' || *p == '\t') p++;
    k = p;
    while ((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z') ||
           (*p >= '0' && *p <= '9') || *p == '_') p++;
    if (p == k || *p != '=') return 0;
    *keyOut = k;
    return (int)(p - k);
}

/* The value of a KEY=value line: a quoted value runs to its closing
   quote; an unquoted one stops at a # that follows a space or tab. */
static void LineValue(const char *line, int keyLen, const char *key, char *out, int outSize)
{
    const char *v = key + keyLen + 1;
    int n = 0;
    if (*v == '"' || *v == '\'') {
        char q = *v++;
        while (v[n] && v[n] != q) n++;
    } else {
        while (v[n] && v[n] != '\n' && v[n] != '\r') {
            if (v[n] == '#' && n > 0 && (v[n - 1] == ' ' || v[n - 1] == '\t')) break;
            n++;
        }
        while (n > 0 && (v[n - 1] == ' ' || v[n - 1] == '\t')) n--;
    }
    if (n >= outSize) n = outSize - 1;
    memcpy(out, v, n);
    out[n] = 0;
    (void)line;
}

static BOOL confFound = FALSE;

static void LoadConf(void)
{
    struct Setting *s;
    static char line[LINE_SIZE];
    const char *key;
    int keyLen;
    BOOL atStart = TRUE;

    for (s = settings; s->key; s++) CopyStr(s->raw, s->def, RAW_SIZE);
    confFound = (NameThere(fConf) && OpenLines(fConf)) ? TRUE : FALSE;
    if (!confFound) return;
    /* A line longer than the buffer comes in pieces; only the first piece
       of a line can start a setting. */
    while (GetLine(line, sizeof line)) {
        int len = (int)strlen(line);
        BOOL hadNl = (len > 0 && line[len - 1] == '\n') ? TRUE : FALSE;
        if (atStart && (keyLen = LineKey(line, &key)) > 0) {
            s = FindSetting(key, keyLen);
            if (s) LineValue(line, keyLen, key, s->raw, RAW_SIZE);
        }
        atStart = hadNl;
    }
    CloseLines();
}

/* ---------------------------------------------------------------- */
/* A setting <-> its widget                                          */
/* ---------------------------------------------------------------- */
static BOOL IsYes(const char *v)
{
    return (!strcmp(v, "yes") || !strcmp(v, "y") || !strcmp(v, "1") || !strcmp(v, "true")
            || !strcmp(v, "on") || !strcmp(v, "YES") || !strcmp(v, "Yes")) ? TRUE : FALSE;
}

/* Is the token tok one of the entries in raw? (", " or " " separated) */
static BOOL ListHas(const char *raw, const char *tok, const char *sep)
{
    char buf[RAW_SIZE];
    char *p, *e;
    BOOL comma = strchr(sep, ',') ? TRUE : FALSE;
    CopyStr(buf, raw, sizeof buf);
    p = buf;
    while (*p) {
        while (*p == ' ' || *p == ',' || (!comma && *p == '\t')) p++;
        if (!*p) break;
        e = p;
        while (*e && (comma ? *e != ',' : (*e != ' ' && *e != '\t'))) e++;
        {
            char *t = e;
            char c = *e;
            while (t > p && (t[-1] == ' ' || t[-1] == '/')) t--;
            *t = 0;
            if (!strcmp(p, tok)) return TRUE;
            *e = c;
        }
        p = e;
    }
    return FALSE;
}

static BOOL IsKnownToken(const struct Setting *s, const char *tok)
{
    int i;
    for (i = 0; s->values[i]; i++) if (!strcmp(s->values[i], tok)) return TRUE;
    return FALSE;
}

/* Works out the widget state the current raw value stands for. */
static void SettingBaseline(struct Setting *s)
{
    int i;
    long v;
    switch (s->kind) {
    case K_BOOL:
        s->init = IsYes(s->raw);
        break;
    case K_CHOICE:
        s->init = s->nvalues;            /* "keep as it is", unless it matches */
        for (i = 0; i < s->nvalues; i++) if (!strcmp(s->values[i], s->raw)) s->init = i;
        break;
    case K_NUM:
        if ((s->flags & SF_AUTOZERO) && !strcmp(s->raw, "auto")) v = 0;
        else if (ParseLong(s->raw, &v)) v = (v + s->scale / 2) / s->scale;
        else v = s->min;
        if (v < s->min) v = s->min;
        if (v > s->max) v = s->max;
        s->init = v;
        break;
    case K_LIST:
        s->init = 0;
        for (i = 0; s->values[i] && i < MAX_LIST; i++)
            if (ListHas(s->raw, s->values[i], s->sep)) s->init |= 1L << i;
        break;
    default:
        s->init = 0;
    }
}

/* The widget's state now, in the same terms as s->init. */
static long SettingState(struct Setting *s)
{
    long v = 0;
    int i;
    switch (s->kind) {
    case K_BOOL:   return V(s->obj) ? 1 : 0;
    case K_CHOICE:
    case K_NUM:    return V(s->obj);
    case K_LIST:
        for (i = 0; s->values[i] && i < MAX_LIST; i++)
            if (V(s->box[i])) v |= 1L << i;
        return v;
    }
    return 0;
}

static BOOL SettingChanged(struct Setting *s)
{
    if (!s->obj && s->kind != K_LIST) return FALSE;
    if (s->kind == K_TEXT) return strcmp(T(s->obj), s->raw) ? TRUE : FALSE;
    return SettingState(s) != s->init ? TRUE : FALSE;
}

/* The value to write for the widget's state. FALSE if it can't be written. */
static BOOL SettingNewRaw(struct Setting *s, char *out, int outSize)
{
    long st;
    int i;
    char tok[RAW_SIZE], buf[RAW_SIZE];
    out[0] = 0;
    switch (s->kind) {
    case K_BOOL:
        return CopyStr(out, SettingState(s) ? "yes" : "no", outSize);
    case K_CHOICE:
        st = SettingState(s);
        if (st < 0 || st >= s->nvalues) return CopyStr(out, s->raw, outSize);
        return CopyStr(out, s->values[st], outSize);
    case K_NUM:
        st = SettingState(s);
        if ((s->flags & SF_AUTOZERO) && st == 0) return CopyStr(out, "auto", outSize);
        return AppendNum(out, st * s->scale, outSize);
    case K_TEXT:
        if ((s->flags & SF_EMPTYDEF) && !T(s->obj)[0]) return CopyStr(out, s->def, outSize);
        return CopyStr(out, T(s->obj), outSize);
    case K_LIST:
        st = SettingState(s);
        for (i = 0; s->values[i] && i < MAX_LIST; i++) {
            if (!(st & (1L << i))) continue;
            if (out[0] && !AppendStr(out, s->sep, outSize)) return FALSE;
            if (!AppendStr(out, s->values[i], outSize)) return FALSE;
        }
        /* Entries this window doesn't offer are kept, after the others. */
        {
            BOOL comma = strchr(s->sep, ',') ? TRUE : FALSE;
            char *p, *e;
            CopyStr(buf, s->raw, sizeof buf);
            p = buf;
            while (*p) {
                while (*p == ' ' || *p == ',') p++;
                if (!*p) break;
                e = p;
                while (*e && (comma ? *e != ',' : *e != ' ')) e++;
                i = (int)(e - p);
                if (i >= (int)sizeof tok) i = sizeof tok - 1;
                memcpy(tok, p, i);
                tok[i] = 0;
                while (i > 0 && (tok[i - 1] == ' ' || tok[i - 1] == '/')) tok[--i] = 0;
                if (tok[0] && !IsKnownToken(s, tok)) {
                    if (out[0] && !AppendStr(out, s->sep, outSize)) return FALSE;
                    if (!AppendStr(out, tok, outSize)) return FALSE;
                }
                p = e;
            }
        }
        return TRUE;
    }
    return CopyStr(out, s->raw, outSize);
}

/* ARTWORK_PACKS follows VARIANTS, as setup.sh does: a laced collection
   built without its own pack is no different from the plain one. Packs
   that aren't one of the five are kept. */
static void DerivePacks(struct Setting *variants, struct Setting *packs, char *out, int outSize)
{
    static const char *const vv[] = { "aga", "ecs", "rtg", "aga-laced", "ecs-laced" };
    static const char *const pp[] = { "AGA", "ECS", "RTG", "AGA_Laced", "ECS_Laced" };
    char buf[RAW_SIZE], tok[64];
    char *p, *e;
    int i, n;
    out[0] = 0;
    for (i = 0; i < 5; i++) {
        if (!ListHas(variants->newRaw, vv[i], " ")) continue;
        if (out[0]) AppendStr(out, " ", outSize);
        AppendStr(out, pp[i], outSize);
    }
    CopyStr(buf, packs->raw, sizeof buf);
    p = buf;
    while (*p) {
        while (*p == ' ') p++;
        if (!*p) break;
        e = p;
        while (*e && *e != ' ') e++;
        n = (int)(e - p);
        if (n >= (int)sizeof tok) n = sizeof tok - 1;
        memcpy(tok, p, n);
        tok[n] = 0;
        for (i = 0; i < 5; i++) if (!strcmp(tok, pp[i])) break;
        if (i == 5) {
            if (out[0]) AppendStr(out, " ", outSize);
            AppendStr(out, tok, outSize);
        }
        p = e;
    }
}

static BOOL AnySettingChanged(void)
{
    struct Setting *s;
    for (s = settings; s->key; s++) if (s->page != PG_NONE && SettingChanged(s)) return TRUE;
    return FALSE;
}

/* ---------------------------------------------------------------- */
/* Writing retroplay.conf                                            */
/* ---------------------------------------------------------------- */
static BOOL IsNumberText(const char *v)
{
    long dummy;
    return ParseLong(v, &dummy);
}

static void ConfLine(const struct Setting *s, char *out, int outSize)
{
    CopyStr(out, s->key, outSize);
    AppendStr(out, "=", outSize);
    if (s->kind == K_NUM && IsNumberText(s->newRaw)) {
        AppendStr(out, s->newRaw, outSize);
    } else {
        AppendStr(out, "\"", outSize);
        AppendStr(out, s->newRaw, outSize);
        AppendStr(out, "\"", outSize);
    }
    AppendStr(out, "\n", outSize);
}

/* Saves the changed settings into the whdsync folder's retroplay.conf. Every other
   line - comments, settings this window doesn't show, your own notes - is
   kept exactly as it was; a changed setting's line is replaced where it
   stands, and one the file doesn't have yet is added at the end. The
   previous file is kept as retroplay.conf.bak. */
static void ShowConfNote(void);
static BOOL OtherForPi(void);

static BOOL SaveConf(void)
{
    struct Setting *s, *variants = NULL, *packs = NULL;
    BPTR out;
    BOOL in;
    static char line[LINE_SIZE], newLine[LINE_SIZE + 32], msg[LINE_SIZE];
    const char *key;
    int keyLen, changed = 0, len;
    BOOL ok = TRUE, atStart = TRUE, lastHadNl = TRUE, skipRest = FALSE, header = FALSE;
    BOOL hadNl, replaced;

    if (!OtherForPi()) return FALSE;
    for (s = settings; s->key; s++) {
        s->dirty = s->written = FALSE;
        s->newRaw[0] = 0;
        if (!strcmp(s->key, "VARIANTS")) variants = s;
        if (!strcmp(s->key, "ARTWORK_PACKS")) packs = s;
        if (s->page == PG_NONE || !SettingChanged(s)) continue;
        if (!SettingNewRaw(s, s->newRaw, RAW_SIZE)) {
            AddLog2("Not saved - this value is too long: ", s->key);
            return FALSE;
        }
        if (s->kind == K_TEXT && !IsSafeFieldText(s->newRaw)) {
            CopyStr(msg, "This setting holds a character that can't go into\n"
                         "retroplay.conf:\n\n   ", sizeof msg);
            AppendStr(msg, s->label, sizeof msg);
            AppendStr(msg, "\n\nUse letters, digits, spaces and / . _ - + , : = @ % ~", sizeof msg);
            Ask("_OK", msg);
            return FALSE;
        }
        if (s->kind == K_LIST && !s->newRaw[0]) {
            CopyStr(msg, "Tick at least one entry for:\n\n   ", sizeof msg);
            AppendStr(msg, s->label, sizeof msg);
            Ask("_OK", msg);
            return FALSE;
        }
        s->dirty = TRUE;
        changed++;
    }
    if (variants && packs && variants->dirty) {
        DerivePacks(variants, packs, packs->newRaw, RAW_SIZE);
        if (strcmp(packs->newRaw, packs->raw)) packs->dirty = TRUE;
    }
    if (changed == 0) {
        AddLog("Settings: nothing has changed, so retroplay.conf was left as it is.");
        SetStatus("Nothing had changed, so retroplay.conf was left as it is.");
        return TRUE;
    }

    if (!NameThere(fConfNew)) {
        Ask("_OK", "retroplay.conf is on the Pi's drive, which is not\n"
                       "mounted on this Amiga. Press \"Mount Pi\" first.");
        return FALSE;
    }
    out = Open((STRPTR)fConfNew, MODE_NEWFILE);
    if (!out) {
        Ask("_OK", "Could not write retroplay.conf in the whdsync folder.\n"
                       "Is it write-protected?");
        return FALSE;
    }
    in = OpenLines(fConf);
    if (in) {
        /* Every line is copied as it is, except the line of a changed
           setting, which is replaced where it stands. A line
           longer than the buffer comes in pieces: only a first piece can
           start a setting, and the rest of a replaced line is dropped. */
        while (GetLine(line, sizeof line)) {
            len = (int)strlen(line);
            hadNl = (len > 0 && line[len - 1] == '\n') ? TRUE : FALSE;
            if (skipRest) {
                if (hadNl) skipRest = FALSE;
                atStart = hadNl;
                continue;
            }
            replaced = FALSE;
            if (atStart && (keyLen = LineKey(line, &key)) > 0) {
                for (s = settings; s->key; s++) {
                    if (!s->dirty) continue;
                    if ((int)strlen(s->key) != keyLen || strncmp(s->key, key, keyLen)) continue;
                    /* Every copy of the key is replaced: lib.sh would use
                       the last one, so they must all agree. */
                    ConfLine(s, newLine, sizeof newLine);
                    if (!PutText(out, newLine)) ok = FALSE;
                    s->written = TRUE;
                    replaced = TRUE;
                    break;
                }
            }
            if (replaced) {
                if (!hadNl) skipRest = TRUE;
                lastHadNl = TRUE;
            } else {
                if (!PutText(out, line)) ok = FALSE;
                lastHadNl = hadNl;
            }
            atStart = hadNl;
        }
        CloseLines();
        if (!lastHadNl && !PutText(out, "\n")) ok = FALSE;
    }
    /* Settings the file didn't have yet go at the end. */
    for (s = settings; s->key; s++) {
        if (!s->dirty || s->written) continue;
        if (!header) {
            if (!PutText(out, "\n# Set with A314RetroplayGUI\n")) ok = FALSE;
            header = TRUE;
        }
        ConfLine(s, newLine, sizeof newLine);
        if (!PutText(out, newLine)) ok = FALSE;
    }
    if (!CloseOK(out)) ok = FALSE;
    if (!ok) {
        DeleteFile((STRPTR)fConfNew);
        Ask("_OK", "Writing retroplay.conf failed part-way (is the disk full?).\n"
                       "The settings file was left as it was.");
        return FALSE;
    }
    /* Swap the new file in, keeping the old one as .bak. */
    DeleteFile((STRPTR)fConfBak);
    if (in) Rename((STRPTR)fConf, (STRPTR)fConfBak);
    if (!Rename((STRPTR)fConfNew, (STRPTR)fConf)) {
        if (in) Rename((STRPTR)fConfBak, (STRPTR)fConf);
        DeleteFile((STRPTR)fConfNew);
        Ask("_OK", "Could not put the new retroplay.conf in place.\n"
                       "The old one is unchanged.");
        return FALSE;
    }
    /* What is on disk now is the new starting point. */
    for (s = settings; s->key; s++) {
        if (!s->dirty) continue;
        CopyStr(s->raw, s->newRaw, RAW_SIZE);
        /* A field left empty for its default now shows the default. */
        if (s->kind == K_TEXT && s->obj) SetT(s->obj, s->raw);
        if (s->page != PG_NONE) s->init = SettingState(s);
    }
    confFound = TRUE;
    CopyStr(msg, "Settings: saved ", sizeof msg);
    AppendNum(msg, changed, sizeof msg);
    AppendStr(msg, changed == 1 ? " change" : " changes", sizeof msg);
    if (packs && packs->dirty) AppendStr(msg, " (and ARTWORK_PACKS, to match)", sizeof msg);
    AppendStr(msg, " to retroplay.conf.", sizeof msg);
    AddLog(msg);
    AddLog(in ? "The previous file is kept as retroplay.conf.bak."
              : "It is a new file, holding only what you changed.");
    ShowConfNote();
    return TRUE;
}

/* ================================================================== */
/* The window's own preferences                                        */
/* ================================================================== */
/* Remembered between sessions in this program's folder */
static char prefPiCmd[64]          = "pi";
static char prefDrive[36]          = "PI0:";
static char prefPiHome[PATH_SIZE]  = "/home/pi";
static char prefPiScripts[PATH_SIZE] = "whdsync/scripts";
static char prefBase[PATH_SIZE]    = "PI0:whdsync";
static char prefBuild[PATH_SIZE]   = "PI0:whdsync/build";
static long prefLooked = 0;                   /* the day this window last looked for a new version */
static char prefCopyDest[PATH_SIZE] = "";
static long prefMode = 0, prefSimple = 0, prefCopyAfter = 0, prefCopyMode = 0, prefCopyVariant = 0, prefRemoved = 0;
static BOOL prefsFound = FALSE;
static long prefClear = 1;                    /* empty the Output page at each start */
/* Where whdsync shows itself: -1 not chosen yet. The windows' places are left,
   top, width and height, 0 wide when there is none yet; the screen's mode is
   its ID, width, height and depth, 0 wide when none was chosen. */
enum { SH_WINDOW, SH_FULL, SH_OWN };
static long prefShow = -1, prefWinPos[4], prefSmallPos[4], prefScreen[4];

static char prefCopySkip[80] = "";            /* folders not to copy */

/* The folder retroplay.conf is in, and the paths made from it */
static char confBase[PATH_SIZE] = "";

static void SetConfPaths(void)
{
    const char *b = prefBase[0] ? prefBase : "PROGDIR:";
    CopyStr(confBase, prefBase, sizeof confBase);
    if (!v36 && !strncmp(b, "PROGDIR:", 8)) b += 8;     /* 1.3: the current drawer */
    JoinPath(b, N_CONF, fConf, sizeof fConf);
    JoinPath(b, N_CONFNEW, fConfNew, sizeof fConfNew);
    JoinPath(b, N_CONFBAK, fConfBak, sizeof fConfBak);
}

/* Up to 0.9 there was one line for the scripts, /home/pi/whdsync. Now that is
   the Pi folder /home/pi, and whdsync in it. */
static void SplitOldFolder(void)
{
    static char old[PATH_SIZE];
    char *p;
    CopyStr(old, prefPiScripts, sizeof old);
    if (strncmp(old, "/home/", 6)) return;              /* elsewhere: a full path still works */
    p = strchr(old + 6, '/');
    if (p) *p++ = 0;
    CopyStr(prefPiHome, old, sizeof prefPiHome);
    CopyStr(prefPiScripts, p ? p : "", sizeof prefPiScripts);
}

/* "10,20,300,120" */
static void ReadFour(char *s, long *v)
{
    long got[4];
    char *e;
    int i;
    for (i = 0; i < 4; i++, s = e) {
        for (e = s; *e && *e != ','; e++) ;
        if (*e) *e++ = 0;
        if (!ParseLong(s, &got[i])) return;
    }
    for (i = 0; i < 4; i++) v[i] = got[i];
}

static void LoadPrefs(void)
{
    BOOL hasHome = FALSE;
    static char line[LINE_SIZE];
    char *eq;
    long v;
    if (!OpenLines(fPrefs)) return;
    prefsFound = TRUE;
    while (GetLine(line, sizeof line)) {
        int len = (int)strlen(line);
        while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r')) line[--len] = 0;
        eq = strchr(line, '=');
        if (!eq) continue;
        *eq++ = 0;
        if (!strcmp(line, "PI_COMMAND")) CopyStr(prefPiCmd, eq, sizeof prefPiCmd);
        else if (!strcmp(line, "PI_DRIVE")) CopyStr(prefDrive, eq, sizeof prefDrive);
        else if (!strcmp(line, "PI_HOME")) { CopyStr(prefPiHome, eq, PATH_SIZE); hasHome = TRUE; }
        else if (!strcmp(line, "PI_SCRIPTS")) CopyStr(prefPiScripts, eq, PATH_SIZE);
        else if (!strcmp(line, "AMIGA_BASE")) CopyStr(prefBase, eq, PATH_SIZE);
        else if (!strcmp(line, "AMIGA_BUILD")) CopyStr(prefBuild, eq, PATH_SIZE);
        else if (!strcmp(line, "COPY_SKIP")) CopyStr(prefCopySkip, eq, sizeof prefCopySkip);
        else if (!strcmp(line, "COPY_DEST")) CopyStr(prefCopyDest, eq, PATH_SIZE);
        else if (!strcmp(line, "WINDOW_PLACE")) ReadFour(eq, prefWinPos);
        else if (!strcmp(line, "SMALL_PLACE")) ReadFour(eq, prefSmallPos);
        else if (!strcmp(line, "SCREEN_MODE")) ReadFour(eq, prefScreen);
        else if (ParseLong(eq, &v)) {
            if (!strcmp(line, "SHOW_AS")) prefShow = (v >= SH_WINDOW && v <= SH_OWN) ? v : -1;
            else if (!strcmp(line, "LOOKED")) prefLooked = v;
            else if (!strcmp(line, "CLEAR_OUTPUT")) prefClear = v ? 1 : 0;
            else if (!strcmp(line, "MODE")) prefMode = v ? 1 : 0;
            else if (!strcmp(line, "SIMPLE")) prefSimple = (v >= 0 && v <= 3) ? v : 0;
            else if (!strcmp(line, "COPY_AFTER")) prefCopyAfter = v ? 1 : 0;
            else if (!strcmp(line, "COPY_MODE")) prefCopyMode = (v >= 0 && v <= 2) ? v : 0;
            else if (!strcmp(line, "COPY_REMOVED")) prefRemoved = v ? 1 : 0;
            else if (!strcmp(line, "COPY_VARIANT")) prefCopyVariant = (v >= 0 && v <= 4) ? v : 0;
        }
    }
    CloseLines();
    if (!hasHome) SplitOldFolder();
}

/* Is this folder in COPY_SKIP, "Languages,AGA"? */
static BOOL Skipped(const char *name)
{
    const char *p = prefCopySkip;
    int n = (int)strlen(name);
    while ((p = strstr(p, name)) != NULL) {
        if ((p == prefCopySkip || p[-1] == ',') && (p[n] == ',' || !p[n])) return TRUE;
        p += n;
    }
    return FALSE;
}

static BOOL PutPref(BPTR fh, const char *key, const char *value)
{
    static char line[LINE_SIZE];
    CopyStr(line, key, sizeof line);
    AppendStr(line, "=", sizeof line);
    AppendStr(line, value, sizeof line);
    AppendStr(line, "\n", sizeof line);
    return PutText(fh, line);
}

static BOOL PutPrefNum(BPTR fh, const char *key, long value)
{
    char num[16];
    num[0] = 0;
    AppendNum(num, value, sizeof num);
    return PutPref(fh, key, num);
}

static BOOL PutPrefFour(BPTR fh, const char *key, const long *v)
{
    char text[60];
    int i;
    if (v[2] <= 0) return TRUE;                          /* there is none */
    text[0] = 0;
    for (i = 0; i < 4; i++) {
        if (i) AppendStr(text, ",", sizeof text);
        AppendNum(text, v[i], sizeof text);
    }
    return PutPref(fh, key, text);
}

static void KeepPlace(void);

static BOOL SavePrefs(void)
{
    BPTR fh = Open((STRPTR)fPrefs, MODE_NEWFILE);
    BOOL ok;
    int i;
    if (!fh) return FALSE;
    KeepPlace();
    ok = PutPref(fh, "PI_COMMAND", T(strPiCmd));
    ok = PutPref(fh, "PI_DRIVE", T(strDrive)) && ok;
    ok = PutPref(fh, "PI_HOME", T(strPiHome)) && ok;
    ok = PutPref(fh, "PI_SCRIPTS", T(strPiScripts)) && ok;
    ok = PutPref(fh, "AMIGA_BASE", T(strBase)) && ok;
    ok = PutPref(fh, "AMIGA_BUILD", T(strBuild)) && ok;
    ok = PutPref(fh, "COPY_DEST", T(strCopyDest)) && ok;
    prefCopySkip[0] = 0;
    for (i = 0; i < N_DIRS; i++) {
        if (V(chkDir[i])) continue;
        if (prefCopySkip[0]) AppendStr(prefCopySkip, ",", sizeof prefCopySkip);
        AppendStr(prefCopySkip, dirNames[i], sizeof prefCopySkip);
    }
    ok = PutPref(fh, "COPY_SKIP", prefCopySkip) && ok;
    ok = PutPrefNum(fh, "MODE", (long)(advanced ? 1 : 0)) && ok;
    ok = PutPrefNum(fh, "SIMPLE", V(rdSimple)) && ok;
    ok = PutPrefNum(fh, "COPY_AFTER", V(chkCopyAfter)) && ok;
    ok = PutPrefNum(fh, "COPY_MODE", V(cyCopyMode)) && ok;
    ok = PutPrefNum(fh, "COPY_REMOVED", V(cyRemoved)) && ok;
    ok = PutPrefNum(fh, "COPY_VARIANT", V(cyCopyVariant)) && ok;
    ok = PutPrefNum(fh, "LOOKED", prefLooked) && ok;
    ok = PutPrefNum(fh, "CLEAR_OUTPUT", V(chkClear)) && ok;
    if (prefShow >= 0) ok = PutPrefNum(fh, "SHOW_AS", prefShow) && ok;
    ok = PutPrefFour(fh, "WINDOW_PLACE", prefWinPos) && ok;
    ok = PutPrefFour(fh, "SMALL_PLACE", prefSmallPos) && ok;
    ok = PutPrefFour(fh, "SCREEN_MODE", prefScreen) && ok;
    if (!CloseOK(fh)) ok = FALSE;
    return ok;
}

/* ================================================================== */
/* Building the command line                                           */
/* ================================================================== */
/* Appends to cmd; on overflow ok goes FALSE (checked by the caller). */
#define ADD(s)     (ok = AppendStr(cmd, (s), size) && ok)
#define ADDNUM(n)  (ok = AppendNum(cmd, (n), size) && ok)

/* The folder on the Pi that holds the scripts: "whdsync" is in the Pi folder,
   anything starting with / is a full path of its own. NULL if fine, or why
   not. */
static const char *ScriptsPath(char *out, int size)
{
    const char *home = T(strPiHome), *dir = T(strPiScripts);
    while (*dir == ' ') dir++;
    if (dir[0] == '/') return CopyStr(out, dir, size) ? NULL : "The scripts folder on the Set-up page is too long.";
    if (home[0] != '/')
        return "The Pi folder on the Set-up page has to be the full path\n"
               "on the Pi, starting with /, for example /home/pi";
    if (!dir[0]) return CopyStr(out, home, size) ? NULL : "The Pi folder on the Set-up page is too long.";
    return JoinPath(home, dir, out, size) ? NULL : "The scripts folder on the Set-up page is too long.";
}

/* "<pi command> python3 <scripts>/a314_run.py <script>" - the path quoted
   when the folder has spaces. */
static BOOL CommandStart(char *cmd, int size, const char *script, char *why, int whySize)
{
    BOOL ok = TRUE;
    static char path[PATH_SIZE], dir[PATH_SIZE];
    const char *pic = T(strPiCmd), *bad;
    cmd[0] = 0;
    if (!pic[0]) {
        CopyStr(why, "Set the Pi command on the Set-up page first.\n"
                     "With the A314 software it is: pi", whySize);
        return FALSE;
    }
    bad = ScriptsPath(dir, sizeof dir);
    if (bad) { CopyStr(why, bad, whySize); return FALSE; }
    if (!IsSafeFieldText(pic) || !IsSafeFieldText(dir)) {
        CopyStr(why, "The Pi command or a Pi folder on the Set-up page\n"
                     "holds a character that can't go into a command line.\n\n"
                     "Use letters, digits, spaces and / . _ - + , : = @ % ~", whySize);
        return FALSE;
    }
    if (!JoinPath(dir, RUNNER, path, sizeof path)) {
        CopyStr(why, "The scripts folder on the Set-up page is too long.", whySize);
        return FALSE;
    }
    ADD(pic);
    ADD(" python3 ");
    if (strchr(path, ' ')) { ADD("\""); ADD(path); ADD("\""); }
    else ADD(path);
    ADD(" ");
    ADD(script);
    return ok;
}

/* The task chosen on the Task page and its options, as start.sh takes them. */
static BOOL BuildAdvanced(char *cmd, int size, char *why, int whySize)
{
    BOOL ok;
    long task = V(rdTask);
    long tbit = TB(task), v;
    const char *t;

    ok = CommandStart(cmd, size, "start.sh", why, whySize);
    if (!ok) return FALSE;

    switch (task) {
    case T_SYNC:    ADD(" --sync"); break;
    case T_PLAN:    ADD(" --plan"); break;
    case T_PREVIEW: ADD(" --preview-new"); break;
    case T_REBUILD: ADD(" --rebuild"); break;
    case T_UPDATE:  ADD(" --update"); break;
    case T_EXTRACT: ADD(" --extract"); break;
    case T_MERGE:   ADD(" --merge"); break;
    case T_SORT:    ADD(" --sort"); break;
    }

    if (tbit & MASK_VARIANT) {
        switch (V(cyVariant)) {
        case 1: ADD(" --aga"); break;
        case 2: ADD(" --ecs"); break;
        case 3: ADD(" --rtg"); break;
        case 4: ADD(" --aga-laced"); break;
        case 5: ADD(" --ecs-laced"); break;
        }
    }
    if ((tbit & optMask[O_SKIPUPDATE]) && V(chkOpt[O_SKIPUPDATE])) ADD(" --skip-update");
    if ((tbit & optMask[O_CLEAN]) && V(chkOpt[O_CLEAN])) ADD(" --clean");
    if ((tbit & optMask[O_FORCE]) && V(chkOpt[O_FORCE])) ADD(" --force");
    if ((tbit & optMask[O_REFRESH]) && V(chkOpt[O_REFRESH])) {
        ADD(" --refresh-artwork");
    } else if ((tbit & optMask[O_ONLYMISSING]) && V(chkOpt[O_ONLYMISSING])) {
        ADD(" --only-missing");
    }
    if ((tbit & optMask[O_NONAMES]) && V(chkOpt[O_NONAMES])) ADD(" --no-amiga-names");
    if ((tbit & optMask[O_SKIPCHK]) && V(chkOpt[O_SKIPCHK])) ADD(" --skipchk");
    if ((tbit & optMask[O_SKIPVSORT]) && V(chkOpt[O_SKIPVSORT])) ADD(" --skip-variant-sort");

    if (tbit & MASK_FS) {
        v = V(cyFs);
        if (v == 1) ADD(" --pfs");
        else if (v == 2) ADD(" --ffs");
    }
    if (tbit & MASK_DETOX) {
        v = V(cyDetox);
        if (v == 1 && task != T_SORT) ADD(" --detox");
        else if (v == 2) ADD(" --no-detox");
    }
    if (tbit & MASK_ART) {
        v = V(cyArt);
        if (v > 0) { ADD(" --art "); ADD(vOrder[v - 1]); }
        v = V(cyDemoArt);
        if (v > 0) { ADD(" --demo-art "); ADD(vOrder[v - 1]); }
    }
    if (tbit & MASK_JOBS) {
        v = V(slJobs);
        if (v > 0) { ADD(" --jobs "); ADDNUM(v); }
    }
    if (tbit & MASK_DEST) {
        t = T(strDest);
        if (t[0]) {
            if (!IsSafeFieldText(t) || strchr(t, ' ')) {
                CopyStr(why, "\"Build into\" must be a Pi folder without spaces, using\n"
                             "letters, digits and / . _ - + , : = @ % ~", whySize);
                return FALSE;
            }
            ADD(" --dest ");
            ADD(t);
        }
    }
    if (V(chkOpt[O_DEBUG])) ADD(" --debug");
    if (!ok) CopyStr(why, "The command line is too long.", whySize);
    return ok;
}

static BOOL BuildSimple(char *cmd, int size, char *why, int whySize)
{
    long v = V(rdSimple);
    if (v < 0 || v > 3) v = 0;
    return CommandStart(cmd, size, simpleScripts[v], why, whySize);
}

/* One of start.sh's own commands: --status, --check-server and the like. */
static BOOL BuildInfo(char *cmd, int size, const char *option, char *why, int whySize)
{
    BOOL ok = CommandStart(cmd, size, "start.sh", why, whySize);
    if (!ok) return FALSE;
    ADD(" ");
    ADD(option);
    if (!ok) CopyStr(why, "The command line is too long.", whySize);
    return ok;
}

/* Ends whatever run is going on the Pi, by another way than its console. */
static BOOL BuildStop(char *cmd, int size)
{
    static char why[LINE_SIZE];
    return CommandStart(cmd, size, "--stop", why, sizeof why);
}

#undef ADD
#undef ADDNUM

/* ================================================================== */
/* Paths on the Amiga side                                             */
/* ================================================================== */
static void BaseFolder(char *out, int size)
{
    const char *b = prefBase[0] ? prefBase : "PROGDIR:";      /* what the Set-up page edits */
    if (!v36 && !strncmp(b, "PROGDIR:", 8)) b += 8;     /* 1.3: the current drawer */
    CopyStr(out, b, size);
}

static BOOL BuildFolder(char *out, int size)
{
    static char base[PATH_SIZE];
    if (T(strBuild)[0]) return CopyStr(out, T(strBuild), size);
    BaseFolder(base, sizeof base);
    return JoinPath(base, "build", out, size);
}

static struct FileInfoBlock *NewFib(void)
{
    return (struct FileInfoBlock *)AllocMem(sizeof(struct FileInfoBlock), MEMF_PUBLIC);
}

static void FreeFib(struct FileInfoBlock *fib) { if (fib) FreeMem(fib, sizeof *fib); }

static BOOL IsDrawer(const char *path)
{
    BPTR lock = NameThere(path) ? Lock((STRPTR)path, ACCESS_READ) : 0;
    struct FileInfoBlock *fib;
    BOOL dir = FALSE;
    if (!lock) return FALSE;
    fib = NewFib();
    if (fib && Examine(lock, fib) && fib->fib_DirEntryType > 0) dir = TRUE;
    FreeFib(fib);
    UnLock(lock);
    return dir;
}

/* The last-run record all.sh writes (.retroplay/last_run in the whdsync
   folder): its time, exit code and one-line result. FALSE if unreadable. */
static BOOL ReadLastRun(char *timeOut, int timeSize, long *code, char *result, int resultSize)
{
    static char path[PATH_SIZE], base[PATH_SIZE], line[LINE_SIZE];
    BOOL any = FALSE;
    timeOut[0] = 0;
    if (result) result[0] = 0;
    *code = -1;
    BaseFolder(base, sizeof base);
    if (!JoinPath(base, ".retroplay/last_run", path, sizeof path)) return FALSE;
    if (!NameThere(path) || !OpenLines(path)) return FALSE;
    while (GetLine(line, sizeof line)) {
        int len = (int)strlen(line);
        while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r')) line[--len] = 0;
        if (!strncmp(line, "time=", 5)) { CopyStr(timeOut, line + 5, timeSize); any = TRUE; }
        else if (!strncmp(line, "code=", 5)) ParseLong(line + 5, code);
        else if (result && !strncmp(line, "result=", 7)) CopyStr(result, line + 7, resultSize);
    }
    CloseLines();
    return any;
}

/* ================================================================== */
/* Copying the games to the Amiga                                      */
/* ================================================================== */
static int runState = 0;          /* 0 idle, 1 a run on the Pi, 2 copying */
static BOOL stopAsked = FALSE;
static void UpdateButtons(void);

static long cpChecked, cpCopied, cpSkipped, cpFailed;
static long cpIcons;              /* of those skipped or failed: .info files */
static long cpShut;               /* files the Pi would not open for this Amiga */
static int cpCut;                 /* this drive cuts names off after so many characters; 0 not seen */
static BOOL cpFull;               /* the drive is full */
static int cpLimit;               /* how many characters of a name this drive keeps; 0 not known yet */
static long cpShort, cpMade;      /* names shortened, and icons made for drawers */
/* "Update only what I already have": see update.c */
static BOOL updating = FALSE;
static long cpGames, cpUpdated, cpRemoved, cpKept;
static BOOL gameNew = FALSE;      /* the game being copied is a newer version */
static BOOL gameDated = FALSE;
static struct DateStamp gameOld;  /* the newest file of the old one */
static char copyTop[PATH_SIZE];   /* "Copy into" */
static BOOL LookAtGame(const char *from, const char *to);
static void GameDone(void);
static int limitIs = 0;           /* what setfnsize said about that, */
static char limitDrive[64];       /* and for which drive */
static BOOL DestDrive(char *out, int size);
static BOOL SameName(const char *a, const char *b);
static BOOL cpLast;               /* the Pi has been asked to open them: now say which stay shut */
static BOOL copyAgain = FALSE;    /* once the Pi has done that */
static char copyWhat[16];         /* the collection being copied */
static BPTR cpLog = 0;
static UBYTE *cpBuf = NULL;

static void CopyLogLine(const char *what, const char *path)
{
    if (!cpLog) cpLog = Open((STRPTR)fCopyLog, MODE_NEWFILE);
    if (cpLog) { PutText(cpLog, what); PutText(cpLog, path); PutText(cpLog, "\n"); }
    AddLog2(what, path);
}

/* A file that stays behind: the Workbench shows no drawer without its icon,
   so those are counted apart. */
static void NotCopied(BOOL failed, const char *what, const char *path)
{
    int n = (int)strlen(path);
    if (failed) cpFailed++; else cpSkipped++;
    if (n > 5 && path[n - 5] == '.' && (path[n - 4] | 32) == 'i' && (path[n - 3] | 32) == 'n'
        && (path[n - 2] | 32) == 'f' && (path[n - 1] | 32) == 'o') cpIcons++;
    CopyLogLine(what, path);
}

static BOOL HasIllegalChars(const char *name)
{
    for (; *name; name++) {
        unsigned char c = (unsigned char)*name;
        if (c == ':' || c == '/' || c < 32 || c == 127) return TRUE;
    }
    return FALSE;
}

/* By more than two seconds: some file systems keep no more than that of a date */
static BOOL IsNewer(const struct DateStamp *a, const struct DateStamp *b)
{
    LONG days = a->ds_Days - b->ds_Days;
    if (days > 1 || days < -1) return days > 0 ? TRUE : FALSE;
    return (days * 1440 + a->ds_Minute - b->ds_Minute) * 3000 + a->ds_Tick - b->ds_Tick > 100 ? TRUE : FALSE;
}

/* How far a copy is, told by the drawers named by one letter (WHDLoad/Games/A):
   they are few enough to be counted first. */
static long cpUnits, cpUnit;

/* Keeps the window alive during a copy, and notices Stop. */
static void Pump(void)
{
    static char line[LINE_SIZE];
    if ((cpChecked & 7) == 0) {
        CopyStr(line, updating ? "Updating this Amiga: " : "Copying to this Amiga: ", sizeof line);
        AppendNum(line, cpCopied, sizeof line);
        AppendStr(line, " done, ", sizeof line);
        AppendNum(line, cpChecked, sizeof line);
        AppendStr(line, " checked", sizeof line);
        SetStatusBar(line, cpUnits > 0 ? (int)((cpUnit > 0 ? cpUnit - 1 : 0) * 100 / cpUnits) : BAR_BUSY);
    }
    HandleEvents(FALSE);
}

/* n characters that name a folder not ticked under "Folders to copy", or
   its icon */
static BOOL DirOff(const char *s, int n)
{
    int i, k;
    if (n > 5 && (s[n - 5] == '.') && (s[n - 4] | 32) == 'i' && (s[n - 3] | 32) == 'n' && (s[n - 2] | 32) == 'f' && (s[n - 1] | 32) == 'o') n -= 5;
    for (i = 0; i < N_DIRS; i++) {
        if (V(chkDir[i]) || (int)strlen(dirNames[i]) != n) continue;
        for (k = 0; k < n && (s[k] | 32) == (dirNames[i][k] | 32); k++) ;
        if (k == n) return TRUE;
    }
    return FALSE;
}

/* rel is a path inside the collection. The choice is about WHDLoad/AGA, and
   about WHDLoad/Languages/German/AGA likewise; not about a game called AGA. */
static BOOL LeftOut(const char *rel)
{
    static const char top[] = "WHDLoad/", lang[] = "Languages/";
    const char *e;
    int i;
    for (i = 0; top[i]; i++) if ((rel[i] | 32) != (top[i] | 32)) return FALSE;
    rel += i;
    e = strchr(rel, '/');
    if (!e) return DirOff(rel, (int)strlen(rel));
    for (i = 0; lang[i]; i++) if ((rel[i] | 32) != (lang[i] | 32)) return FALSE;
    e = strchr(rel + i, '/');
    return (e && !strchr(e + 1, '/')) ? DirOff(e + 1, (int)strlen(e + 1)) : FALSE;
}

static BOOL IsUnit(const char *name)
{
    return (name[0] && !name[1]) || (name[0] == '0' && strlen(name) <= 3) ? TRUE : FALSE;
}

/* ---- names that are too long for the drive ----
   Left to itself, a drive cuts off the end of a name: "Long name.inf". So the
   part before the last dot is made shorter here, and what comes after it (.info,
   .lha) stays. Two characters worked out from the whole name go before the dot,
   so that names that begin alike don't become one, and a name is shortened to
   the same one each time. A drawer with an icon is shortened as its icon is,
   because Workbench needs the two to match. */
#define ICON_LEN 5                  /* ".info" */

/* An empty file with a very long name, in dir: how much of it is kept? 0: it
   could not be made. Not for a PFS drive that has not been looked at. */
static int TryLongName(const char *dir)
{
    static char path[PATH_SIZE], probe[108];
    struct FileInfoBlock *fib;
    BPTR f;
    int n = 0;
    CopyStr(probe, "whdsync_tries_how_long_a_name_may_be_", sizeof probe);
    while (strlen(probe) < 106) AppendStr(probe, "x", sizeof probe);
    if (!JoinPath(dir, probe, path, sizeof path) || !(f = Open((STRPTR)path, MODE_NEWFILE))) return 0;
    Close(f);
    f = Lock((STRPTR)path, ACCESS_READ);
    fib = NewFib();
    if (f && fib && Examine(f, fib) && strlen((const char *)fib->fib_FileName) >= 20)
        n = (int)strlen((const char *)fib->fib_FileName);
    if (f) UnLock(f);
    FreeFib(fib);
    DeleteFile((STRPTR)path);
    return n;
}

static void FindLimit(void)
{
    static char drive[64], line[LINE_SIZE];
    cpLimit = 30;                                        /* what every Amiga drive can do */
    if (limitIs && DestDrive(drive, sizeof drive) && SameName(drive, limitDrive)) cpLimit = limitIs;
    else if ((cpLimit = TryLongName(T(strCopyDest))) == 0) cpLimit = 30;
    if (cpLimit >= 100) return;
    CopyStr(line, "Names can have ", sizeof line);
    AppendNum(line, cpLimit, sizeof line);
    AppendStr(line, " characters on this drive. Longer ones are shortened before the dot.", sizeof line);
    AddLog(line);
}

/* The name for the Amiga. icon: this is a drawer, and has one. TRUE: shortened */
static BOOL FitName(const char *name, BOOL drawer, BOOL icon, char *out, int size)
{
    static const char digit[] = "0123456789ABCDEFGHJKLMNPQRSTUVWXYZ";
    int n = (int)strlen(name), ext = 0, stem, keep, i;
    unsigned long h = 5381;
    CopyStr(out, name, size);
    if (icon) n += ICON_LEN;
    if (n <= 30) return FALSE;
    if (!cpLimit) FindLimit();
    if (n <= cpLimit) return FALSE;
    n = (int)strlen(name);
    if (!drawer) {
        for (i = n - 1; i > 0 && name[i] != '.'; i--) ;
        if (i > 0 && n - i <= 12) ext = n - i;           /* else it is no more than a dot in a name */
    }
    stem = n - ext;
    for (i = 0; i < stem; i++) {
        int c = (unsigned char)name[i];
        if (c >= 'A' && c <= 'Z') c += 32;
        h = (h * 33 + c) & 0xffffffffUL;
    }
    keep = cpLimit - (drawer ? ICON_LEN : ext) - 3;
    if (keep > stem) keep = stem;
    out[keep] = '_';
    out[keep + 1] = digit[h % 34];
    out[keep + 2] = digit[h / 34 % 34];
    CopyStr(out + keep + 3, name + stem, size - keep - 3);
    return TRUE;
}

/* ---- icons for the drawers that hold the games ----
   The archives have an icon for each game, but WHDLoad, Games and A to Z are
   whdsync's own drawers, and the Workbench shows nothing without an icon. */
/* A drawer icon for Workbench 1.x, which has no default one to ask for */
static const UWORD drawerIcon[] = {
    0xe310, 0x0001, 0x0000, 0x0000, 0x0000, 0x0000, 0x0030, 0x0013, 0x0004, 0x0003, 0x0001, 0x0000,
    0x0001, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000,
    0x0200, 0x0000, 0x0000, 0x0000, 0x0000, 0x8000, 0x0000, 0x8000, 0x0000, 0x0000, 0x0001, 0x0000,
    0x0000, 0x0000, 0x0000, 0x0032, 0x0028, 0x0190, 0x0078, 0xffff, 0x0000, 0x0000, 0x0200, 0x007f,
    0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x005a, 0x0028,
    0xffff, 0xffff, 0x0001, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0030, 0x0012, 0x0002,
    0x0000, 0x0001, 0x0300, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000,
    0x0000, 0x0000, 0x0fff, 0xffff, 0xfff0, 0x0fff, 0xffff, 0xfff0, 0x0f00, 0x0000, 0x00f0, 0x0f3f,
    0xffff, 0xfcf0, 0x0f3f, 0xffff, 0xfcf0, 0x0f3f, 0xffff, 0xfcf0, 0x0f3f, 0xffff, 0xfcf0, 0x0f3f,
    0xffff, 0xfcf0, 0x0f3f, 0xffff, 0xfcf0, 0x0f00, 0x0000, 0x00f0, 0x0fff, 0xffff, 0xfff0, 0x0fff,
    0xffff, 0xfff0, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000,
    0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x3fff, 0xffff, 0xfffc, 0x3000, 0x0000, 0x000c, 0x3000,
    0x0000, 0x000c, 0x30ff, 0xffff, 0xff0c, 0x30c0, 0x0000, 0x030c, 0x30c0, 0x0000, 0x030c, 0x30c0,
    0x3ffc, 0x030c, 0x30c0, 0x3ffc, 0x030c, 0x30c0, 0x0000, 0x030c, 0x30c0, 0x0000, 0x030c, 0x30ff,
    0xffff, 0xff0c, 0x3000, 0x0000, 0x000c, 0x3000, 0x0000, 0x000c, 0x3fff, 0xffff, 0xfffc, 0x0000,
    0x0000, 0x0000, 0x0000, 0x0000, 0x0000
};

static void MakeIcon(const char *drawer)
{
    static char path[PATH_SIZE];
    struct DiskObject *dob;
    struct Process *me;
    APTR was;
    BPTR f;
    BOOL ok = FALSE;
    if (!CopyStr(path, drawer, sizeof path) || !AppendStr(path, ".info", sizeof path) || Exists(path)) return;
    /* From 2.0 on: the icon this Workbench gives a new drawer */
    if (v36 && !IconBase) IconBase = OpenLibrary((STRPTR)"icon.library", 36);
    me = (struct Process *)FindTask(NULL);
    was = me->pr_WindowPtr;
    me->pr_WindowPtr = (APTR)-1;                         /* no "Please insert volume ENV" */
    if (IconBase && (dob = GetDefDiskObject(WBDRAWER)) != NULL) {
        dob->do_CurrentX = dob->do_CurrentY = NO_ICON_POSITION;
        /* some systems say 0 for an icon that was written well */
        ok = (PutDiskObject((STRPTR)drawer, dob) || (IoErr() == 0 && Exists(path))) ? TRUE : FALSE;
        FreeDiskObject(dob);
    }
    me->pr_WindowPtr = was;
    if (!ok) {
        f = Open((STRPTR)path, MODE_NEWFILE);
        if (f) {
            ok = Write(f, (APTR)drawerIcon, sizeof drawerIcon) == (LONG)sizeof drawerIcon ? TRUE : FALSE;
            if (!ok && IoErr() == ERROR_DISK_FULL) cpFull = TRUE;
            if (!CloseOK(f)) ok = FALSE;
            if (!ok) DeleteFile((STRPTR)path);
        } else if (IoErr() == ERROR_DISK_FULL) cpFull = TRUE;
    }
    if (ok) cpMade++;
    else NotCopied(TRUE, "COULD NOT MAKE AN ICON: ", path);
}

#define COPY_OK    0
#define COPY_SHUT  1                /* the Pi would not open it */
#define COPY_ERR   2
/* One file: written to a temporary name in the same drawer first, and only
   renamed over the old one once it is complete - an interrupted copy never
   leaves a half-written game file behind. Date, protection bits and
   comment are carried across, as Copy CLONE would. */
static int CopyOneFile(const char *src, const char *dst, const char *dstDir,
                       struct FileInfoBlock *fib)
{
    static char tmp[PATH_SIZE];
    BPTR in, out;
    LONG n;
    BOOL ok = TRUE;
    if (!JoinPath(dstDir, TEMP_NAME, tmp, sizeof tmp)) return COPY_ERR;
    in = Open((STRPTR)src, MODE_OLDFILE);
    if (!in) return COPY_SHUT;
    out = Open((STRPTR)tmp, MODE_NEWFILE);
    if (!out) { cpFull = IoErr() == ERROR_DISK_FULL ? TRUE : cpFull; Close(in); return COPY_ERR; }
    while ((n = Read(in, cpBuf, COPY_BUF)) > 0) {
        if (Write(out, cpBuf, n) != n) {
            if (IoErr() == ERROR_DISK_FULL) cpFull = TRUE;
            ok = FALSE;
            break;
        }
        HandleEvents(FALSE);
    }
    if (n < 0) ok = FALSE;
    Close(in);
    if (!CloseOK(out)) ok = FALSE;
    if (ok) {
        SetProtection((STRPTR)dst, 0);       /* a delete-protected old copy */
        DeleteFile((STRPTR)dst);
        if (!Rename((STRPTR)tmp, (STRPTR)dst)) ok = FALSE;
    }
    if (!ok) { DeleteFile((STRPTR)tmp); return COPY_ERR; }
    DateFile(dst, &fib->fib_Date);
    SetProtection((STRPTR)dst, fib->fib_Protection);
    if (fib->fib_Comment[0]) SetComment((STRPTR)dst, (STRPTR)fib->fib_Comment);
    return COPY_OK;
}

/* What is there by this name on the Amiga: 0 nothing, 1 a file, 2 a drawer.
   A drive that cuts names off finds "Long name.info" when it has the drawer
   "Long name", or half a name; cut says that it was the name of another. */
static int WhatIsThere(const char *dst, const char *name, BOOL *cut, struct FileInfoBlock *fib)
{
    BPTR lock = Lock((STRPTR)dst, ACCESS_READ);
    int kind = 0;
    *cut = FALSE;
    if (!lock) return 0;
    if (Examine(lock, fib)) {
        int n = (int)strlen((const char *)fib->fib_FileName);
        kind = fib->fib_DirEntryType > 0 ? 2 : 1;
        if (n < (int)strlen(name)) { *cut = TRUE; cpCut = n; }
    } else kind = 1;
    UnLock(lock);
    return kind;
}

/* Copies a file when the Amiga has no copy of it, an older one, or an empty
   one. Whatever the reason, a file that is not copied is said to be. */
static void CopyIfNewer(const char *src, const char *dst, const char *dstDir,
                        const char *name, BOOL shorter, struct FileInfoBlock *srcFib)
{
    struct FileInfoBlock *fib = NewFib();
    BOOL cut, need = TRUE;
    int kind;
    if (!fib) { NotCopied(TRUE, "OUT OF MEMORY at: ", src); return; }
    kind = WhatIsThere(dst, name, &cut, fib);
    if (cut) {
        need = FALSE;
        NotCopied(FALSE, "SKIPPED (this drive cuts the name off): ", src);
    } else if (kind == 2) {
        need = FALSE;
        NotCopied(FALSE, "SKIPPED (there is a drawer with its name): ", src);
    } else if (kind == 1)
        need = (IsNewer(&srcFib->fib_Date, &fib->fib_Date) || (fib->fib_Size == 0 && srcFib->fib_Size > 0)
                /* a new version can have an older file than the last one had */
                || (gameNew && !IsNewer(&fib->fib_Date, &gameOld)
                    && (IsNewer(&fib->fib_Date, &srcFib->fib_Date) || fib->fib_Size != srcFib->fib_Size))) ? TRUE : FALSE;
    if (need) switch (CopyOneFile(src, dst, dstDir, srcFib)) {
        case COPY_OK:
            /* no drive cuts a shorter one, and looking takes time */
            if (strlen(name) >= 30) WhatIsThere(dst, name, &cut, fib);
            if (cut) NotCopied(FALSE, "SKIPPED (this drive cuts the name off): ", src);
            else {
                cpCopied++;
                if (shorter) { cpShort++; CopyLogLine("SHORTENED for this drive, to: ", dst); }
            }
            break;
        case COPY_SHUT:
            cpShut++;
            if (cpLast) NotCopied(TRUE, "THE PI WOULD NOT OPEN IT: ", src);
            break;
        default:
            NotCopied(TRUE, cpFull ? "NO ROOM FOR: " : "COULD NOT COPY: ", src);
    }
    FreeFib(fib);
}

static BOOL EnsureDrawer(const char *path)
{
    BPTR lock;
    if (IsDrawer(path)) return TRUE;
    lock = CreateDir((STRPTR)path);
    if (!lock) return FALSE;
    UnLock(lock);
    return TRUE;
}

/* The last part of a path */
static const char *FilePartOf(const char *path)
{
    const char *p = path + strlen(path);
    while (p > path && p[-1] != '/' && p[-1] != ':') p--;
    return p;
}

/* Games, AGA, Languages and so on, and German in Languages */
static BOOL IsShelfName(const char *name, const char *parent)
{
    static const char *const own[] = { "WHDLoad", "HD_Loaders", "JST", "Games", "Demos", "Magazines", "CD32", "Applications" };
    int i;
    if (IsUnit(name) || SameName(parent, "Languages")) return TRUE;
    for (i = 0; i < (int)(sizeof own / sizeof own[0]); i++) if (SameName(name, own[i])) return TRUE;
    for (i = 0; i < N_DIRS; i++) if (SameName(name, dirNames[i])) return TRUE;
    return FALSE;
}

/* Walks a drawer tree and copies it. The drawers still open are kept in a
   list in memory instead of on the stack, which is only 4 KB on 1.3. */
#define MAX_DEPTH 40
struct Level {
    BPTR lock;
    struct FileInfoBlock *fib;
    int srcLen, dstLen;
    BOOL shelf;                     /* it holds drawers of games, not a game itself */
    BOOL icons;                     /* it is WHDLoad, or in it */
    BOOL game;                      /* GameDone() when it is finished */
};

static BOOL OpenLevel(struct Level *l, const char *src, BOOL counting)
{
    l->fib = NewFib();
    l->lock = l->fib ? Lock((STRPTR)src, ACCESS_READ) : 0;
    if (l->lock && Examine(l->lock, l->fib) && l->fib->fib_DirEntryType > 0) return TRUE;
    if (l->lock) UnLock(l->lock);
    FreeFib(l->fib);
    if (!counting) NotCopied(TRUE, "COULD NOT READ: ", src);
    return FALSE;
}

/* counting: only counts the drawers named by one letter, and copies nothing */
static void CopyTree(const char *srcTop, const char *dstTop, BOOL counting)
{
    static char src[PATH_SIZE], dst[PATH_SIZE], from[PATH_SIZE], to[PATH_SIZE], fit[108];
    struct Level *lev = (struct Level *)AllocMem(MAX_DEPTH * sizeof *lev, MEMF_PUBLIC);
    int d = 0, unitAt = 0, skip = (int)strlen(srcTop);
    if (!lev) { NotCopied(TRUE, "OUT OF MEMORY at: ", srcTop); return; }
    CopyStr(src, srcTop, sizeof src);
    CopyStr(dst, dstTop, sizeof dst);
    if (skip && srcTop[skip - 1] != ':' && srcTop[skip - 1] != '/') skip++;
    if (OpenLevel(&lev[0], src, counting)) d = 1;
    lev[0].shelf = TRUE;
    lev[0].icons = lev[0].game = FALSE;
    while (d > 0) {
        struct Level *l = &lev[d - 1];
        const char *name = (const char *)l->fib->fib_FileName;
        BOOL shelf, icon, shorter;
        if (stopAsked || cpFull || !ExNext(l->lock, l->fib)) {
            /* the end of the drawer, or an error half-way through it */
            LONG err = (stopAsked || cpFull) ? 0 : IoErr();
            if (err && err != ERROR_NO_MORE_ENTRIES && !counting) NotCopied(TRUE, "COULD NOT READ ALL OF: ", src);
            UnLock(l->lock);
            FreeFib(l->fib);
            if (l->game) GameDone();
            if (--d > 0) { src[lev[d].srcLen] = 0; dst[lev[d].dstLen] = 0; }
            if (d <= unitAt) unitAt = 0;
            continue;
        }
        if (!strcmp(name, TEMP_NAME)) continue;
        shelf = icon = shorter = FALSE;
        if (counting) {
            BOOL unit = IsUnit(name);
            if (l->fib->fib_DirEntryType <= 0 || d >= 7) continue;
            if (!JoinPath(src, name, from, sizeof from) || LeftOut(from + skip)) continue;
            if (updating && (!JoinPath(dst, name, to, sizeof to) || !IsDrawer(to))) continue;
            if (unit) { cpUnits++; continue; }
            HandleEvents(FALSE);
        }
        if (!JoinPath(src, name, from, sizeof from)) {
            if (!counting) NotCopied(FALSE, "SKIPPED (path too long): ", name);
            continue;
        }
        if (!counting && LeftOut(from + skip)) continue;
        CopyStr(fit, name, sizeof fit);
        if (!counting) {
            if (l->fib->fib_DirEntryType > 0) {
                /* A drawer with an icon beside it on the Pi is a game */
                shelf = (l->shelf && !IsUnit(FilePartOf(src))) ? TRUE : FALSE;
                if (shelf || strlen(name) + ICON_LEN > 30)
                    icon = (CopyStr(to, from, sizeof to) && AppendStr(to, ".info", sizeof to) && Exists(to)) ? TRUE : FALSE;
                /* ...but for a drawer of whdsync's own that was given one */
                if (icon && !IsShelfName(name, FilePartOf(src))) shelf = FALSE;
            }
            shorter = FitName(name, l->fib->fib_DirEntryType > 0 ? TRUE : FALSE, icon, fit, sizeof fit);
        }
        if (!JoinPath(dst, fit, to, sizeof to)) {
            if (!counting) NotCopied(FALSE, "SKIPPED (path too long): ", name);
            continue;
        }
        if (HasIllegalChars(name)) {
            if (!counting) NotCopied(FALSE, "SKIPPED (a character AmigaDOS can't store): ", from);
            continue;
        }
        if (updating && !counting) {
            /* Only what is there already, and the icon of what is there */
            if (l->fib->fib_DirEntryType > 0) {
                if (l->shelf && !IsDrawer(to)) continue;
                if (l->shelf && !shelf && !LookAtGame(from, to)) continue;
            } else if (l->shelf && !Exists(to)) {
                int n = (int)strlen(to) - ICON_LEN;
                BOOL ours;
                if (n < 1 || !SameName(to + n, ".info")) continue;
                to[n] = 0;
                ours = IsDrawer(to);
                to[n] = '.';
                if (!ours) continue;
            }
        }
        if (l->fib->fib_DirEntryType > 0) {
            if (shorter && !IsDrawer(to)) { cpShort++; CopyLogLine("SHORTENED for this drive, to: ", to); }
            if (d >= MAX_DEPTH) NotCopied(FALSE, "SKIPPED (too many drawers deep): ", from);
            else if (!counting && !EnsureDrawer(to)) {
                if (IoErr() == ERROR_DISK_FULL) cpFull = TRUE;
                NotCopied(TRUE, "COULD NOT MAKE DRAWER: ", to);
            }
            else if (OpenLevel(&lev[d], from, counting)) {
                lev[d].srcLen = (int)strlen(src);          /* to come back to */
                lev[d].dstLen = (int)strlen(dst);
                CopyStr(src, from, sizeof src);
                CopyStr(dst, to, sizeof dst);
                if (!counting && !unitAt && IsUnit(name)) { unitAt = d; cpUnit++; }
                lev[d].shelf = shelf;
                lev[d].game = (updating && !counting && l->shelf && !shelf) ? TRUE : FALSE;
                lev[d].icons = (l->icons || (d == 1 && SameName(name, "WHDLoad"))) ? TRUE : FALSE;
                if (shelf && lev[d].icons) MakeIcon(dst);
                d++;
            }
        } else {
            cpChecked++;
            CopyIfNewer(from, to, dst, fit, shorter, l->fib);
            Pump();
        }
    }
    FreeMem(lev, MAX_DEPTH * sizeof *lev);
}

/* The newest dated folder in dir (names are 2026-11-18_020000, so the
   newest is the one that sorts last). */
static BOOL NewestSubdir(const char *dir, char *out, int outSize)
{
    BPTR lock = Lock((STRPTR)dir, ACCESS_READ);
    struct FileInfoBlock *fib;
    char best[108];
    best[0] = 0;
    if (!lock) return FALSE;
    fib = NewFib();
    if (fib && Examine(lock, fib)) {
        while (ExNext(lock, fib)) {
            if (fib->fib_DirEntryType <= 0) continue;
            if (fib->fib_FileName[0] < '0' || fib->fib_FileName[0] > '9') continue;
            if (strcmp((const char *)fib->fib_FileName, best) > 0)
                CopyStr(best, (const char *)fib->fib_FileName, sizeof best);
        }
    }
    FreeFib(fib);
    UnLock(lock);
    if (!best[0]) return FALSE;
    return JoinPath(dir, best, out, outSize);
}

/* Files that were there already. Drawers that failed make the sum too small. */
static long UpToDate(void)
{
    long n = cpChecked - cpCopied - cpSkipped - cpFailed - (cpLast ? 0 : cpShut);
    return n < 0 ? 0 : n;
}

/* Says in a window of its own what did not come across, and why. */
static void SayWhatIsMissing(void)
{
    static char text[LINE_SIZE];
    text[0] = 0;
    AppendNum(text, cpSkipped + cpFailed, sizeof text);
    AppendStr(text, " file(s) or drawer(s) could not be copied", sizeof text);
    if (cpIcons) {
        AppendStr(text, ",\n", sizeof text);
        AppendNum(text, cpIcons, sizeof text);
        AppendStr(text, " of them icons (.info)", sizeof text);
    }
    AppendStr(text, ".\n", sizeof text);
    if (cpFull) AppendStr(text, "\nThe drive is full, so the copy ended there. Make room and\npress \"Copy now\": it goes on where it was.\n", sizeof text);
    if (cpCut) {
        AppendStr(text, "\nThis drive cuts names off after ", sizeof text);
        AppendNum(text, cpCut, sizeof text);
        AppendStr(text, " characters. If it is a\nPFS3 drive: Tools, \"Check name length\", then \"Copy now\".\n", sizeof text);
    }
    if (cpShut) AppendStr(text, "\nThe Pi would not open some of them for this Amiga. What it\nsaid about that is on the Output page.\n", sizeof text);
    AppendStr(text, "\nEach one is on the Output page, and in\n" N_COPYLOG ".", sizeof text);
    Ask("_OK", text);
}

static void OpenOnPi(void);

/* Copies one collection's games to the drawer chosen for them. */
static void CopyNow(const char *suffix)
{
    static char build[PATH_SIZE], src[PATH_SIZE], line[LINE_SIZE], dest[PATH_SIZE];
    char name[32];
    long mode = V(cyCopyMode);
    int i;
    BOOL more;                       /* the Pi has files to open up first */

    CopyStr(dest, T(strCopyDest), sizeof dest);
    if (!dest[0]) {
        Ask("_OK", "First choose where the games go on this Amiga:\n"
                       "\"Copy into\" on the page this Amiga copies from.");
        return;
    }
    /* A game the Pi is just replacing would look as if files had gone from it */
    BaseFolder(line, sizeof line);
    if (mode == 2 && !cpLast && JoinPath(line, ".all.lock.info", src, sizeof src) && Exists(src)
        && Ask("_Go on|_Cancel", "The Pi seems to be building at this moment. An update removes\n"
                                 "files that are not in the new version of a game, so it is\n"
                                 "better to wait until the build has finished.") != 1) return;
    if (page != P_OUT) GoPage(P_OUT);
    if (!IsDrawer(dest)) {
        AddLog2("Copy: no such drawer on the Amiga - ", dest);
        return;
    }
    if (!BuildFolder(build, sizeof build)) { AddLog("Copy: the build folder path is too long."); return; }
    CopyStr(name, mode == 0 ? "new_" : "retro_", sizeof name);
    AppendStr(name, suffix, sizeof name);
    if (mode == 0) {
        if (!JoinPath(build, name, line, sizeof line) || !NewestSubdir(line, src, sizeof src)) {
            AddLog2("Copy: no new games folder yet in ", line);
            AddLog("      (it appears after a build that found new games)");
            return;
        }
    } else if (!JoinPath(build, name, src, sizeof src) || !IsDrawer(src)) {
        AddLog2("Copy: that collection isn't built yet - ", src);
        AddLog("      (check \"Build folder\" on the Set-up page)");
        return;
    }
    cpBuf = (UBYTE *)AllocMem(COPY_BUF, MEMF_PUBLIC);
    if (!cpBuf) { AddLog("Copy: not enough memory."); return; }

    cpChecked = cpCopied = cpSkipped = cpFailed = cpIcons = cpShut = 0;
    cpCut = cpLimit = 0;
    cpFull = FALSE;
    if (!cpLast) cpShort = cpMade = cpGames = cpUpdated = cpRemoved = cpKept = 0;
    cpGames = 0;
    updating = mode == 2 ? TRUE : FALSE;
    CopyStr(copyTop, dest, sizeof copyTop);
    stopAsked = FALSE;
    runState = 2;
    UpdateButtons();
    AddLog(RULE);
    AddLog2(updating ? "Updating from: " : "Copying from: ", src);
    AddLog2("        into: ", dest);
    line[0] = 0;
    for (i = 0; i < N_DIRS; i++) if (!V(chkDir[i])) {
        if (line[0]) AppendStr(line, ", ", sizeof line);
        AppendStr(line, dirNames[i], sizeof line);
    }
    if (line[0]) AddLog2("  leaving out: ", line);
    SetStatus("Seeing what there is to copy");
    SetBar(BAR_BUSY);
    cpUnits = cpUnit = 0;
    CopyTree(src, dest, TRUE);
    CopyTree(src, dest, FALSE);
    FreeMem(cpBuf, COPY_BUF);
    cpBuf = NULL;
    if (cpLog) { Close(cpLog); cpLog = 0; }

    CopyStr(line, updating ? (stopAsked ? "Update stopped: " : "Update finished: ")
                           : stopAsked ? "Copy stopped: " : "Copy finished: ", sizeof line);
    AppendNum(line, cpCopied, sizeof line);
    AppendStr(line, " file(s) copied, ", sizeof line);
    AppendNum(line, UpToDate(), sizeof line);
    AppendStr(line, " already up to date", sizeof line);
    if (cpShut && !cpLast) { AppendStr(line, ", ", sizeof line); AppendNum(line, cpShut, sizeof line); AppendStr(line, " to follow", sizeof line); }
    if (cpSkipped) { AppendStr(line, ", ", sizeof line); AppendNum(line, cpSkipped, sizeof line); AppendStr(line, " skipped", sizeof line); }
    if (cpFailed) { AppendStr(line, ", ", sizeof line); AppendNum(line, cpFailed, sizeof line); AppendStr(line, " failed", sizeof line); }
    AddLog(line);
    SetStatus(line);
    more = (cpShut && !cpLast && !stopAsked && !cpFull) ? TRUE : FALSE;
    if (updating && !more) {
        line[0] = 0;
        AppendNum(line, cpUpdated, sizeof line);
        AppendStr(line, " of the ", sizeof line);
        AppendNum(line, cpGames, sizeof line);
        AppendStr(line, " game(s) and demo(s) on this Amiga updated, ", sizeof line);
        AppendNum(line, cpRemoved, sizeof line);
        AppendStr(line, " old file(s) removed", sizeof line);
        AddLog(line);
        if (cpRemoved && V(cyRemoved) == 0) AddLog("What was removed is in the drawer whdsync_removed; delete it when you like.");
        if (cpKept) {
            line[0] = 0;
            AppendNum(line, cpKept, sizeof line);
            AppendStr(line, " file(s) written on this Amiga, such as saved games, were kept", sizeof line);
            AddLog(line);
        }
        if (!cpGames && !stopAsked) AddLog("None of these games is here yet. Choose \"Full copy\" for the first time.");
    }
    if (!more && cpMade) {
        line[0] = 0;
        AppendNum(line, cpMade, sizeof line);
        AppendStr(line, " icon(s) made, so that the Workbench shows WHDLoad and its drawers", sizeof line);
        AddLog(line);
    }
    if (!more && cpShort) {
        line[0] = 0;
        AppendNum(line, cpShort, sizeof line);
        AppendStr(line, " name(s) shortened for this drive; they are listed in " N_COPYLOG, sizeof line);
        AddLog(line);
    }
    if (cpSkipped || cpFailed) AddLog("What was left out is listed in " N_COPYLOG);
    runState = 0;
    UpdateButtons();
    if (more) {
        /* The A314 opens a file for writing even to read it, so one that is
           write-protected on the Pi can't be read here. The Pi can mend that. */
        CopyStr(line, "The Pi keeps ", sizeof line);
        AppendNum(line, cpShut, sizeof line);
        AppendStr(line, " file(s) write-protected, and the A314 can't open those.", sizeof line);
        AddLog(line);
        AddLog("Asking the Pi to change that. Then they are copied as well.");
        copyAgain = TRUE;
        OpenOnPi();
        if (runState == 1) return;                       /* FinishRun() goes on with it */
        copyAgain = FALSE;
        cpFailed += cpShut;
    }
    if (cpSkipped || cpFailed) SayWhatIsMissing();
}

/* suffix is aga, ecs, rtg, aga_laced... */
static void DoCopy(const char *suffix)
{
    CopyStr(copyWhat, suffix, sizeof copyWhat);
    cpLast = copyAgain = FALSE;
    CopyNow(copyWhat);
}

/* The collection ticked in the settings if it is the only one, or -1 */
static int OnlyCollection(void)
{
    struct Setting *s;
    int i, only = -1;
    for (s = settings; s->key; s++) if (!strcmp(s->key, "VARIANTS")) break;
    if (!s->key || !s->obj) return -1;
    for (i = 0; s->values[i] && i < MAX_LIST; i++) {
        if (!s->box[i]->val) continue;
        if (only >= 0) return -1;
        only = i;
    }
    return only;
}

/* Which collection is copied: the one this run built. For "All" and "As in
   settings" that is the only one there is, or else the one this Amiga uses. */
static const char *CopySuffixFor(BOOL simple)
{
    long v;
    if (simple) {
        v = V(rdSimple);
        if (v >= 1 && v <= 3) return simpleSuffix[v];
    } else {
        v = V(cyVariant);
        if (v >= 1 && v <= 5) return variantSuffix[v];
    }
    v = OnlyCollection();
    if (v >= 0) return variantSuffix[v + 1];
    v = V(cyCopyVariant);
    if (v < 0 || v > 4) v = 0;
    return copyVariantSuffix[v];
}

/* ================================================================== */
/* Running a command on the Pi                                         */
/* ================================================================== */
static struct MsgPort *timerPort = NULL;
static struct timerequest *timerReq = NULL;
static BOOL timerOpen = FALSE, timerPending = FALSE;

enum { RUN_TASK, RUN_INFO, RUN_SERVER, RUN_MOUNT, RUN_NAMES, RUN_SUITE };   /* the last three are this window's own business */
/* suite.c: whdsync itself, on the Pi and here */
static BOOL lookDue = TRUE, looked = FALSE;  /* for a new version, since this program started */
static BOOL restartNow = FALSE;
static int runFor = 0;                       /* the button that started this run, or 0 */
static BOOL SuiteLine(char *line);
static void SuiteNext(BOOL late, long rc);
static BOOL SuiteHush(void);
static BOOL SuiteHurry(void);
static const char *SuiteDoing(void);
static void NoSuite(int then);
static void SuiteFound(void);
static void UseFolder(char *dir);
static int runKind = RUN_TASK;

/* One command on the Pi, and the console it talks to. There is more than one
   because a run that will not end is let go of: it keeps its own console,
   which goes on answering it, and the window is free for the next run. */
struct Con {
    struct MsgPort *port;                    /* where its packets arrive; kept for the next one */
    volatile BOOL busy;                      /* our second process is still there */
    int open;                                /* handles on us not closed yet, for the record */
    struct DosPacket *wait;                  /* "is a key waiting?", not answered yet */
    int key;                                 /* 1 Ctrl-C to type, 2 typed, 3 end of file */
    BPTR in, out;
    BOOL found;                              /* a look at a drive: it answered */
    LONG seen[6];                            /* the last kinds of packet, newest first */
    char cmd[CMD_SIZE];
};
#define CONS 5
static struct Con con[CONS];
static struct Con *cur = NULL;               /* the run the window shows */
static struct Con *volatile starting = NULL; /* for our second process to pick up */
static long stopAt = 0, cutAt = 0, rcAt = 0; /* seconds into the run: Stop, Stop again, its last line */
static BOOL piDeaf = FALSE;                  /* a run had to be let go of: keep off the Pi's disk */

/* Mount Pi goes in steps, each a small run of its own */
enum { M_ASK, M_MOUNT, M_LOOK };
#define LOOK '\1'                             /* a "command" that is a drive to look at */
static int mountStep = M_ASK, mountTry = 0, mountThen = 0;
static BOOL stepLate = FALSE;                /* this step did not end in time */
static char mountPath[PATH_SIZE];            /* the drive's folder on the Pi */
static void MountLine(const char *line);
static void MountNext(BOOL looked);
static void NamesLine(const char *line);
static void NamesNext(BOOL late);

static struct Task *mainTask = NULL;
static ULONG childSig = 0;

static char lineBuf[LINE_SIZE];
static int lineLen = 0, escState = 0, u8need = 0, u8have = 0;
static unsigned char u8raw[4];
static unsigned long u8cp = 0;
static BOOL crPending = FALSE;
static BOOL sawNoCommand = FALSE, sawNoRunner = FALSE, sawNoService = FALSE;
static long runRc = -1;
static struct DateStamp runStart;
static char lastRunBefore[64];
static BOOL copyAfterRun = FALSE;
static const char *copySuffix = NULL;

static void StartTimer(void)
{
    if (!timerOpen || timerPending) return;
    timerReq->tr_node.io_Command = TR_ADDREQUEST;
    timerReq->tr_time.tv_secs = 0;
    timerReq->tr_time.tv_micro = 250000;
    SendIO((struct IORequest *)timerReq);
    timerPending = TRUE;
}

static BOOL SetupTimer(void)
{
    timerPort = MakePort();
    timerReq = (struct timerequest *)AllocMem(sizeof *timerReq, MEMF_PUBLIC | MEMF_CLEAR);
    if (!timerPort || !timerReq) return FALSE;
    timerReq->tr_node.io_Message.mn_Node.ln_Type = NT_MESSAGE;
    timerReq->tr_node.io_Message.mn_Length = sizeof *timerReq;
    timerReq->tr_node.io_Message.mn_ReplyPort = timerPort;
    if (OpenDevice((STRPTR)TIMERNAME, UNIT_VBLANK, (struct IORequest *)timerReq, 0) != 0) return FALSE;
    timerOpen = TRUE;
    return TRUE;
}

static void CleanupTimer(void)
{
    if (timerPending) {
        AbortIO((struct IORequest *)timerReq);
        WaitIO((struct IORequest *)timerReq);
        timerPending = FALSE;
    }
    if (timerOpen) CloseDevice((struct IORequest *)timerReq);
    if (timerReq) FreeMem(timerReq, sizeof *timerReq);
    FreePort(timerPort);
}

static long ElapsedSeconds(void)
{
    struct DateStamp now;
    DateStamp(&now);
    return (now.ds_Days - runStart.ds_Days) * 86400L
         + (now.ds_Minute - runStart.ds_Minute) * 60L
         + (now.ds_Tick - runStart.ds_Tick) / TICKS_PER_SECOND;
}

static void AppendDuration(char *out, long secs, int size)
{
    if (secs < 0) secs = 0;
    if (secs >= 3600) { AppendNum(out, secs / 3600, size); AppendStr(out, ":", size); secs %= 3600;
                        if (secs < 600) AppendStr(out, "0", size); }
    AppendNum(out, secs / 60, size);
    AppendStr(out, ":", size);
    if (secs % 60 < 10) AppendStr(out, "0", size);
    AppendNum(out, secs % 60, size);
}

/* ================================================================== */
/* "Update only what I already have"                                   */
/* Each game that is on this Amiga is compared with the one on the Pi.  */
/* If the Pi has a newer one, its files are copied, and files that are  */
/* not in it any more are taken away.                                   */
/*                                                                      */
/* A saved game or a high score is not in the archive either, and must  */
/* stay. The date tells: the copy gives each file the date it has in    */
/* the archive, so what the old archive left behind is no newer than    */
/* the newest of its files; what was written while playing is newer.    */
/* That date is worked out before the first file is replaced, and kept  */
/* as the date of an empty file in the game's drawer until the game is  */
/* done, for when a copy is stopped half-way.                           */
/* ================================================================== */
#define MARK_NAME     "A314GUI.updating"
#define REMOVED_NAME  "whdsync_removed"
#define BUCKETS 64

struct Ent {
    struct Ent *chain, *next;       /* in its bucket; in the whole list, newest first */
    LONG alloc, size;
    struct DateStamp date;
    BOOL dir, gone;                 /* gone: something was taken out of this drawer */
    char path[1];                   /* from the game's drawer on, as this Amiga names it */
};
struct Side { struct Ent *bucket[BUCKETS], *all; long files; BOOL marked; struct DateStamp mark; };
static struct Side *sidePi = NULL, *sideHere = NULL;
static char gameDir[PATH_SIZE];
static BOOL gameAgain;               /* counted before the Pi opened up its files */
static long gameFailed, gameShut, gameSkipped, gameCopied, gameRemoved;

static int Bucket(const char *s)
{
    unsigned int h = 0;
    for (; *s; s++) h = h * 31 + (*s >= 'A' && *s <= 'Z' ? *s + 32 : (unsigned char)*s);
    return (int)(h % BUCKETS);
}

static struct Ent *FindEnt(struct Side *s, const char *path)
{
    struct Ent *e;
    for (e = s->bucket[Bucket(path)]; e; e = e->chain) if (SameName(e->path, path)) return e;
    return NULL;
}

static void FreeSide(struct Side **sp)
{
    struct Ent *e, *n;
    if (!*sp) return;
    for (e = (*sp)->all; e; e = n) { n = e->next; FreeMem(e, e->alloc); }
    FreeMem(*sp, sizeof **sp);
    *sp = NULL;
}

/* iGame's pictures and notes: whdsync and iGame put those there, not the archive */
static BOOL IsArt(const char *path)
{
    char head[7];
    CopyStr(head, FilePartOf(path), sizeof head);
    return SameName(head, "igame.");
}

/* All that is in a drawer. pi: names are made to fit this Amiga, as the copy
   does. FALSE when anything at all was not read: then nothing may be removed. */
static BOOL ScanSide(struct Side **sp, const char *top, BOOL pi)
{
    static char at[PATH_SIZE], rel[PATH_SIZE], full[PATH_SIZE], sub[PATH_SIZE], fit[108];
    struct Level *lev = (struct Level *)AllocMem(MAX_DEPTH * sizeof *lev, MEMF_PUBLIC);
    struct Side *s = (struct Side *)AllocMem(sizeof *s, MEMF_PUBLIC | MEMF_CLEAR);
    BOOL ok = (lev && s) ? TRUE : FALSE;
    int d = 0;
    *sp = s;
    CopyStr(at, top, sizeof at);
    rel[0] = 0;
    if (ok && OpenLevel(&lev[0], at, TRUE)) d = 1; else ok = FALSE;
    while (d > 0) {
        struct Level *l = &lev[d - 1];
        struct FileInfoBlock *fib = l->fib;
        const char *name = (const char *)fib->fib_FileName;
        BOOL dir, icon = FALSE;
        struct Ent *e;
        LONG size;
        int b;
        if (stopAsked) ok = FALSE;
        if (!ok || !ExNext(l->lock, fib)) {
            LONG err = ok ? IoErr() : 0;
            if (err && err != ERROR_NO_MORE_ENTRIES) ok = FALSE;
            UnLock(l->lock);
            FreeFib(l->fib);
            if (--d > 0) { at[lev[d].srcLen] = 0; rel[lev[d].dstLen] = 0; }
            continue;
        }
        Pump();
        if (!strcmp(name, TEMP_NAME)) continue;
        if (!strcmp(name, MARK_NAME)) { if (!pi) { s->marked = TRUE; s->mark = fib->fib_Date; } continue; }
        dir = fib->fib_DirEntryType > 0 ? TRUE : FALSE;
        if (!JoinPath(at, name, full, sizeof full) || (pi && HasIllegalChars(name))) { ok = FALSE; continue; }
        CopyStr(fit, name, sizeof fit);
        if (pi) {
            if (dir && strlen(name) + ICON_LEN > 30)
                icon = (CopyStr(sub, full, sizeof sub) && AppendStr(sub, ".info", sizeof sub) && Exists(sub)) ? TRUE : FALSE;
            FitName(name, dir, icon, fit, sizeof fit);
        }
        sub[0] = 0;
        if (rel[0]) { CopyStr(sub, rel, sizeof sub); if (!AppendStr(sub, "/", sizeof sub)) ok = FALSE; }
        if (!AppendStr(sub, fit, sizeof sub)) ok = FALSE;
        size = (LONG)(sizeof *e + strlen(sub));
        e = ok ? (struct Ent *)AllocMem(size, MEMF_PUBLIC) : NULL;
        if (!e) { ok = FALSE; continue; }
        e->alloc = size;
        e->size = fib->fib_Size;
        e->date = fib->fib_Date;
        e->dir = dir;
        e->gone = FALSE;
        CopyStr(e->path, sub, (int)strlen(sub) + 1);
        b = Bucket(sub);
        e->chain = s->bucket[b];
        s->bucket[b] = e;
        e->next = s->all;
        s->all = e;
        if (!dir) { s->files++; continue; }
        if (d >= MAX_DEPTH || !OpenLevel(&lev[d], full, TRUE)) { ok = FALSE; continue; }
        lev[d].srcLen = (int)strlen(at);
        lev[d].dstLen = (int)strlen(rel);
        CopyStr(at, full, sizeof at);
        CopyStr(rel, sub, sizeof rel);
        d++;
    }
    if (lev) FreeMem(lev, MAX_DEPTH * sizeof *lev);
    return ok;
}

/* Every drawer on the way to a file */
static BOOL MakeWay(const char *path)
{
    static char part[PATH_SIZE];
    const char *p = strchr(path, ':');
    for (p = p ? p + 1 : path; *p; p++) {
        if (*p != '/') continue;
        CopyStr(part, path, sizeof part);
        part[p - path] = 0;
        if (part[0] && !EnsureDrawer(part)) return FALSE;
    }
    return TRUE;
}

/* Takes a file out of a game: into a drawer of its own beside WHDLoad, or away
   for good. A slave never goes to that drawer: iGame would list it as a game. */
static BOOL TakeAway(const char *file)
{
    static char to[PATH_SIZE], line[LINE_SIZE];
    int n = (int)strlen(file), top = (int)strlen(copyTop);
    BOOL ok;
    SetProtection((STRPTR)file, 0);
    if (V(cyRemoved) == 1 || (n > 6 && SameName(file + n - 6, ".slave"))) ok = DeleteFile((STRPTR)file) ? TRUE : FALSE;
    else {
        while (file[top] == '/') top++;
        ok = (JoinPath(copyTop, REMOVED_NAME, line, sizeof line) && JoinPath(line, file + top, to, sizeof to)
              && MakeWay(to)) ? TRUE : FALSE;
        if (ok) {
            SetProtection((STRPTR)to, 0);
            DeleteFile((STRPTR)to);                      /* one from an earlier update */
            ok = Rename((STRPTR)file, (STRPTR)to) ? TRUE : FALSE;
        }
    }
    if (ok) { cpRemoved++; CopyLogLine("REMOVED (not in the new version): ", file); }
    else NotCopied(TRUE, "COULD NOT REMOVE: ", file);
    return ok;
}

/* The files the new version doesn't have */
static void TakeAwayOld(void)
{
    static char full[PATH_SIZE];
    struct Ent *a, *d, *p;
    for (a = sideHere->all; a && !stopAsked; a = a->next) {
        if (a->dir || IsArt(a->path)) continue;
        p = FindEnt(sidePi, a->path);
        if (p && !p->dir) continue;
        if (!JoinPath(gameDir, a->path, full, sizeof full)) continue;
        if (IsNewer(&a->date, &gameOld)) {
            cpKept++;
            CopyLogLine("KEPT (written on this Amiga, a saved game?): ", full);
            continue;
        }
        if (!TakeAway(full)) continue;
        for (d = sideHere->all; d; d = d->next) {
            int n = (int)strlen(d->path);
            if (d->dir && !strncmp(d->path, a->path, n) && a->path[n] == '/') d->gone = TRUE;
        }
        Pump();
    }
    /* Drawers that are empty now. The list has the deepest first, and one that
       still has something in it is not deleted by AmigaDOS. */
    for (d = sideHere->all; d && !stopAsked; d = d->next) {
        if (!d->dir || !d->gone) continue;
        p = FindEnt(sidePi, d->path);
        if ((!p || !p->dir) && JoinPath(gameDir, d->path, full, sizeof full)) DeleteFile((STRPTR)full);
    }
}

/* A game that is on both sides. FALSE: it is up to date, there is no need to go
   into it. TRUE: go into it and copy; GameDone() follows. */
static BOOL LookAtGame(const char *from, const char *to)
{
    static char mark[PATH_SIZE];
    struct Ent *p, *a;
    BOOL ok, need = FALSE, newer = FALSE;
    BPTR f;
    cpGames++;
    gameNew = gameDated = gameAgain = FALSE;
    gameFailed = cpFailed; gameShut = cpShut; gameSkipped = cpSkipped; gameCopied = cpCopied; gameRemoved = cpRemoved;
    CopyStr(gameDir, to, sizeof gameDir);
    ok = ScanSide(&sidePi, from, TRUE);
    if (!ScanSide(&sideHere, to, FALSE)) ok = FALSE;
    if (ok) {
        for (p = sidePi->all; p; p = p->next) {
            BOOL art = IsArt(p->path);
            a = FindEnt(sideHere, p->path);
            if (p->dir) { if (!a) need = TRUE; continue; }
            if (!a || a->dir || IsNewer(&p->date, &a->date)) { need = TRUE; if (!art) newer = TRUE; }
            else if (a->size == 0 && p->size > 0) need = TRUE;
            if (a && !a->dir && !art && !IsNewer(&a->date, &p->date) && (!gameDated || IsNewer(&a->date, &gameOld))) {
                gameOld = a->date;
                gameDated = TRUE;
            }
        }
        if (sideHere->marked) { gameOld = sideHere->mark; gameDated = newer = need = TRUE; }
        if (sidePi->files == 0) newer = FALSE;           /* that can't be right: leave the game alone */
        gameAgain = (cpLast && sideHere->marked) ? TRUE : FALSE;
        if (newer && gameDated && !sideHere->marked) {
            ok = JoinPath(to, MARK_NAME, mark, sizeof mark);
            f = ok ? Open((STRPTR)mark, MODE_NEWFILE) : 0;
            if (f) { Close(f); DateFile(mark, &gameOld); }
            else ok = FALSE;
        }
        gameNew = (ok && newer && gameDated) ? TRUE : FALSE;
        if (gameNew) TakeAwayOld();
        if (!need) cpChecked += sidePi->files;
    } else need = TRUE;
    if (!ok && !stopAsked) CopyLogLine("NOTHING IS REMOVED HERE (it could not be compared): ", to);
    FreeSide(&sidePi);
    FreeSide(&sideHere);
    return need;
}

static void GameDone(void)
{
    static char mark[PATH_SIZE];
    if (!gameAgain && (cpCopied != gameCopied || cpRemoved != gameRemoved)) cpUpdated++;
    if (!stopAsked && !cpFull && cpFailed == gameFailed && cpShut == gameShut
        && JoinPath(gameDir, MARK_NAME, mark, sizeof mark) && gameNew) DeleteFile((STRPTR)mark);
    gameNew = gameDated = FALSE;
}
/* ---------------------------------------------------------------- */
/* Turning what the Pi prints into lines for the log                */
/*  - terminal escape sequences (colour) are dropped;               */
/*  - a carriage return starts the line again, as on a terminal, so */
/*    a redrawn progress bar ends up as its final state;            */
/*  - UTF-8 becomes Latin-1, the Amiga's own character set, with    */
/*    the few symbols the scripts print (ticks, arrows, dashes)     */
/*    turned into plain characters.                                 */
/* ---------------------------------------------------------------- */
static void PutChar(int c)
{
    if (crPending) { lineLen = 0; crPending = FALSE; }
    if (lineLen < LINE_SIZE - 1) lineBuf[lineLen++] = (char)c;
}

static void PutCodepoint(unsigned long cp)
{
    if (cp >= 0xA0 && cp <= 0xFF) { PutChar((int)cp); return; }
    switch (cp) {
    case 0x2713: case 0x2714: case 0x2705: PutChar('+'); return;   /* ticks */
    case 0x2717: case 0x2718: case 0x274C: PutChar('x'); return;   /* crosses */
    case 0x26A0: PutChar('!'); return;                              /* warning */
    case 0x2192: case 0x2794: PutChar('>'); return;                 /* arrows */
    case 0x2190: PutChar('<'); return;
    case 0x2013: case 0x2014: case 0x2500: PutChar('-'); return;    /* dashes, rules */
    case 0x2022: case 0x00B7: PutChar('*'); return;                 /* bullets */
    case 0x2026: PutChar('.'); PutChar('.'); PutChar('.'); return;
    case 0x2018: case 0x2019: PutChar('\''); return;
    case 0x201C: case 0x201D: PutChar('"'); return;
    case 0x2588: case 0x2589: case 0x258A: case 0x258B: case 0x258C:
    case 0x258D: case 0x258E: case 0x258F: case 0x2593: case 0x2592:
        PutChar('#'); return;                                       /* progress blocks */
    case 0x2591: PutChar('.'); return;
    }
    PutChar('?');
}


/* ================================================================== */
/* What the Pi is doing, in this window's own words                    */
/* The scripts draw their progress with characters, for a terminal.    */
/* Here that is read, never shown: it becomes the text of the status   */
/* line and the bar behind it.                                         */
/* ================================================================== */
static char doing[72];                       /* "Unpacking the games" */
static long doneNow = 0, doneAll = 0;        /* 120 of 900; 0 when not known */
static int donePct = BAR_BUSY;
static BOOL doneFolders = FALSE;             /* extract.sh counts folders, the others games */

struct Say { const char *from, *to; };

/* The label of a script's own progress bar */
static const struct Say sayBar[] = {
    { "Extracting",         "Unpacking the games" },
    { "Adding artwork",     "Adding the artwork" },
    { "Sorting",            "Sorting the games" },
    { "Checking filenames", "Checking the file names" },
    { "Checking names",     "Checking the file names" },
    { "Amiga-safe names",   "Making the names fit the Amiga" },
    { "Artwork search",     "Looking for missing artwork" },
    { "Artwork",            "Fetching the artwork" },
    { NULL, NULL } };

/* How a line starts that says a new stage has begun; the first five only
   after "[2/5]" */
#define N_STAGES 5
static const struct Say sayLine[] = {
    { "Preflight",                "Getting ready" },
    { "Updates",                  "Looking for new games" },
    { "Plan",                     "Working out what to do" },
    { "Build -",                  "Building" },
    { "Finalise",                 "Finishing off" },
    { "-- Extracting",            "Unpacking the games" },
    { "-- Sorting",               "Sorting the games" },
    { "Archives: checking",       "Looking for new games" },
    { "Artwork: checking",        "Looking for new artwork" },
    { "Artwork: not installed",   "Fetching the artwork" },
    { "Reading artwork (",        "Reading the artwork" },
    { NULL, NULL } };

static void Doing(const char *what)
{
    CopyStr(doing, what, sizeof doing);
    doneNow = doneAll = 0;
    donePct = BAR_BUSY;
}

static const char *Digits(const char *s, long *n)
{
    long v = 0;
    if (*s < '0' || *s > '9') return NULL;
    while (*s >= '0' && *s <= '9') { if (v < 100000000L) v = v * 10 + (*s - '0'); s++; }
    *n = v;
    return s;
}

/* Past the date and time, the "[2/5]" and the blanks a line may start with */
static BOOL isStage = FALSE;                 /* it had a "[2/5]" */
static const char *LineStart(const char *s)
{
    long n;
    const char *e;
    isStage = FALSE;
    while (*s == ' ') s++;
    if (strlen(s) > 20 && s[4] == '-' && s[7] == '-' && s[10] == ' ' && s[13] == ':' && s[16] == ':') s += 19;
    while (*s == ' ') s++;
    if (*s == '[' && (e = Digits(s + 1, &n)) != NULL && *e == '/' && (e = Digits(e + 1, &n)) != NULL && *e == ']') { s = e + 1; isStage = TRUE; }
    while (*s == ' ') s++;
    return s;
}

/* Is this line a drawn progress bar? Three kinds come along:
       Extracting  37% [######      ] 120/900      the scripts' own
       ########                          12.5%     curl's
       IGameAGA.lha     45%[====>    ] 1.20M       wget's
   Takes what it says. */
static BOOL ReadBar(const char *line)
{
    const char *p, *q, *e;
    long pct, now, all;
    int i, n;
    for (p = strchr(line, '%'); p; p = strchr(p + 1, '%')) {
        for (q = p; q > line && ((q[-1] >= '0' && q[-1] <= '9') || q[-1] == '.'); q--) ;
        if (q == p || !Digits(q, &pct) || pct > 100) continue;
        while (*line == ' ') line++;
        if (!strncmp(p, "% [", 3) && (e = strchr(p, ']')) != NULL
            && (e[1] == ' ' && (e = Digits(e + 2, &now)) != NULL && *e == '/' && Digits(e + 1, &all))) {
            for (n = (int)(q - line); n > 0 && line[n - 1] == ' '; n--) ;
            for (i = 0; sayBar[i].from; i++)
                if ((int)strlen(sayBar[i].from) == n && !strncmp(line, sayBar[i].from, n)) break;
            if (sayBar[i].from) CopyStr(doing, sayBar[i].to, sizeof doing);
            else { CopyStr(doing, line, sizeof doing); if (n < (int)sizeof doing) doing[n] = 0; }
            doneNow = now;
            doneAll = all;
            doneFolders = i == 0 ? TRUE : FALSE;
        } else if (p[1] == '[' || (p[1] == 0 && (line >= q || *line == '#'))) {
            CopyStr(doing, "Downloading", sizeof doing);
            doneNow = doneAll = 0;
        } else continue;
        donePct = (int)pct;
        return TRUE;
    }
    return FALSE;
}

/* "Checking for updates in: WHDLoad/Games   | 3 downloaded, downloading" */
#define CHECKING "Checking for updates in: "
static BOOL ReadUpdate(const char *line, char *folder, int size, const char **what)
{
    const char *s = LineStart(line), *bar;
    int n;
    if (strncmp(s, CHECKING, sizeof CHECKING - 1)) return FALSE;
    s += sizeof CHECKING - 1;
    bar = strchr(s, '|');
    if (!bar) return FALSE;                  /* only half of it has come */
    n = (int)(bar - s);
    while (n > 0 && s[n - 1] == ' ') n--;
    CopyStr(folder, s, size);
    if (n < size) folder[n] = 0;
    *what = bar + 1;
    while (**what == ' ') (*what)++;
    return TRUE;
}

/* The folders are looked through one after another, so the bar can say how many
   of those that are ticked on the Collections page have been done. */
static char folderWas[64];
static int folderNo = 0;
static int FolderPct(const char *folder)
{
    struct Setting *s;
    int i, all = 0;
    if (strcmp(folder, folderWas)) { CopyStr(folderWas, folder, sizeof folderWas); folderNo++; }
    for (s = settings; s->key; s++)
        if (!strcmp(s->key, "MIRROR_DIRS")) for (i = 0; i < MAX_LIST; i++) all += (int)((s->init >> i) & 1);
    return folderNo <= all ? (folderNo - 1) * 100 / all : BAR_BUSY;
}

/* "[3/8] RTG: 2310 artwork folders": three of eight have been read */
static BOOL ReadIndex(const char *line)
{
    long now, all;
    const char *p;
    while (*line == ' ') line++;
    if (*line != '[' || !strstr(line, " artwork folders") || !(p = Digits(line + 1, &now)) || *p != '/'
        || !(p = Digits(p + 1, &all)) || *p != ']' || all < 1 || now > all) return FALSE;
    Doing("Reading the artwork: pack");
    doneNow = now;
    doneAll = all;
    doneFolders = FALSE;
    donePct = (int)(now * 100 / all);
    return TRUE;
}

/* A line, or as much of it as has come: what does it say about the work? */
static void NoteLine(const char *line)
{
    static char folder[64];
    const char *what, *s;
    long n;
    int i;
    if (ReadBar(line) || ReadIndex(line)) return;
    if (ReadUpdate(line, folder, sizeof folder, &what)) {
        if (strstr(what, "waiting")) Doing("Waiting for the server");
        else if (!strncmp(what, "connecting", 10) || !strncmp(what, "logg", 4)) Doing("Connecting to the server");
        else {
            BOOL some = (Digits(what, &n) && strstr(what, "downloaded")) ? TRUE : FALSE;
            Doing(some ? "Getting " : "Looking in ");
            AppendStr(doing, folder, sizeof doing);
            if (some) { AppendStr(doing, ": ", sizeof doing); AppendNum(doing, n, sizeof doing); AppendStr(doing, " so far", sizeof doing); }
            donePct = FolderPct(folder);
        }
        return;
    }
    s = LineStart(line);
    if (!strncmp(s, "== ", 3) && strstr(s, "installing")) { Doing("Putting the collection together"); return; }
    for (i = 0; sayLine[i].from; i++)
        if ((i >= N_STAGES || isStage) && !strncmp(s, sayLine[i].from, strlen(sayLine[i].from))) { Doing(sayLine[i].to); return; }
}

/* A finished line that is only progress gets a short one in the log, or none.
   TRUE: that has been done. */
static BOOL LogProgress(const char *line)
{
    static char text[LINE_SIZE], folder[64];
    const char *what;
    long n;
    if (ReadBar(line)) {
        if (doneAll > 0) {
            CopyStr(text, "  ", sizeof text);
            AppendStr(text, doing, sizeof text);
            AppendStr(text, ": ", sizeof text);
            AppendNum(text, doneNow, sizeof text);
            if (doneFolders) AppendStr(text, doneNow == 1 ? " folder" : " folders", sizeof text);
            if (doneNow < doneAll) { AppendStr(text, " of ", sizeof text); AppendNum(text, doneAll, sizeof text); }
            else AppendStr(text, " done", sizeof text);
            AddLog(text);
        }
        return TRUE;
    }
    if (ReadUpdate(line, folder, sizeof folder, &what) && Digits(what, &n) && strstr(what, "new files")) {
        CopyStr(text, "  ", sizeof text);
        AppendStr(text, folder, sizeof text);
        if (n) { AppendStr(text, ": ", sizeof text); AppendNum(text, n, sizeof text); AppendStr(text, " new", sizeof text); }
        else AppendStr(text, ": nothing new", sizeof text);
        AddLog(text);
        return TRUE;
    }
    return FALSE;
}

/* "0:12  Unpacking the games: 120 of 900", on the bar */
static void ShowDoing(long seconds)
{
    static char status[LINE_SIZE];
    status[0] = 0;
    AppendDuration(status, seconds, sizeof status);
    AppendStr(status, "  ", sizeof status);
    AppendStr(status, doing, sizeof status);
    if (doneAll > 0) {
        BOOL pack = strstr(doing, ": pack") ? TRUE : FALSE;
        AppendStr(status, doneFolders ? ": folder " : pack ? " " : ": ", sizeof status);
        AppendNum(status, doneNow, sizeof status);
        AppendStr(status, " of ", sizeof status);
        AppendNum(status, doneAll, sizeof status);
    }
    SetStatusBar(status, donePct);
}
static void LineDone(void)
{
    long rc;
    lineBuf[lineLen] = 0;
    lineLen = 0;
    crPending = FALSE;
    piDeaf = FALSE;                          /* it speaks */
    if (!strncmp(lineBuf, RC_SENTINEL, sizeof(RC_SENTINEL) - 1)) {
        runRc = ParseLong(lineBuf + sizeof(RC_SENTINEL) - 1, &rc) ? rc : -1;
        SuiteFound();
        rcAt = ElapsedSeconds() + 1;
        return;
    }
    /* The three ways a run never gets as far as whdsync */
    if (strstr(lineBuf, "nknown command") || strstr(lineBuf, "object not found")) sawNoCommand = TRUE;
    if (strstr(lineBuf, RUNNER) && strstr(lineBuf, "No such file")) sawNoRunner = TRUE;
    if (strstr(lineBuf, "Unable to open a314") || strstr(lineBuf, "Unable to connect to")) sawNoService = TRUE;
    if (runKind == RUN_MOUNT && mountStep == M_ASK) { MountLine(lineBuf); return; }
    if (runKind == RUN_NAMES) NamesLine(lineBuf);
    if (runKind == RUN_SUITE && SuiteLine(lineBuf)) return;
    if (runKind == RUN_SERVER && lineBuf[0] && serverLines < 7 && strncmp(lineBuf, "Asking the", 10)) {
        const char *s = lineBuf;
        while (*s == ' ') s++;
        CopyStr(serverLine[serverLines++], s, sizeof serverLine[0]);
        if (strlen(s) >= sizeof serverLine[0] && serverLines < 7) {     /* a long one: carry on below */
            char *a = serverLine[serverLines - 1];
            int n = (int)strlen(a);
            while (n > 40 && a[n - 1] != ' ') n--;
            a[n - 1] = 0;
            CopyStr(serverLine[serverLines++], s + n, sizeof serverLine[0]);
        }
        Redraw(pnServer);
    }
    if (runKind == RUN_TASK || runKind == RUN_INFO) {
        if (LogProgress(lineBuf)) return;
        NoteLine(lineBuf);
    }
    AddLog(lineBuf);
}

static void FeedByte(unsigned char b)
{
    int i;
    if (escState == 1) { escState = (b == '[') ? 2 : 0; return; }
    if (escState == 2) { if (b >= 0x40 && b <= 0x7E) escState = 0; return; }
    if (u8need > 0) {
        if ((b & 0xC0) == 0x80) {
            u8cp = (u8cp << 6) | (b & 0x3F);
            u8raw[u8have++] = b;
            if (--u8need == 0) PutCodepoint(u8cp);
            return;
        }
        /* Not UTF-8 after all. The A314 pi command turns the Pi's text into
           Latin-1 on the way, so these are letters as they stand. */
        u8need = 0;
        for (i = 0; i < u8have; i++) PutChar(u8raw[i] >= 0xA0 ? u8raw[i] : '?');
    }
    if (b == 0x1B) { escState = 1; return; }
    if (b == 0x9B) { escState = 2; return; }      /* 8-bit CSI */
    if (b == '\n') { LineDone(); return; }
    if (b == '\r') { crPending = TRUE; return; }
    if (b == '\t') {
        do PutChar(' '); while ((lineLen % 8) != 0 && lineLen < LINE_SIZE - 1);
        return;
    }
    if (b < 0x20 || b == 0x7F) return;
    if (b < 0x80) { PutChar(b); return; }
    u8raw[0] = b;
    u8have = 1;
    if ((b & 0xE0) == 0xC0) { u8cp = b & 0x1F; u8need = 1; return; }
    if ((b & 0xF0) == 0xE0) { u8cp = b & 0x0F; u8need = 2; return; }
    if ((b & 0xF8) == 0xF0) { u8cp = b & 0x07; u8need = 3; return; }
    PutChar(b >= 0xA0 ? b : '?');
}

static const char *ExitMeaning(long rc)
{
    switch (rc) {
    case 0:   return "done";
    case 1:   return runKind == RUN_INFO ? "finished, see what it found" : "failed";
    case 2:   return "nothing to do, all is up to date";
    case 3:   return "network or server problem, try later";
    case 4:   return "set-up problem, see the Tools page";
    case 5:   return "done, but some archives failed";
    case 130: return "stopped";
    }
    return "failed";
}

/* ---------------------------------------------------------------- */
/* Being the console                                                 */
/* A file handle is a letter box: DOS puts a packet in the port that */
/* fh_Type names and waits for the answer. The run's two handles     */
/* name a port of ours, so its reads and writes arrive here.                */
/* ---------------------------------------------------------------- */
static void AnswerPkt(struct Con *c, struct DosPacket *p, LONG res1, LONG res2)
{
    struct MsgPort *to = p->dp_Port;
    p->dp_Res1 = res1;
    p->dp_Res2 = res2;
    p->dp_Port = c->port;
    PutMsg(to, p->dp_Link);
}

/* Answers "is a key waiting?". Held back until the timer's next tick, or
   the pi command would ask again without a pause. */
static void AnswerWait(struct Con *c)
{
    struct DosPacket *p = c ? c->wait : NULL;
    if (!p) return;
    c->wait = NULL;
    AnswerPkt(c, p, (c->key == 1 || c->key == 3) ? DOSTRUE : DOSFALSE, 0);
}

static void ConPackets(struct Con *c)
{
    struct Message *m;
    while ((m = GetMsg(c->port)) != NULL) {
        struct DosPacket *p = (struct DosPacket *)m->mn_Node.ln_Name;
        int k;
        for (k = 5; k > 0; k--) c->seen[k] = c->seen[k - 1];
        c->seen[0] = p->dp_Type;
        switch (p->dp_Type) {
        case ACTION_WRITE: {
            const UBYTE *b = (const UBYTE *)p->dp_Arg2;
            LONG n = p->dp_Arg3, i;
            if (c == cur) for (i = 0; i < n; i++) FeedByte(b[i]);
            AnswerPkt(c, p, n, 0);
            break; }
        case ACTION_READ:
            if (c->key == 1 && p->dp_Arg3 > 0) {
                *(UBYTE *)p->dp_Arg2 = 3;                    /* Ctrl-C */
                c->key = 2;
                AnswerPkt(c, p, 1, 0);
            } else AnswerPkt(c, p, 0, 0);                     /* end of file */
            break;
        case ACTION_WAIT_CHAR:
            AnswerWait(c);                                   /* (never two at once) */
            c->wait = p;
            if (c->key == 1 || c->key == 3) AnswerWait(c);
            break;
        case ACTION_SCREEN_MODE:
            AnswerPkt(c, p, DOSTRUE, 0);
            break;
        case ACTION_FINDINPUT:               /* Open("*"): the Shell and some commands */
        case ACTION_FINDOUTPUT:              /* open the console once more for themselves */
        case ACTION_FINDUPDATE: {
            struct FileHandle *f = (struct FileHandle *)BADDR(p->dp_Arg1);
            f->fh_Arg1 = 0;
            f->fh_Port = p->dp_Type == ACTION_FINDINPUT ? c->port : NULL;
            c->open++;
            AnswerPkt(c, p, DOSTRUE, 0);
            break; }
        case ACTION_CHANGE_SIGNAL:           /* who gets Ctrl-C: nobody but the Pi */
            AnswerPkt(c, p, DOSTRUE, 0);
            break;
        case ACTION_END:
            if (c->open > 0) c->open--;
            AnswerPkt(c, p, DOSTRUE, 0);
            break;
        case ACTION_SEEK:
            AnswerPkt(c, p, -1, ERROR_ACTION_NOT_KNOWN);
            break;
        default:
            AnswerPkt(c, p, DOSFALSE, ERROR_ACTION_NOT_KNOWN);
            break;
        }
    }
}

/* Every console is looked after as long as this program is there: also one
   whose run is over or was let go of. */
static void RunPackets(void)
{
    int i;
    for (i = 0; i < CONS; i++) if (con[i].port) ConPackets(&con[i]);
}

static ULONG ConSignals(void)
{
    ULONG mask = childSig;
    int i;
    for (i = 0; i < CONS; i++) if (con[i].port) mask |= 1UL << con[i].port->mp_SigBit;
    return mask;
}

static BOOL AnyBusy(void)
{
    int i;
    for (i = 0; i < CONS; i++) if (con[i].busy) return TRUE;
    return FALSE;
}

static struct Con *FreeCon(void)
{
    int i;
    for (i = 0; i < CONS; i++) {
        struct Con *c = &con[i];
        if (c->busy) continue;
        if (!c->port) c->port = MakePort();
        return c->port ? c : NULL;
    }
    return NULL;
}

/* At the very end, once nobody is busy. A port that something may still have
   a handle on is left behind, deaf: 34 bytes, instead of a crash. */
static void FreeCons(void)
{
    int i;
    for (i = 0; i < CONS; i++) {
        struct MsgPort *p = con[i].port;
        con[i].port = NULL;
        if (!p) continue;
        if (con[i].open == 0) FreePort(p);
        else { p->mp_Flags = PA_IGNORE; FreeSignal(p->mp_SigBit); }
    }
}

/* A handle on ourselves. DOS makes it, as a handle on NIL:, so that every
   field is right for this version; then it is pointed at our port. */
static BPTR ConHandle(struct Con *c, BOOL keys)
{
    BPTR fh = Open((STRPTR)"NIL:", MODE_OLDFILE);
    struct FileHandle *f;
    if (!fh) return 0;
    f = (struct FileHandle *)BADDR(fh);
    f->fh_Type = c->port;
    /* Anything but 0 here means "interactive". A real address, because a
       68000 stops dead if somebody follows an odd one, such as DOSTRUE. */
    f->fh_Port = keys ? c->port : NULL;
    f->fh_Arg1 = 0;
    return fh;
}

static void DropHandle(BPTR fh)       /* one that was never used */
{
    if (!fh) return;
    ((struct FileHandle *)BADDR(fh))->fh_Type = NULL;
    Close(fh);
}

/* Whoever starts the command may have to wait for its console, and that is
   us. So a second process does it, on every version: it asks for the command
   to be run, waits until it has finished, and goes. */
static void SAVEDS ChildMain(void)
{
    struct Con *c = starting;
    starting = NULL;
    if (c->cmd[0] == LOOK) {
        /* Done here, where it does no harm if the drive never answers */
        BPTR lock;
        ((struct Process *)FindTask(NULL))->pr_WindowPtr = (APTR)-1;      /* no requester */
        lock = Lock((STRPTR)c->cmd + 1, ACCESS_READ);
        if (lock) { c->found = TRUE; UnLock(lock); }
    } else if (v36) {
        struct TagItem tags[4];
        tags[0].ti_Tag = SYS_Input;    tags[0].ti_Data = (ULONG)c->in;
        tags[1].ti_Tag = SYS_Output;   tags[1].ti_Data = (ULONG)c->out;
        tags[2].ti_Tag = NP_StackSize; tags[2].ti_Data = 16384;
        tags[3].ti_Tag = TAG_DONE;     tags[3].ti_Data = 0;
        SystemTagList((STRPTR)c->cmd, tags);
    } else {
        Execute((STRPTR)c->cmd, c->in, c->out);
    }
    if (c->in) Close(c->in);
    if (c->out) Close(c->out);
    Forbid();                /* until this process has gone: its code is ours */
    c->busy = FALSE;
    Signal(mainTask, childSig);
}

static UWORD *seg = NULL;             /* 1.3: what CreateProc() starts */

static BOOL StartChild(struct Con *c)
{
    BYTE sig;
    if (starting) return FALSE;              /* the one before has not begun yet */
    if (!childSig) {
        sig = AllocSignal(-1);
        if (sig == -1) return FALSE;
        childSig = 1UL << sig;
    }
    mainTask = FindTask(NULL);
    c->busy = TRUE;
    starting = c;
    if (v36) {
        struct TagItem tags[5];
        tags[0].ti_Tag = NP_Entry;     tags[0].ti_Data = (ULONG)ChildMain;
        tags[1].ti_Tag = NP_Name;      tags[1].ti_Data = (ULONG)"whdsync run";
        tags[2].ti_Tag = NP_StackSize; tags[2].ti_Data = 16384;
        /* started from a Shell: hand on its command path */
        tags[3].ti_Tag = ((struct Process *)mainTask)->pr_CLI ? NP_Cli : TAG_IGNORE;
        tags[3].ti_Data = TRUE;
        tags[4].ti_Tag = TAG_DONE;     tags[4].ti_Data = 0;
        if (CreateNewProc(tags)) return TRUE;
    } else {
        if (!seg) {          /* a "loaded program" of one jump, to ChildMain */
            ULONG code = (ULONG)ChildMain;
            seg = (UWORD *)AllocMem(16, MEMF_PUBLIC | MEMF_CLEAR);
            if (seg) {
                seg[1] = 16;
                seg[4] = 0x4EF9;
                seg[5] = (UWORD)(code >> 16);
                seg[6] = (UWORD)code;
            }
        }
        if (seg && CreateProc((STRPTR)"whdsync run", 0, MKBADDR(seg + 2), 16384)) return TRUE;
    }
    c->busy = FALSE;
    starting = NULL;
    return FALSE;
}

static void FreeChild(void)            /* only once no run is going */
{
    int bit;
    if (seg) FreeMem(seg, 16);
    for (bit = 0; bit < 32; bit++) if (childSig == 1UL << bit) FreeSignal(bit);
    seg = NULL;
    childSig = 0;
}

/* Hands cmd to the Amiga's Shell, with a console of ours. NULL if it could
   not be done. */
static struct Con *Launch(const char *cmd)
{
    struct Con *c = FreeCon();
    int i;
    if (!c) return NULL;
    c->wait = NULL;
    c->key = 0;
    c->found = FALSE;
    c->open = 0;
    c->in = c->out = 0;
    for (i = 0; i < 6; i++) c->seen[i] = 0;
    CopyStr(c->cmd, cmd, sizeof c->cmd);
    if (cmd[0] == LOOK) return StartChild(c) ? c : NULL;
    c->in = ConHandle(c, TRUE);
    c->out = ConHandle(c, FALSE);
    if (c->in && c->out) {
        c->open = 2;
        if (StartChild(c)) return c;
        c->open = 0;
    }
    DropHandle(c->in);
    DropHandle(c->out);
    return NULL;
}

/* Starts cmd on the Pi. */
static BOOL StartRun(const char *cmd, int kind, BOOL copyAfter, const char *suffix)
{
    long dummy;

    if (runState != 0) return FALSE;

    /* What the last run record says now, to tell afterwards whether this
       run wrote a new one. */
    if (kind == RUN_TASK) ReadLastRun(lastRunBefore, sizeof lastRunBefore, &dummy, NULL, 0);

    lineLen = 0; escState = 0; u8need = 0; crPending = FALSE;
    sawNoCommand = sawNoRunner = sawNoService = FALSE;
    runRc = -1; stopAsked = FALSE; stopAt = cutAt = rcAt = 0;
    cur = Launch(cmd);
    if (!cur) {
        AddLog("Could not start a Shell to run the command. If earlier runs never");
        AddLog("ended, close this window and open it again.");
        return FALSE;
    }
    runKind = kind;
    if (kind == RUN_SERVER) { serverLines = 0; serverState = 1; }
    DateStamp(&runStart);
    copyAfterRun = copyAfter;
    copySuffix = suffix;
    runState = 1;
    logFollow = TRUE;
    UpdateButtons();
    if (kind < RUN_MOUNT) AddLog(RULE);
    if (cmd[0] != LOOK && !(kind == RUN_SUITE && SuiteHush())) AddLog(cmd);
    if (kind < RUN_MOUNT) AddLog(RULE);
    folderNo = 0;
    folderWas[0] = 0;
    Doing(kind == RUN_MOUNT ? "Mounting the Pi's drive" : kind == RUN_NAMES ? "Asking how long names may be" : kind == RUN_SUITE ? SuiteDoing() : kind == RUN_SERVER ? "Asking the download server"
          : kind == RUN_INFO ? "Asking the Pi" : "Starting on the Pi");
    ShowDoing(0);
    StartTimer();
    return TRUE;
}

/* Over once our second process has gone: it goes when the command has ended.
   The count of handles is not asked, as not every Kickstart's Shell closes
   all it opened. */
static BOOL RunOver(void)
{
    return (runState == 1 && (!cur || !cur->busy)) ? TRUE : FALSE;
}

static void FinishRun(void)
{
    static char line[LINE_SIZE], result[LINE_SIZE], when[64];
    long code, fileCode;
    BOOL never;

    if (lineLen > 0) LineDone();              /* a last line with no newline */
    if (runKind == RUN_NAMES) {
        BOOL late = stepLate;
        stepLate = FALSE;
        runState = 0;
        cur = NULL;
        NamesNext(late);
        if (runState == 0) UpdateButtons();
        return;
    }
    if (runKind == RUN_SUITE) {
        BOOL late = stepLate;
        stepLate = FALSE;
        runState = 0;
        cur = NULL;
        SuiteNext(late, runRc);
        if (runState == 0) UpdateButtons();
        return;
    }
    if (runKind == RUN_MOUNT) {
        BOOL looked = (cur && cur->found) ? TRUE : FALSE;
        runState = 0;
        cur = NULL;
        MountNext(looked);
        if (runState == 0) UpdateButtons();
        return;
    }
    code = runRc;
    never = (code < 0 && (sawNoCommand || sawNoRunner || sawNoService)) ? TRUE : FALSE;
    result[0] = 0;
    /* all.sh's own record, if this run wrote one: its one-line result, and
       its exit code where the last line went missing. */
    if (runKind == RUN_TASK && !piDeaf && ReadLastRun(when, sizeof when, &fileCode, result, sizeof result)
        && strcmp(when, lastRunBefore)) {
        if (code < 0) code = fileCode;
    } else {
        result[0] = 0;
    }

    CopyStr(line, "Finished after ", sizeof line);
    AppendDuration(line, ElapsedSeconds(), sizeof line);
    AppendStr(line, " - ", sizeof line);
    if (never) CopyStr(line, "It could not start. The Output page says what to do.", sizeof line);
    else if (code < 0) AppendStr(line, stopAt ? "stopped" : "it broke off before the end", sizeof line);
    else {
        AppendStr(line, ExitMeaning(code), sizeof line);
        if (code > 0 && code != 130) {
            AppendStr(line, " (code ", sizeof line);
            AppendNum(line, code, sizeof line);
            AppendStr(line, ")", sizeof line);
        }
    }
    AddLog(RULE);
    if (result[0]) AddLog(result);
    AddLog(line);
    if (runKind == RUN_SERVER && !never && code >= 0 && code != 130)
        SetStatus(code == 0 ? "The download server is working." : "Downloads would not work just now. The Server page says why.");
    else SetStatus(line);
    if (never) {
        const char *a, *b;
        if (sawNoCommand) {
            a = "The Amiga could not run the Pi command. Check \"Pi command\" on the";
            b = "Set-up page: it is what you type in a Shell to run a Pi program.";
        } else if (sawNoRunner) {
            a = "The Pi has no " RUNNER " in the scripts folder. That is \"Pi folder\" and";
            b = "\"Scripts folder\" on the Set-up page together.";
        } else {
            a = "The A314 did not answer. Is the Pi running? It needs a minute or so";
            b = "after switching on. Then try again.";
        }
        AddLog(a);
        AddLog(b);
        if (runKind == RUN_SERVER) {
            serverLines = 0;
            CopyStr(serverLine[serverLines++], a, sizeof serverLine[0]);
            CopyStr(serverLine[serverLines++], b, sizeof serverLine[0]);
        }
    }
    runState = 0;
    cur = NULL;
    if (runKind == RUN_SERVER) {
        serverState = code == 0 ? 2 : 3;
        if (code != 0 && serverLines == 0)
            CopyStr(serverLine[serverLines++], "The check did not finish. The Output page has what it said.", sizeof serverLine[0]);
        Redraw(pnServer);
    }
    UpdateButtons();

    if (never && sawNoRunner && !sawNoCommand && runFor && !stopAt) {   /* put it there, and go on */
        copyAgain = copyAfterRun = FALSE;
        NoSuite(runFor);
        return;
    }
    if (copyAgain) {                                     /* the Pi has opened up its files */
        copyAgain = FALSE;
        if (stopAt || piDeaf) return;
        cpLast = TRUE;
        CopyNow(copyWhat);
        return;
    }
    if (copyAfterRun) {
        copyAfterRun = FALSE;
        if (code == 0 || code == 5) DoCopy(copySuffix);
        else if (code == 2) AddLog("Nothing new was built, so there is nothing new to copy.");
        else AddLog("The copy to the Amiga was skipped, because the run did not finish.");
    }
}

/* Lets go of a run that will not end, whatever it is waiting for. Its console
   keeps telling it "end of file", so that it goes when it can, and nothing of
   it is shown any more. The Pi is told by another way to stop the script. */
static void LetGo(void)
{
    static char line[LINE_SIZE], cmd[CMD_SIZE];
    struct Con *c = cur;
    int i;
    if (runState != 1 || !c) return;
    if (c->busy) {
        c->key = 3;
        AnswerWait(c);
        if (runKind >= RUN_MOUNT) stepLate = TRUE;
        cur = NULL;
        if (runKind >= RUN_MOUNT) { FinishRun(); return; }
        if (lineLen > 0) LineDone();
        piDeaf = runRc < 0 ? TRUE : FALSE;      /* its script did not end either */
        AddLog("The Pi command on this Amiga did not end, so this window has let go of it.");
        if (runRc < 0 && BuildStop(cmd, sizeof cmd) && Launch(cmd))
            AddLog("The Pi has been told separately to stop the run.");
        CopyStr(line, "(If you report this: open ", sizeof line);
        AppendNum(line, c->open, sizeof line);
        AppendStr(line, ", packets", sizeof line);
        for (i = 0; i < 6; i++) { AppendStr(line, " ", sizeof line); AppendNum(line, c->seen[i], sizeof line); }
        AppendStr(line, ")", sizeof line);
        AddLog(line);
    }
    FinishRun();
}

/* Stop, during a run: types Ctrl-C, which the pi command passes on. Pressed
   again, tells the pi command its input has ended, which cuts the run off.
   If that does not end it within a few seconds either, RunTick() lets go. */
#define CUT_WAIT 5
static void StopRun(void)
{
    if (!cur) return;
    if (!stopAt) {
        stopAt = ElapsedSeconds() + 1;                  /* never 0 */
        cur->key = 1;
        AddLog("Stop: asking the Pi to stop (as Ctrl-C does). It finishes tidily first.");
        SetStatusBar("Stopping...", BAR_BUSY);
    } else if (!cutAt) {
        cutAt = ElapsedSeconds() + 1;
        cur->key = 3;
        AddLog("Stop: cutting the run off.");
    } else return;
    AnswerWait(cur);
}

/* On each tick of the timer: the answer to "is a key waiting?", for every
   console, or the pi command would never end. */
static void AnswerWaits(void)
{
    int i;
    for (i = 0; i < CONS; i++) AnswerWait(&con[i]);
}

/* On each tick of the timer during a run */
static void RunTick(void)
{
    static char status[LINE_SIZE];
    long now = ElapsedSeconds();
    if (runState != 1 || RunOver()) return;
    if ((runKind == RUN_MOUNT && now >= 30) || (runKind == RUN_NAMES && now >= 10) || (runKind == RUN_SUITE && SuiteHurry() && now >= 60)) { LetGo(); return; }
    if ((cutAt && now >= cutAt + CUT_WAIT) || (rcAt && now >= rcAt + CUT_WAIT)) {
        LetGo();
        return;
    }
    if (!stopAt) {
        if (lineLen > 0 && (runKind == RUN_TASK || runKind == RUN_INFO)) { lineBuf[lineLen] = 0; NoteLine(lineBuf); }
        ShowDoing(now);
        return;
    }
    CopyStr(status, "Stopping ", sizeof status);
    AppendDuration(status, now, sizeof status);
    if (!cutAt && now >= stopAt + 15) AppendStr(status, ". Stop again cuts it off at once.", sizeof status);
    SetStatusBar(status, BAR_BUSY);
}

/* ================================================================== */
/* Button actions                                                      */
/* ================================================================== */
enum { ID_ADVANCED = -1, ID_NONE = 0, ID_START, ID_STOP, ID_COPY, ID_STATUS, ID_SERVER, ID_SAVE, ID_LOG, ID_MOUNT, ID_NAMES,
       ID_HIDE, ID_BIG, ID_MODE, ID_CLEAR, ID_RELEASE,
       ID_TOOL = 20 };
static BOOL wantQuit = FALSE;
static void DoAction(int id);

/* What was asked for, now that the drive or the length of names is settled.
   What was said about that stays on the Output page. */
static BOOL goingOn = FALSE;
static void GoOn(int id)
{
    goingOn = TRUE;
    DoAction(id);
    goingOn = FALSE;
}

/* Settings changed but not saved: the run would not see them. */
static BOOL OfferSaveFirst(void)
{
    long r;
    if (!AnySettingChanged()) return TRUE;
    r = Ask("_Save and run|_Run without saving|_Cancel",
                "Some settings have changed but are not saved yet.\n"
                "The scripts read retroplay.conf, so this run would\n"
                "not see them.");
    if (r == 1) return SaveConf();
    return r == 2 ? TRUE : FALSE;
}

static void DoStart(void)
{
    static char cmd[CMD_SIZE], why[LINE_SIZE];
    BOOL simple = advanced ? FALSE : TRUE;
    BOOL copy = V(chkCopyAfter) ? TRUE : FALSE;
    BOOL ok;
    long task = V(rdTask);

    ok = simple ? BuildSimple(cmd, sizeof cmd, why, sizeof why)
                : BuildAdvanced(cmd, sizeof cmd, why, sizeof why);
    if (!ok) { Ask("_OK", why); return; }
    if (!simple && !(TB(task) & MASK_COPY)) copy = FALSE;   /* only after a build */
    if (copy && !T(strCopyDest)[0]) {
        Ask("_OK", "\"Copy after a build\" is ticked, but no\n"
                       "drawer is chosen yet. Choose one beside \"Copy into\".");
        return;
    }
    if (!OfferSaveFirst()) return;
    if (StartRun(cmd, RUN_TASK, copy, copy ? CopySuffixFor(simple) : NULL) && page != P_OUT) GoPage(P_OUT);
}

/* The tools only look, or do one small job; they never lead to a copy. */
static void DoInfo(const char *option, int kind)
{
    static char cmd[CMD_SIZE], why[LINE_SIZE];
    if (!BuildInfo(cmd, sizeof cmd, option, why, sizeof why)) { Ask("_OK", why); return; }
    if (StartRun(cmd, kind, FALSE, NULL)) {
        int p = kind == RUN_SERVER ? P_SERVER : P_OUT;
        if (page != p) GoPage(p);
    }
}

/* Has the Pi make the files in build/ ones the A314 can open */
static void OpenOnPi(void) { DoInfo("--make-copyable", RUN_INFO); }

static void DoSave(void)
{
    if (SaveConf()) {
        if (SavePrefs()) SetStatus("Saved. (retroplay.conf, and this window's own choices)");
        else AddLog("Could not write " N_PREFS " - is the disk write-protected?");
    }
}

static void SaveLog(void)
{
    BPTR fh = Open((STRPTR)fOutput, MODE_NEWFILE);
    BOOL ok = fh ? TRUE : FALSE;
    int i;
    for (i = 0; ok && i < nLog; i++) ok = (PutText(fh, logLine[i] + 1) && PutText(fh, "\n")) ? TRUE : FALSE;
    if (fh && !CloseOK(fh)) ok = FALSE;
    SetStatus(ok ? "Saved as " N_OUTPUT " in this program's folder." : "Could not write " N_OUTPUT);
}


/* ================================================================== */
/* Mount Pi                                                            */
/* ================================================================== */
/* The drive's name as DOS wants it, with its colon, which is put back into
   the field too. FALSE if it can't be one. */
static BOOL DriveName(char *out, int size)
{
    const char *s = T(strDrive);
    int n = 0;
    while (*s == ' ') s++;
    while (s[n] && s[n] != ':' && s[n] != ' ') {
        unsigned char c = (unsigned char)s[n];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-')) return FALSE;
        n++;
    }
    if (n < 1 || n > 30 || (s[n] == ':' && s[n + 1] && s[n + 1] != ' ')) return FALSE;
    CopyStr(out, s, size);
    out[n] = 0;
    AppendStr(out, ":", size);
    if (strcmp(out, T(strDrive))) SetT(strDrive, out);
    return TRUE;
}

static void RefreshTaskPage(void);

static const char badDrive[] = "The Pi drive on the Set-up page has to be a drive's\n"
                               "name, such as PI0:\n\n"
                               "Letters, digits, _ and - only, and no more than 30.";

/* Shows what LoadConf() read in the controls that are there already. */
static void ReloadConf(void)
{
    struct Setting *s;
    int i;
    LoadConf();
    for (s = settings; s->key; s++) {
        if (s->page == PG_NONE || !s->obj) continue;
        SettingBaseline(s);
        switch (s->kind) {
        case K_CHOICE:
            s->cyc[s->nvalues] = NULL;
            if (s->init == s->nvalues) {
                CopyStr(s->keepLabel, "As it is: ", sizeof s->keepLabel);
                AppendStr(s->keepLabel, s->raw, sizeof s->keepLabel);
                s->cyc[s->nvalues] = s->keepLabel;
                s->cyc[s->nvalues + 1] = NULL;
            }
            s->obj->val = s->init;
            break;
        case K_LIST:
            for (i = 0; s->values[i] && i < MAX_LIST; i++) s->box[i]->val = (s->init >> i) & 1;
            break;
        case K_TEXT:
            SetT(s->obj, s->raw);
            break;
        default:
            s->obj->val = s->init;
        }
    }
    ShowConfNote();
    RefreshTaskPage();
    if (win && overlay == OV_NONE) DrawPage();
}

/* Another whdsync folder on the Set-up page has settings of its own. Changes
   not saved yet are kept, and go into that folder's file. */
static void CheckBase(void)
{
    if (!strcmp(confBase, prefBase)) return;
    SetConfPaths();
    if (!AnySettingChanged()) ReloadConf();
}

/* Are both on one disk? Unsure counts as yes. */
static BOOL SameDisk(const char *a, const char *b)
{
    BPTR la = Lock((STRPTR)a, ACCESS_READ), lb = Lock((STRPTR)b, ACCESS_READ);
    BOOL same = TRUE;
    if (la && lb && ((struct FileLock *)BADDR(la))->fl_Volume != ((struct FileLock *)BADDR(lb))->fl_Volume) same = FALSE;
    if (la) UnLock(la);
    if (lb) UnLock(lb);
    return same;
}

/* "X/scripts" -> "X". FALSE: it isn't in a folder of that name. */
static BOOL CutScripts(char *path)
{
    int n = (int)strlen(path);
    if (n < 9 || strcmp(path + n - 8, "/scripts")) return FALSE;
    path[n - 8] = 0;
    return TRUE;
}

/* Is dir the whdsync folder? */
static BOOL HasScripts(const char *dir)
{
    static char p[PATH_SIZE];
    if (JoinPath(dir, "start.sh", p, sizeof p) && Exists(p)) return TRUE;
    return (JoinPath(dir, "scripts/start.sh", p, sizeof p) && Exists(p)) ? TRUE : FALSE;
}

/* The Pi's /etc/opt/a314/a314fs.conf goes by. Its entry is called PI0, whatever
   the drive is called on the Amiga; "path" is the folder it shows. */
static BOOL inPI0 = FALSE;
static void MountLine(const char *line)
{
    const char *p = strstr(line, "\"PI0\""), *e;
    if (p) inPI0 = TRUE; else p = line;
    if (!inPI0 || mountPath[0] || !(p = strstr(p, "\"path\"")) || !(p = strchr(p + 6, '"'))) return;
    e = strchr(++p, '"');
    if (!e || e - p >= PATH_SIZE) return;
    CopyStr(mountPath, p, sizeof mountPath);
    mountPath[e - p] = 0;
    if (e - p > 1 && mountPath[e - p - 1] == '/') mountPath[e - p - 1] = 0;
}

/* Does the mount list have an entry for this drive? (name without colon) */
static BOOL ListHasDrive(const char *file, const char *name)
{
    static char line[LINE_SIZE];
    int n = (int)strlen(name), i;
    BOOL found = FALSE;
    if (!Exists(file) || !OpenLines(file)) return FALSE;
    while (!found && GetLine(line, sizeof line)) {
        const char *p = line;
        while (*p == ' ' || *p == '\t') p++;
        for (i = 0; i < n; i++) if ((p[i] | 32) != (name[i] | 32)) break;
        if (i == n && p[n] == ':') found = TRUE;
    }
    CloseLines();
    return found;
}

#define OWN_LIST "RAM:whdsync-mountlist"
/* The entry the A314 software comes with, under the name chosen here */
static BOOL WriteOwnList(const char *drive)
{
    BPTR fh = Open((STRPTR)OWN_LIST, MODE_NEWFILE);
    BOOL ok;
    if (!fh) return FALSE;
    ok = (PutText(fh, drive)
          && PutText(fh, "    FileSystem      = l:a314fs\n"
                         "        Device          = a314.device\n"
                         "        Unit            = 0\n"
                         "        Surfaces        = 1\n"
                         "        BlocksPerTrack  = 10\n"
                         "        Reserved        = 2\n")
          && PutText(fh, "        LowCyl          = 0\n"
                         "        HighCyl         = 100\n"
                         "        StackSize       = 1000\n"
                         "        Mount           = 1\n"
                         "        DosType         = 0x33313400\n"
                         "#\n")) ? TRUE : FALSE;
    return (CloseOK(fh) && ok) ? TRUE : FALSE;
}

/* The next way to mount it that this Amiga has. FALSE if there is none. */
static BOOL TryMount(const char *drive)
{
    static char cmd[CMD_SIZE], file[PATH_SIZE], name[36];
    static const char *const from[] = { "DEVS:Mountlist", "DEVS:a314fs-mountlist", OWN_LIST };
    int t;
    CopyStr(name, drive, sizeof name);
    name[strlen(name) - 1] = 0;
    while ((t = mountTry++) < 5) {
        CopyStr(cmd, "Mount ", sizeof cmd);
        if (t < 2) {                                    /* 2.1 and later: a file for each drive */
            if (!v36 || !JoinPath(t ? "SYS:Storage/DOSDrivers" : "DEVS:DOSDrivers", name, file, sizeof file)
                || !Exists(file)) continue;
            AppendStr(cmd, file, sizeof cmd);
        } else {
            if (t < 4 && !ListHasDrive(from[t - 2], name)) continue;
            if (t == 4 && (!Exists("L:a314fs") || !Exists("DEVS:a314.device") || !WriteOwnList(drive))) continue;
            AppendStr(cmd, drive, sizeof cmd);
            AppendStr(cmd, " FROM ", sizeof cmd);
            AppendStr(cmd, from[t - 2], sizeof cmd);
        }
        mountStep = M_MOUNT;
        return StartRun(cmd, RUN_MOUNT, FALSE, NULL);
    }
    return FALSE;
}

static void MountFailed(const char *a, const char *b)
{
    AddLog(a);
    if (b) AddLog(b);
    SetStatus("The Pi's drive is not mounted. The Output page says why.");
}

/* Mounted, and it answers: point the rest of the window at it. */
static void Mounted(const char *drive)
{
    static char dir[PATH_SIZE], text[LINE_SIZE], quest[LINE_SIZE];
    const char *sub = T(strPiScripts);
    int n, then = mountThen;

    CopyStr(text, drive, sizeof text);
    AppendStr(text, " is mounted.", sizeof text);
    if (mountPath[0]) {
        AppendStr(text, " It is the folder ", sizeof text);
        AppendStr(text, mountPath, sizeof text);
        AppendStr(text, " on the Pi.", sizeof text);
    }
    AddLog(text);
    CopyStr(text, drive, sizeof text);
    AppendStr(text, " is mounted.", sizeof text);
    SetStatus(text);
    piDeaf = FALSE;

    /* Up to 0.9.9 the scripts were mostly in whdsync itself */
    if (sub[0] != '/' && JoinPath(drive, sub, dir, sizeof dir) && !HasScripts(dir) && CutScripts(dir) && HasScripts(dir)) {
        CopyStr(text, sub, sizeof text);
        if (CutScripts(text)) { SetT(strPiScripts, text); AddLog2("Scripts folder is ", text); }
    }
    if (sub[0] != '/' && JoinPath(drive, sub, dir, sizeof dir) && HasScripts(dir)) {
        /* The scripts are on the drive: then both sides have to mean the same folder */
        if (mountPath[0] && strcmp(mountPath, T(strPiHome)) && IsSafeFieldText(mountPath)) {
            CopyStr(quest, "On the Pi, this drive is the folder\n   ", sizeof quest);
            AppendStr(quest, mountPath, sizeof quest);
            AppendStr(quest, "\nbut \"Pi folder\" on the Set-up page is\n   ", sizeof quest);
            AppendStr(quest, T(strPiHome), sizeof quest);
            AppendStr(quest, "\n\nThe scripts are on this drive. Change it?", sizeof quest);
            if (Ask("_Change it|_Leave it", quest) == 1) {
                SetT(strPiHome, mountPath);
                AddLog2("Pi folder is now ", mountPath);
            }
        }
        /* This program is somewhere else on the Amiga, and nothing was set.
           If the scripts are there too, it is a copy the Pi knows nothing of. */
        if ((!prefBase[0] || !strcmp(prefBase, "PROGDIR:"))) {
            static char own[PATH_SIZE];
            BaseFolder(own, sizeof own);
            if (!HasScripts(own) || (!SameDisk(own, dir)
                && Ask("_Use the Pi's|_Leave it", "There is a whdsync folder beside this program, and one\n"
                       "on the Pi's drive. The Pi uses the one on its drive.\n\n"
                       "Show and save the settings of that one from now on?") == 1)) {
                n = (int)strlen(dir);
                if (n > 8 && !strcmp(dir + n - 8, "/scripts")) dir[n - 8] = 0;
                SetT(strBase, dir);
                AddLog2("The whdsync folder, from here, is now ", dir);
            }
        }
    }
    if (JoinPath(drive, sub, dir, sizeof dir) && sub[0] != '/' && HasScripts(dir)) UseFolder(dir);
    else CheckBase();
    if (!confFound && !AnySettingChanged()) ReloadConf();
    RefreshTaskPage();
    if (!looked) lookDue = TRUE;
    CopyStr(text, drive, sizeof text);
    AppendStr(text, " is mounted, and answers.", sizeof text);
    SetStatus(text);
    mountThen = 0;
    if (then) GoOn(then);
}

/* A step has ended: what it found decides the next. */
static void MountNext(BOOL looked)
{
    static char drive[36], look[40];
    BOOL late = stepLate;
    stepLate = FALSE;
    if (mountStep == M_MOUNT && Exists(OWN_LIST)) DeleteFile((STRPTR)OWN_LIST);
    if (stopAt) { AddLog("Mount Pi: stopped."); SetStatus("Stopped."); return; }
    if (!DriveName(drive, sizeof drive)) { MountFailed("The name of the Pi drive was changed meanwhile.", NULL); return; }
    if (mountStep == M_ASK) {
        if (sawNoCommand) {
            MountFailed("The Amiga could not run the Pi command. Check \"Pi command\" on the",
                        "Set-up page: it is what you type in a Shell to run a Pi program.");
            return;
        }
        if (sawNoService || late) {
            MountFailed("The Pi does not answer yet, so nothing was mounted. It needs a minute or",
                        "so after switching on. Then press \"Mount Pi\" again.");
            return;
        }
    }
    if (mountStep == M_LOOK) {
        if (looked) { Mounted(drive); return; }
        AddLog2(late ? "It is in the Amiga's list, but does not answer: " : "It is in the Amiga's list, but can't be read: ", drive);
        MountFailed("The A314's file system gives up when the Pi was not ready as it was mounted.",
                    "Restart the Amiga, wait until the Pi is up, and press \"Mount Pi\" again.");
        return;
    }
    if (NameThere(drive)) {
        mountStep = M_LOOK;
        look[0] = LOOK;
        CopyStr(look + 1, drive, sizeof look - 1);
        if (!StartRun(look, RUN_MOUNT, FALSE, NULL)) MountFailed("Could not look at the drive.", NULL);
        return;
    }
    if (TryMount(drive)) return;
    if (runState != 0) return;
    if (!Exists("L:a314fs") || !Exists("DEVS:a314.device"))
        MountFailed("The A314 software is not complete on this Amiga: L:a314fs and",
                    "DEVS:a314.device are needed. Copy them from the A314 release.");
    else MountFailed("The Amiga's Mount command did not take it. What it said is above.", NULL);
}

/* then: the button that needed the drive, to go on with afterwards; or 0 */
static void StartMount(int then)
{
    static char drive[36], cmd[CMD_SIZE];
    if (runState != 0) return;
    if (!DriveName(drive, sizeof drive)) { Ask("_OK", badDrive); return; }
    if (!T(strPiCmd)[0] || !IsSafeFieldText(T(strPiCmd))) {
        Ask("_OK", "Set the Pi command on the Set-up page first.\nWith the A314 software it is: pi");
        return;
    }
    mountThen = then;
    mountTry = 0;
    stepLate = FALSE;
    mountPath[0] = 0;
    inPI0 = FALSE;
    if (page != P_OUT) GoPage(P_OUT);
    AddLog(RULE);
    AddLog2("Mount Pi: first, does the Pi answer? Then ", drive);
    mountStep = M_ASK;
    CopyStr(cmd, T(strPiCmd), sizeof cmd);
    AppendStr(cmd, " cat /etc/opt/a314/a314fs.conf", sizeof cmd);
    StartRun(cmd, RUN_MOUNT, FALSE, NULL);
}

/* Before anything that works on the Pi's drive. FALSE: not now (it is being
   mounted first, and id follows by itself). */
static BOOL goWithout = FALSE;
static BOOL DriveReady(int id)
{
    static char drive[36], text[LINE_SIZE];
    long r;
    if (DriveName(drive, sizeof drive) && NameThere(drive)) return TRUE;
    if (goWithout && id != ID_START) return TRUE;    /* Start asks every time */
    CopyStr(text, "The Pi's drive ", sizeof text);
    AppendStr(text, T(strDrive), sizeof text);
    AppendStr(text, " is not mounted on this Amiga.\nIt is where the settings and the finished games are.", sizeof text);
    r = Ask("_Mount Pi|_Go on without|_Cancel", text);
    if (r == 1) StartMount(id);
    if (r == 2) goWithout = TRUE;
    return r == 2 ? TRUE : FALSE;
}
/* ================================================================== */
/* A folder with artwork of your own                                   */
/* It is picked on the Pi's drive as this Amiga sees it; the settings  */
/* hold it as the Pi knows it.                                         */
/* ================================================================== */
/* The way from the top of its disk down to a drawer: "whdsync/my art".
   Lets go of the lock. */
static BOOL WayDown(BPTR lock, char *out, int size)
{
    static char below[PATH_SIZE];
    struct FileInfoBlock *fib = NewFib();
    BOOL ok = fib ? TRUE : FALSE;
    out[0] = 0;
    while (ok && lock) {
        BPTR up = ParentDir(lock);
        if (up) {
            CopyStr(below, out, sizeof below);
            ok = (Examine(lock, fib) && CopyStr(out, (const char *)fib->fib_FileName, size)
                  && (!below[0] || (AppendStr(out, "/", size) && AppendStr(out, below, size)))) ? TRUE : FALSE;
        }
        UnLock(lock);
        lock = up;
    }
    if (lock) UnLock(lock);
    FreeFib(fib);
    return ok;
}

/* The folder on the Pi that is the top of its drive here */
static const char *PiTop(void) { return mountPath[0] ? mountPath : T(strPiHome); }

/* PI0:my_art -> /home/pi/my_art. FALSE: it is not on the Pi's drive. */
static BOOL AmigaToPi(const char *pick, char *out, int size)
{
    static char drive[36], way[PATH_SIZE], top[PATH_SIZE], back[PATH_SIZE];
    BPTR a, b;
    BOOL same;
    int n;
    if (!DriveName(drive, sizeof drive) || !NameThere(drive)) return FALSE;
    a = Lock((STRPTR)pick, ACCESS_READ);
    b = Lock((STRPTR)drive, ACCESS_READ);
    same = (a && b && ((struct FileLock *)BADDR(a))->fl_Volume == ((struct FileLock *)BADDR(b))->fl_Volume) ? TRUE : FALSE;
    if (!same) { if (a) UnLock(a); if (b) UnLock(b); return FALSE; }
    if (!WayDown(b, top, sizeof top)) { UnLock(a); return FALSE; }
    if (!WayDown(a, way, sizeof way)) return FALSE;
    /* top is only something when the drive's name is an assign to a drawer */
    n = (int)strlen(top);
    if (n) {
        if (strncmp(way, top, n) || (way[n] && way[n] != '/')) return FALSE;
        CopyStr(back, way + n + (way[n] ? 1 : 0), sizeof back);
        CopyStr(way, back, sizeof way);
    }
    /* it has to be there by that name too */
    if (way[0] && (!JoinPath(drive, way, back, sizeof back) || !Exists(back))) return FALSE;
    if (!CopyStr(out, PiTop(), size)) return FALSE;
    if (!way[0]) return TRUE;
    if (out[0] && out[strlen(out) - 1] != '/' && !AppendStr(out, "/", size)) return FALSE;
    return AppendStr(out, way, size);
}

/* And back, for where the file selector opens */
static void PiToAmiga(const char *pi, char *out, int size)
{
    static char drive[36], base[PATH_SIZE];
    const char *top = PiTop();
    int n = (int)strlen(top);
    BOOL ok = FALSE;
    if (!DriveName(drive, sizeof drive)) drive[0] = 0;
    while (n > 0 && top[n - 1] == '/') n--;
    if (strchr(pi, ':')) ok = CopyStr(out, pi, size);
    else if (pi[0] && pi[0] != '/') {
        BaseFolder(base, sizeof base);
        ok = JoinPath(base, pi, out, size);
    } else if (!strncmp(pi, top, n) && pi[n] == '/') ok = JoinPath(drive, pi + n + 1, out, size);
    if (!ok || !Exists(out)) CopyStr(out, drive, size);
}

static const char notOnPi[] = "This folder has to be on the Pi's drive, because it is\n"
                              "the Pi that adds the artwork.\n\n"
                              "Copy your artwork to a drawer there, and choose that.";

static void BrowseOther(struct Widget *w)
{
    static char pick[PATH_SIZE], pi[PATH_SIZE], drive[36];
    if (!DriveName(drive, sizeof drive)) { Ask("_OK", badDrive); return; }
    if (!NameThere(drive)) {
        if (runState != 0) Ask("_OK", "The Pi's drive is not mounted on this Amiga.");
        else if (Ask("_Mount Pi|_Cancel", "The folder is chosen on the Pi's drive, which is not\n"
                                          "mounted on this Amiga yet.") == 1) StartMount(0);
        return;
    }
    PiToAmiga(T(w), pick, sizeof pick);
    if (!PickDrawer("Your own artwork, on the Pi's drive", pick, pi, sizeof pi)) return;
    CopyStr(pick, pi, sizeof pick);
    if (!AmigaToPi(pick, pi, sizeof pi)) { Ask("_OK", notOnPi); return; }
    if ((int)strlen(pi) > w->size || !IsSafeFieldText(pi)) {
        Ask("_OK", "The name of this folder can't go into retroplay.conf.\n"
                   "Use letters, digits, spaces and / . _ - + , : = @ % ~");
        return;
    }
    SetT(w, pi);
    OnChange(w);
}

/* Before saving: a name typed the Amiga's way, PI0:my_art. FALSE: it can't be. */
static BOOL OtherForPi(void)
{
    static char pi[PATH_SIZE];
    const char *t = T(strOther);
    if (t[0] == '/' || !strchr(t, ':')) return TRUE;
    if (AmigaToPi(t, pi, sizeof pi)) { SetT(strOther, pi); return TRUE; }
    Ask("_OK", notOnPi);
    return FALSE;
}

/* ================================================================== */
/* Does the drive the games go to take long names?                     */
/* A PFS3 drive cuts names off after 31 characters until it is told    */
/* otherwise, once, with PFS3's own command setfnsize. That counts one */
/* more than fits in a name: 107 is 106 characters.                    */
/* ================================================================== */
#define NAMES_MAX 107
enum { N_ASK, N_SET, N_PROVE };
static int namesStep = N_ASK, namesThen = 0;
static long namesNow = 0;                    /* what it answered; 0 not a number */
static BOOL namesNo = FALSE;                 /* not a PFS3 drive */
static char namesDrive[64], namesDone[64];   /* asked now; and settled, until this program ends */
static char kindDone[64];                    /* its filesystem does not suit the setting: leave it */

/* What setfnsize said */
static void NamesLine(const char *line)
{
    static const char is[] = "filename size is now ";
    const char *p = strstr(line, is);
    if (p && Digits(p + sizeof is - 1, &namesNow) && namesNow > 20) {
        limitIs = (int)namesNow - 1;                     /* a copy can go by that */
        CopyStr(limitDrive, namesDrive, sizeof limitDrive);
    }
    if (strstr(line, "not supported")) namesNo = TRUE;
}

/* The drive of "Copy into": all up to its colon. */
static BOOL DestDrive(char *out, int size)
{
    const char *d = T(strCopyDest), *c = strchr(d, ':'), *p;
    int n = c ? (int)(c - d) + 1 : 0;
    if (n < 2 || n >= size) return FALSE;
    for (p = d; p < c; p++) if (*p == '"' || *p == '*' || *p == '/') return FALSE;
    CopyStr(out, d, size);
    out[n] = 0;
    return TRUE;
}

static BOOL SameName(const char *a, const char *b)
{
    for (; *a && *b; a++, b++) {
        int x = *a, y = *b;
        if (x >= 'A' && x <= 'Z') x += 32;
        if (y >= 'A' && y <= 'Z') y += 32;
        if (x != y) return FALSE;
    }
    return *a == *b ? TRUE : FALSE;
}

static void NamesCmd(char *cmd, int size, BOOL set)
{
    BOOL q = strchr(namesDrive, ' ') ? TRUE : FALSE;
    CopyStr(cmd, q ? "setfnsize \"" : "setfnsize ", size);
    AppendStr(cmd, namesDrive, size);
    if (q) AppendStr(cmd, "\"", size);
    if (set) { AppendStr(cmd, " ", size); AppendNum(cmd, NAMES_MAX, size); }
}

static BOOL StartNames(int step)
{
    static char cmd[CMD_SIZE];
    namesStep = step;
    namesNow = 0;
    namesNo = FALSE;
    NamesCmd(cmd, sizeof cmd, step == N_SET ? TRUE : FALSE);
    return StartRun(cmd, RUN_NAMES, FALSE, NULL);
}

/* Is this about names for PFS? id: the button that was pressed, or 0 */
static BOOL NamesMatter(int id)
{
    BOOL pfs = (!cyFsSetting || V(cyFsSetting) == 0) ? TRUE : FALSE;
    if (id != ID_START) return pfs;
    if (!V(chkCopyAfter)) return FALSE;                  /* nothing goes to the Amiga */
    if (advanced) {
        long task = TB(V(rdTask));
        if (!(task & MASK_COPY)) return FALSE;
        if ((task & MASK_FS) && V(cyFs)) pfs = V(cyFs) == 1 ? TRUE : FALSE;
    }
    return pfs;
}

/* What kind of drive is it? Its mount data says, and the disk in it; nothing is
   asked of the drive. FFS comes in two kinds: the original one (DOS\0 to DOS\5,
   also as International and with a directory cache) keeps 30 characters of a
   name; the Long Name File System, LNFS (DOS\6 and DOS\7, from OS 3.1.4), 107. */
enum { FS_UNKNOWN, FS_PFS, FS_SFS, FS_FFS, FS_LNFS };
#define TYPE_DOS 0x444F53
static int KindOfType(ULONG t)
{
    switch (t >> 8) {
    case 0x534653: return FS_SFS;                        /* SFS */
    case TYPE_DOS:
        t &= 255;
        return t < 6 ? FS_FFS : t < 8 ? FS_LNFS : FS_UNKNOWN;
    case 0x504653: case 0x504453: case 0x414653:         /* PFS, PDS, AFS */
    case 0x6D7541: case 0x6D7550: return FS_PFS;         /* muAF, muPF */
    }
    return FS_UNKNOWN;
}

static ULONG fsType = 0;                     /* what FsKind() went by */
static char keepsLong[64] = "";              /* an FFS drive that says 30, and was seen to keep more */

static int FsKind(const char *drive)
{
    struct MsgPort *port = DeviceProc((STRPTR)drive);
    struct RootNode *root = (struct RootNode *)((struct DosLibrary *)DOSBase)->dl_Root;
    struct DeviceNode *d;
    ULONG mount = 0, disk = 0;
    fsType = 0;
    if (!port || !root) return FS_UNKNOWN;
    Forbid();
    d = (struct DeviceNode *)BADDR(((struct DosInfo *)BADDR(root->rn_Info))->di_DevInfo);
    for (; d; d = (struct DeviceNode *)BADDR(d->dn_Next)) {
        struct FileSysStartupMsg *m;
        ULONG *env;
        if (d->dn_Task != port) continue;
        if (d->dn_Type == DLT_VOLUME) { disk = (ULONG)((struct DeviceList *)d)->dl_DiskType; continue; }
        if (d->dn_Type != DLT_DEVICE || mount || (ULONG)d->dn_Startup < 256) continue;
        m = (struct FileSysStartupMsg *)BADDR(d->dn_Startup);
        if (!TypeOfMem(m)) continue;
        env = (ULONG *)BADDR(m->fssm_Environ);
        if (env && TypeOfMem(env) && env[0] >= DE_DOSTYPE && env[0] < 64) mount = env[DE_DOSTYPE];
    }
    Permit();
    /* FFS goes by how the disk was formatted, whatever the mount data says */
    if (mount >> 8 == TYPE_DOS && disk >> 8 == TYPE_DOS && (disk & 255)) mount = disk;
    fsType = mount;
    if (KindOfType(mount) == FS_FFS && SameName(drive, keepsLong)) return FS_LNFS;
    return KindOfType(mount);
}

/* The drive of "Copy into", and what it means for the setting "Amiga
   filesystem": beside that setting, and under "Copy into". */
static int destKind = FS_UNKNOWN;
static char destNote[90] = "", fsLabel[32] = "Amiga filesystem";
static const char *const kindName[] = { "", " (PFS)", " (SFS)", " (FFS)", " (LNFS)" };
#define LONG_ONES "PFS/SFS/FFS - Long Filenames"

static BOOL ShortNames(void) { return (cyFsSetting && V(cyFsSetting) == 1) ? TRUE : FALSE; }

/* " (DOS\3)" */
static void AddDosType(char *s, int size)
{
    if (fsType >> 8 != TYPE_DOS) return;
    AppendStr(s, " (DOS\\", size);
    AppendNum(s, (long)(fsType & 255), size);
    AppendStr(s, ")", size);
}

static void RefreshDest(void)
{
    static char drive[64];
    destKind = FS_UNKNOWN;
    if (!DestDrive(drive, sizeof drive)) CopyStr(destNote, "Which filesystem the drive has will be shown here.", sizeof destNote);
    else {
#define NOTE(s) AppendStr(destNote, s, sizeof destNote)
        CopyStr(destNote, drive, sizeof destNote);
        if (!NameThere(drive)) NOTE(" is not there.");
        else switch (destKind = FsKind(drive)) {
        case FS_PFS: NOTE(ShortNames() ? " is PFS. On Set-up, choose Long Filenames." : " is PFS. A copy first checks that it allows long names."); break;
        case FS_SFS: NOTE(ShortNames() ? " is SFS. On Set-up, choose Long Filenames." : " is SFS. Long names are fine: nothing to do."); break;
        case FS_LNFS:
            NOTE(" is long-name FFS");
            AddDosType(destNote, sizeof destNote);
            NOTE(ShortNames() ? ". Set-up: Long Filenames." : ": nothing to do.");
            break;
        case FS_FFS:
            NOTE(" is original FFS");
            AddDosType(destNote, sizeof destNote);
            NOTE(ShortNames() ? ": the setting fits." : ". Set-up: Original FFS.");
            break;
        default: NOTE(" has a filesystem this program doesn't know."); break;
        }
    }
    CopyStr(fsLabel, "Amiga filesystem", sizeof fsLabel);
    AppendStr(fsLabel, kindName[destKind], sizeof fsLabel);
    if (cyFsSetting) { cyFsSetting->label = fsLabel; Redraw(cyFsSetting); }
    Redraw(txDest);
}

/* The drive and the setting don't go together. FALSE: Cancel. */
static BOOL AskKind(int id, BOOL ffs)
{
    static char text[LINE_SIZE];
    long r;
#define SAY(s) AppendStr(text, s, sizeof text)
    CopyStr(text, namesDrive, sizeof text);
    if (ffs) {
        SAY(" has the original FFS");
        AddDosType(text, sizeof text);
        SAY(", which keeps\n30 characters of a name. \"Amiga filesystem\" is set to\n" LONG_ONES ".\n\n"
            "Set it to Original FFS? The next build then makes names\nthat fit.");
    } else {
        SAY(destKind == FS_PFS ? " is a PFS drive" : destKind == FS_SFS ? " is an SFS drive" : " has FFS with long filenames");
        AddDosType(text, sizeof text);
        SAY(", so\nit can have long names. \"Amiga filesystem\" is set to\nOriginal FFS, which cuts them to 30 characters.\n\n"
            "Set it to " LONG_ONES "? The next\nbuild then keeps the names whole.");
    }
    r = Ask(id ? (ffs ? "Original _FFS|_Go on|_Cancel" : "_Long Filenames|_Go on|_Cancel")
               : (ffs ? "Original _FFS|_Leave it" : "_Set to Long Filenames|_Leave it"), text);
    if (id && r == 0) { SetStatus("Cancelled. Nothing was changed."); return FALSE; }
    if (r == 1) {
        SetV(cyFsSetting, ffs ? 1 : 0);
        RefreshTaskPage();
        SetStatus("Changed. Press \"Save settings\" to keep it.");
    } else CopyStr(kindDone, namesDrive, sizeof kindDone);
    RefreshDest();
    return TRUE;
}

/* Before saying that a drive keeps only 30 characters: does it? What it was
   formatted as is not always to be seen, and the disks an emulator makes of a
   folder say DOS\1 but have no such limit. */
static void MakeSure(void)
{
    if (destKind != FS_FFS || SameName(namesDrive, kindDone)) return;
    if (TryLongName(Exists(T(strCopyDest)) ? T(strCopyDest) : namesDrive) < 100) return;
    CopyStr(keepsLong, namesDrive, sizeof keepsLong);
    RefreshDest();
}

/* Before games are copied, and when the filesystem or the drawer for them is
   chosen. FALSE: it is being asked first, and id follows by itself. */
static BOOL NamesReady(int id)
{
    BOOL ffs;
    if (runState != 0 || !DestDrive(namesDrive, sizeof namesDrive) || !NameThere(namesDrive)) return TRUE;
    if (id == ID_START && (!V(chkCopyAfter) || (advanced && !(TB(V(rdTask)) & MASK_COPY)))) return TRUE;
    RefreshDest();
    if (!ShortNames()) MakeSure();
    ffs = destKind == FS_FFS ? TRUE : FALSE;
    if (destKind != FS_UNKNOWN && cyFsSetting && ffs != ShortNames() && !SameName(namesDrive, kindDone)
        && !(id == ID_START && advanced && (TB(V(rdTask)) & MASK_FS) && V(cyFs))          /* set for this run */
        && !AskKind(id, ffs)) return FALSE;
    if (!id && destKind != FS_UNKNOWN && destKind != FS_PFS && !AnySettingChanged()) SetStatus(destNote);
    /* setfnsize: for PFS, or when it is not known what the drive has */
    if (destKind != FS_PFS && destKind != FS_UNKNOWN) return TRUE;
    if (!v36 || SameName(namesDrive, namesDone) || !NamesMatter(id)) return TRUE;
    namesThen = id;
    return StartNames(N_ASK) ? FALSE : TRUE;
}

/* The button on the Tools page: always asks */
static void CheckNames(void)
{
    if (!DestDrive(namesDrive, sizeof namesDrive)) {
        Ask("_OK", "Choose the drawer for the games first, beside\n\"Copy into\" on the Copy page.");
        return;
    }
    if (!NameThere(namesDrive)) { Ask("_OK", "The drive in \"Copy into\" is not there."); return; }
    RefreshDest();
    if (destKind == FS_FFS) { kindDone[0] = 0; MakeSure(); }
    switch (destKind) {
    case FS_SFS:
        Ask("_OK", "This is an SFS drive. It takes long names as it is, so\nthere is nothing to do. (setfnsize is only for PFS.)");
        return;
    case FS_LNFS:
        Ask("_OK", "This drive has FFS with long filenames (LNFS). It takes\nlong names as it is, so there is nothing to do.\n(setfnsize is only for PFS.)");
        return;
    case FS_FFS:
        if (ShortNames()) Ask("_OK", "This drive has the original FFS: it keeps 30 characters\nof a name. \"Amiga filesystem\" is set to Original FFS, so\nthe names will fit.");
        else AskKind(0, TRUE);
        return;
    }
    if (!v36) { Ask("_OK", "The command for this, setfnsize, needs Kickstart 2.04\nor newer."); return; }
    namesThen = 0;
    if (page != P_OUT) GoPage(P_OUT);
    StartNames(N_ASK);
}

/* The end of it: a line about the drive, and on with what was waiting. */
static void NamesSettled(const char *what)
{
    static char text[LINE_SIZE];
    int then = namesThen;
    CopyStr(text, namesDrive, sizeof text);
    AppendStr(text, what, sizeof text);
    AddLog(text);
    SetStatus(text);
    CopyStr(namesDone, namesDrive, sizeof namesDone);
    namesThen = 0;
    if (then) GoOn(then);
}

/* A step has ended. late: it did not, in time. */
static void NamesNext(BOOL late)
{
    static char text[LINE_SIZE], cmd[CMD_SIZE];
    long r;
    if (stopAt) { namesThen = 0; AddLog("Stopped."); SetStatus("Stopped."); return; }
    /* The Shell says "Unknown command" in the Amiga's own language, so look too */
    if (sawNoCommand || (!late && namesStep == N_ASK && !namesNow && !namesNo && !Exists("C:setfnsize"))) {
        CopyStr(text, "There is no setfnsize command on this Amiga, so this drive\nwas not checked: ", sizeof text);
        AppendStr(text, namesDrive, sizeof text);
        AppendStr(text, "\n\n"
                        "WARNING: if its filename size has not been set to 107,\n"
                        "copying games with long names could corrupt the drive.\n\n"
                        "You can download setfnsize from www.aminet.net:\n"
                        "  https://aminet.net/disk/misc/PFS3_53.lha\n\n"
                        "Copy ONLY setfnsize from it to C: - the other tools may\n"
                        "be out of date, and cause problems of their own. This\n"
                        "window can then check the drive, and set it for you.", sizeof text);
        AddLog("There is no setfnsize command on this Amiga. It can be downloaded from Aminet:");
        AddLog("  https://aminet.net/disk/misc/PFS3_53.lha");
        AddLog("Copy only setfnsize from it to C: and then press \"Check name length\" (Tools).");
        r = Ask(namesThen ? "_Go on anyway|_Cancel" : "_OK", text);
        if (namesThen && r == 1) { NamesSettled(": name length not checked, there is no setfnsize."); return; }
        namesThen = 0;                                   /* not settled: warn again before a copy */
        SetStatus("Name length not checked: there is no setfnsize command.");
        return;
    }
    if (namesStep == N_SET && !namesNo && !late) {                /* now ask it again, to be sure */
        if (StartNames(N_PROVE)) return;
    }
    if (namesNow >= NAMES_MAX) {
        NamesSettled(namesStep == N_ASK ? " takes long names, up to 106 characters." : " now takes long names, up to 106 characters.");
        return;
    }
    CopyStr(text, namesDrive, sizeof text);
    if (namesStep == N_ASK && namesNow > 1) {
        AppendStr(text, "\ncuts names off after ", sizeof text);
        AppendNum(text, namesNow - 1, sizeof text);
        AppendStr(text, " characters. Copying games with\nlonger ones could corrupt the drive, or leave games that\ndon't start.\n\nMake it 106, with this command?\n\n   ", sizeof text);
        NamesCmd(cmd, sizeof cmd, TRUE);
        AppendStr(text, cmd, sizeof text);
        AppendStr(text, "\n\nIt changes none of your files. PFS3 has no way to make it\nless again.", sizeof text);
        r = Ask(namesThen ? "_Allow long names|_Go on without|_Cancel" : "_Allow long names|_Leave it", text);
        if (r == 1) {
            if (StartNames(N_SET)) return;
            NamesSettled(": setfnsize could not be started.");
        } else if (r == 2) NamesSettled(" was left as it is: longer names will be cut off.");
        else { namesThen = 0; SetStatus("Cancelled. Nothing was changed."); }
        return;
    }
    if (namesNo) AppendStr(text, "\nis not a PFS drive, so setfnsize can't be used on it.\n\n"
                                 "SFS, and FFS with long filenames: nothing to do.\n"
                                 "Original FFS: it cuts names off after 30 characters. Set\n"
                                 "\"Amiga filesystem\" on the Set-up page to Original FFS,\n"
                                 "and build again.", sizeof text);
    else if (namesStep != N_ASK) AppendStr(text, " still does not take long names.\nWhat setfnsize said is on the Output page.", sizeof text);
    else AppendStr(text, late ? ": setfnsize did not answer.\n" : ": setfnsize did not say how long names may be.\nWhat it said is on the Output page.\n", sizeof text);
    if (!namesNo) AppendStr(text, "\nIf its filename size is not 107, copying games with long\nnames could corrupt the drive.", sizeof text);
    r = Ask(namesThen ? "_Go on|_Cancel" : "_OK", text);
    if (namesThen && r != 1) { namesThen = 0; SetStatus("Cancelled. Nothing was changed."); return; }
    NamesSettled(namesNo ? " is not a PFS drive: nothing was changed."
                 : namesStep == N_ASK ? ": name length not known." : " still does not take long names.");
}
/* ================================================================== */
/* whdsync itself: put on the Pi when it isn't there, and kept up to   */
/* date, the scripts there and this program here. All of it comes from */
/* the repository on GitHub.                                           */
/* ================================================================== */
#define SUITE_URL "https://codeload.github.com/craziazkowboi/whdsync/tar.gz/main"
enum { S_LOOK, S_GET, S_WGET, S_TIDY, S_NEW };
static int suiteStep = S_LOOK, suiteThen = 0;
static BOOL suiteQuiet = FALSE;              /* looked by itself: only say what matters */
static BOOL suiteOk = FALSE;                 /* it said "@@ok" */
static BOOL suiteMade = FALSE;               /* put there already, since this program started */
static BOOL askedPath = FALSE;
static char otherOf[PATH_SIZE], otherDone[PATH_SIZE];  /* see NoSuite() */
static char before[LINE_SIZE];               /* what the status line said before looking */
static char relPi[16], relNew[16];           /* the versions on the Pi, and on GitHub */
static char ownPath[PATH_SIZE + 40];         /* this program, for the Shell */

/* Is version a newer than b? "0.9.10" is newer than "0.9.9". */
static BOOL Newer(const char *a, const char *b)
{
    long x, y;
    while (*a || *b) {
        for (x = 0; *a >= '0' && *a <= '9'; a++) x = x * 10 + (*a - '0');
        for (y = 0; *b >= '0' && *b <= '9'; b++) y = y * 10 + (*b - '0');
        if (x != y) return x > y ? TRUE : FALSE;
        if (*a) a++;
        if (*b) b++;
    }
    return FALSE;
}

static BOOL IsVersion(const char *s)
{
    int n = 0;
    for (; *s; s++, n++) if (!((*s >= '0' && *s <= '9') || (*s == '.' && n))) return FALSE;
    return n > 0 && n < 13 ? TRUE : FALSE;
}

static BOOL SuiteHush(void)  { return (suiteQuiet && suiteStep == S_LOOK) ? TRUE : FALSE; }
static BOOL SuiteHurry(void) { return (suiteStep == S_LOOK || suiteStep == S_TIDY) ? TRUE : FALSE; }
static const char *SuiteDoing(void)
{
    return suiteStep == S_LOOK ? "Looking for a new version of whdsync" : suiteStep == S_NEW ? "Installing the new version"
         : "Putting whdsync on the Pi";
}

/* What the Pi says for this window alone. TRUE: not for the Output page. */
static BOOL SuiteLine(char *line)
{
    static const char is[] = "@@whdsync-release=";
    char *p;
    if (!strcmp(line, "@@ok")) { suiteOk = TRUE; return TRUE; }
    if (!strncmp(line, is, sizeof is - 1)) {
        p = strchr(line += sizeof is - 1, ',');
        if (p) {
            *p++ = 0;
            if (IsVersion(line)) CopyStr(relPi, line, sizeof relPi);
            if (IsVersion(p)) CopyStr(relNew, p, sizeof relNew);
        }
        return TRUE;
    }
    return SuiteHush();
}

/* The scripts folder as this Amiga sees it. FALSE: it isn't on the Pi's drive. */
static BOOL ScriptsHere(char *out, int size)
{
    static char pi[PATH_SIZE], drive[36];
    const char *top = PiTop();
    int n = (int)strlen(top);
    if (ScriptsPath(pi, sizeof pi) || !DriveName(drive, sizeof drive) || !NameThere(drive)) return FALSE;
    while (n > 0 && top[n - 1] == '/') n--;
    if (strncmp(pi, top, n)) return FALSE;
    if (!pi[n]) return CopyStr(out, drive, size);
    return pi[n] == '/' ? JoinPath(drive, pi + n + 1, out, size) : FALSE;
}

/* From here on the settings and the build folder are those of dir */
static void UseFolder(char *dir)
{
    static char own[PATH_SIZE];
    CutScripts(dir);
    BaseFolder(own, sizeof own);
    if (strcmp(own, dir) && !HasScripts(own)) {
        SetT(strBase, dir);
        AddLog2("The whdsync folder, from here, is ", dir);
    }
    CheckBase();
    if (!confFound && !AnySettingChanged()) ReloadConf();
    RefreshTaskPage();
}

/* ------------------------------------------------- looking for a newer one */
static BOOL StartSuite(int step, const char *cmd)
{
    suiteStep = step;
    suiteOk = FALSE;
    if (step != S_LOOK) { suiteQuiet = FALSE; if (page != P_OUT) GoPage(P_OUT); }
    return StartRun(cmd, RUN_SUITE, FALSE, NULL);
}

static void LookForNew(BOOL quietly)
{
    static char cmd[CMD_SIZE], why[LINE_SIZE];
    if (!BuildInfo(cmd, sizeof cmd, "--check-update", why, sizeof why)) {
        if (!quietly) Ask("_OK", why);
        return;
    }
    lookDue = FALSE;
    looked = TRUE;
    suiteQuiet = quietly;
    CopyStr(before, statusText, sizeof before);
    suiteThen = 0;
    relPi[0] = relNew[0] = 0;
    if (!quietly && page != P_OUT) GoPage(P_OUT);
    StartSuite(S_LOOK, cmd);
}

/* Once after the start, when the Pi's drive is there: at most once a day (an
   Amiga without a clock is always in 1978: there, at every start), but always
   when the scripts are not to be seen. */
static void FirstLook(void)
{
    static char dir[PATH_SIZE], drive[36];
    struct DateStamp now;
    if (!DriveName(drive, sizeof drive) || !NameThere(drive) || piDeaf) return;
    lookDue = FALSE;
    if (!T(strPiCmd)[0]) return;
    DateStamp(&now);
    if (ScriptsHere(dir, sizeof dir) && HasScripts(dir)
        && (V(cyUpdates) == 2 || (prefLooked == now.ds_Days && now.ds_Days > 16000))) return;
    prefLooked = now.ds_Days;
    LookForNew(TRUE);
}

/* ------------------------------------------------------ this program itself */
/* The version in the file VERSION of a whdsync folder */
static BOOL FolderVersion(const char *dir, char *out, int size)
{
    static char path[PATH_SIZE], line[LINE_SIZE];
    int n;
    out[0] = 0;
    if (!JoinPath(dir, "VERSION", path, sizeof path) || !Exists(path) || !OpenLines(path)) return FALSE;
    if (GetLine(line, sizeof line)) {
        for (n = 0; line[n] > ' '; n++) ;
        line[n] = 0;
        if (IsVersion(line)) CopyStr(out, line, size);
    }
    CloseLines();
    return out[0] ? TRUE : FALSE;
}

/* Is this file a program of this kind, whole, and of that version? Every
   program begins with 00 00 03 F3; "$VER:" says what it is. to: also copy it. */
static BOOL TakeProgram(const char *from, const char *ver, const char *to)
{
    static char want[60];
    UBYTE *buf = (UBYTE *)AllocMem(8192, MEMF_PUBLIC);
    BPTR in = Open((STRPTR)from, MODE_OLDFILE), out = 0;
    LONG n, i, at = 0, total = 0;
    BOOL ok, found = FALSE;
    CopyStr(want, "VER: " N_PROGRAM " ", sizeof want);
    AppendStr(want, ver, sizeof want);
    AppendStr(want, " ", sizeof want);
    if (to && buf && in) out = Open((STRPTR)to, MODE_NEWFILE);
    ok = (buf && in && (!to || out)) ? TRUE : FALSE;
    while (ok && (n = Read(in, buf, 8192)) != 0) {
        if (n < 0 || (total == 0 && (n < 4 || buf[0] || buf[1] || buf[2] != 3 || buf[3] != 0xF3))) { ok = FALSE; break; }
        for (i = 0; i < n && !found; i++) {
            if (buf[i] == (UBYTE)want[at]) at++;
            else at = buf[i] == (UBYTE)want[0] ? 1 : 0;
            if (!want[at]) found = TRUE;
        }
        if (out && Write(out, buf, n) != n) ok = FALSE;
        total += n;
    }
    if (in) Close(in);
    if (out && !CloseOK(out)) ok = FALSE;
    if (buf) FreeMem(buf, 8192);
    if (!found || total < 50000) ok = FALSE;
    if (!ok && to && out) DeleteFile((STRPTR)to);
    return ok;
}

/* "Work:Tools/A314RetroplayGUI", for starting it again */
static BOOL WhereAmI(void)
{
    static char way[PATH_SIZE];
    const UBYTE *b;
    BPTR lock = Lock((STRPTR)fProgram, ACCESS_READ);
    int i;
    ownPath[0] = 0;
    if (!lock) return FALSE;
    if (!((struct FileLock *)BADDR(lock))->fl_Volume) { UnLock(lock); return FALSE; }
    b = (const UBYTE *)BADDR(((struct DeviceList *)BADDR(((struct FileLock *)BADDR(lock))->fl_Volume))->dl_Name);
    for (i = 0; i < b[0] && i < 36; i++) ownPath[i] = (char)b[i + 1];
    ownPath[i] = 0;
    AppendStr(ownPath, ":", sizeof ownPath);
    if (!WayDown(lock, way, sizeof way) || !AppendStr(ownPath, way, sizeof ownPath)
        || strchr(ownPath, '"') || strchr(ownPath, '*')) ownPath[0] = 0;
    return ownPath[0] ? TRUE : FALSE;
}

/* The scripts may be newer than this program: then the one that came with
   them takes its place. FALSE: nothing to do. */
static BOOL NewProgram(BOOL ask)
{
    static char dir[PATH_SIZE], from[PATH_SIZE], ver[16], fresh[48], text[LINE_SIZE];
    BOOL placed = FALSE;
    if (!ScriptsHere(dir, sizeof dir)) BaseFolder(dir, sizeof dir);
    if (!FolderVersion(dir, ver, sizeof ver) && (!CutScripts(dir) || !FolderVersion(dir, ver, sizeof ver))) return FALSE;
    if (!Newer(ver, APP_RELEASE)) return FALSE;
    if (!JoinPath(dir, N_PROGRAM, from, sizeof from) || !Exists(from) || !TakeProgram(from, ver, NULL)) {
        AddLog2("The Pi has whdsync ", ver);
        AddLog("but no usable " N_PROGRAM " beside it. Copy that from the release yourself.");
        return FALSE;
    }
    if (ask) {
        CopyStr(text, "The scripts on the Pi are version ", sizeof text);
        AppendStr(text, ver, sizeof text);
        AppendStr(text, ",\nthis program on the Amiga is " APP_RELEASE ".\n\nReplace it with the new one, which is on the Pi's drive?", sizeof text);
        if (Ask("_Replace it|_Not now", text) != 1) return FALSE;
    }
    WhereAmI();
    if (!Exists(fProgram)) AddLog(N_PROGRAM " has another name here, so copy the new one yourself, from");
    else if (TakeProgram(fProgram, ver, NULL)) placed = TRUE;         /* it is the one on the Pi */
    else {
        CopyStr(fresh, fProgram, sizeof fresh);
        AppendStr(fresh, ".new", sizeof fresh);
        if (!TakeProgram(from, ver, fresh)) AddLog("The new " N_PROGRAM " could not be written. Copy it yourself, from");
        else if (!DeleteFile((STRPTR)fProgram) || !Rename((STRPTR)fresh, (STRPTR)fProgram)) {
            AddLog("The old " N_PROGRAM " could not be replaced. The new one is beside it,");
            AddLog("with .new behind its name, and also here:");
        } else placed = TRUE;
    }
    if (!placed) { AddLog2("  ", from); SetStatus("This program was not replaced. The Output page says why."); return TRUE; }
    AddLog2("This program is replaced by version ", ver);
    SetStatus("Installed. The new version of this window comes with the next start.");
    if (ownPath[0] && (!ask || Ask("_Start it now|_Later", "The new version of this window is installed.\n\n"
                                                           "Close this one, and start the new one?") == 1)) {
        restartNow = wantQuit = TRUE;
    }
    return TRUE;
}

/* After the window has gone and everything has been given back */
static void StartAgain(void)
{
    static char cmd[PATH_SIZE + 80];
    BPTR in, out;
    if (!restartNow || !ownPath[0]) return;
    CopyStr(cmd, "Run <NIL: >NIL: \"", sizeof cmd);
    AppendStr(cmd, ownPath, sizeof cmd);
    AppendStr(cmd, "\"", sizeof cmd);
    in = Open((STRPTR)"NIL:", MODE_OLDFILE);
    out = Open((STRPTR)"NIL:", MODE_OLDFILE);
    if (v36) {
        struct TagItem tags[3];
        tags[0].ti_Tag = SYS_Input;  tags[0].ti_Data = (ULONG)in;
        tags[1].ti_Tag = SYS_Output; tags[1].ti_Data = (ULONG)out;
        tags[2].ti_Tag = TAG_DONE;   tags[2].ti_Data = 0;
        SystemTagList((STRPTR)cmd, tags);
    } else Execute((STRPTR)cmd, in, out);
    if (in) Close(in);
    if (out) Close(out);
}

/* --------------------------------------------- putting it on the Pi */
/* One command for the Pi's bash. It has no $ and no asterisk in it, which mean
   something to the Amiga's Shell, and stays under 255 characters, which is
   all the pi command can hand on in one piece; and all a 1.3 command line
   has room for. What is made belongs to whoever has the folder around it. */
static BOOL GetCommand(char *cmd, int size, BOOL wget)
{
    static char dir[PATH_SIZE], text[CMD_SIZE];
    int n, most = v36 ? 255 : 240;
    if (ScriptsPath(dir, sizeof dir) || !IsSafeFieldText(dir) || strchr(dir, ' ') || !IsSafeFieldText(T(strPiCmd))) return FALSE;
    n = (int)strlen(dir);
    if (n > 1 && dir[n - 1] == '/') dir[n - 1] = 0;
    CopyStr(text, "mkdir -p ", sizeof text);
    AppendStr(text, dir, sizeof text);
    AppendStr(text, "/.n&&cd ", sizeof text);
    AppendStr(text, dir, sizeof text);
    AppendStr(text, wget ? "&&wget -qO- " : "&&curl -fsSL ", sizeof text);
    AppendStr(text, SUITE_URL "|tar xzC .n --strip=1&&cp -a .n/. .&&rm -r .n&&echo @@ok", sizeof text);
    if (strlen(text) + 28 <= (ULONG)most) AppendStr(text, CutScripts(dir) ? "&&chown -R --ref=../.. .." : "&&chown -R --ref=.. .", sizeof text);
    if (strlen(text) > (ULONG)most) return FALSE;
    CopyStr(cmd, T(strPiCmd), size);
    AppendStr(cmd, " bash -c \"", size);
    AppendStr(cmd, text, size);
    return AppendStr(cmd, "\"", size);
}

/* A folder at the top of the Pi's drive that has the scripts in it */
static BOOL FindScripts(char *name, int size)
{
    static char drive[36], dir[PATH_SIZE];
    struct FileInfoBlock *fib;
    BPTR lock;
    BOOL found = FALSE;
    if (!DriveName(drive, sizeof drive) || !NameThere(drive)) return FALSE;
    fib = NewFib();
    lock = Lock((STRPTR)drive, ACCESS_READ);
    if (fib && lock && Examine(lock, fib))
        while (!found && ExNext(lock, fib)) {
            if (fib->fib_DirEntryType <= 0 || fib->fib_FileName[0] == '.') continue;
            if (!JoinPath(drive, (const char *)fib->fib_FileName, dir, sizeof dir) || !HasScripts(dir)) continue;
            found = CopyStr(name, (const char *)fib->fib_FileName, size - 9);
        }
    if (lock) UnLock(lock);
    FreeFib(fib);
    if (found && JoinPath(drive, name, dir, sizeof dir) && AppendStr(dir, "/scripts/start.sh", sizeof dir) && Exists(dir))
        AppendStr(name, "/scripts", size);
    return found;
}

/* The Pi says there is no whdsync in the folder on the Set-up page. then: the
   button that was pressed, to go on with afterwards. */
static void NoSuite(int then)
{
    static char cmd[CMD_SIZE], dir[PATH_SIZE], name[PATH_SIZE], text[LINE_SIZE], drive[36];
    const char *sub = T(strPiScripts), *why = ScriptsPath(dir, sizeof dir);
    BOOL here = (DriveName(drive, sizeof drive) && NameThere(drive)) ? TRUE : FALSE;
    int n;
    if (why) { Ask("_OK", why); return; }
    /* Up to 0.9.9 the scripts were mostly in the whdsync folder itself: look one
       folder up, or down in "scripts", before anything else */
    if (otherOf[0]) {                                    /* not there either */
        SetT(strPiScripts, otherOf);
        otherOf[0] = 0;
        ScriptsPath(dir, sizeof dir);
    } else if (strcmp(otherDone, dir)) {
        CopyStr(otherDone, dir, sizeof otherDone);
        CopyStr(name, sub, sizeof name);
        if ((CutScripts(name) && name[0]) || AppendStr(name, "/scripts", sizeof name)) {
            CopyStr(otherOf, sub, sizeof otherOf);
            SetT(strPiScripts, name);
            GoOn(then);
            return;
        }
    }
    if (suiteMade) {
        AddLog2("whdsync was put on the Pi, but it is not in ", dir);
        SetStatus("The scripts are not where the Set-up page says.");
        return;
    }
    /* Which folder of the Pi is its drive here? "Mount Pi" asks that */
    if (here && !mountPath[0] && !askedPath) { askedPath = TRUE; StartMount(then); return; }
    if (here && mountPath[0] && sub[0] != '/' && T(strPiHome)[0] == '/') {
        n = (int)strlen(mountPath);
        if (n > 1 && (strncmp(T(strPiHome), mountPath, n) || (T(strPiHome)[n] && T(strPiHome)[n] != '/'))
            && IsSafeFieldText(mountPath)) {
            SetT(strPiHome, mountPath);
            AddLog2("Pi folder is now that of the drive: ", mountPath);
            GoOn(then);
            return;
        }
    }
    if (here && FindScripts(name, sizeof name)) {
        CopyStr(text, "On the Pi there is no whdsync in\n   ", sizeof text);
        AppendStr(text, dir, sizeof text);
        AppendStr(text, "\nbut there is one on its drive, in\n   ", sizeof text);
        AppendStr(text, name, sizeof text);
        AppendStr(text, "\n\nUse that one?", sizeof text);
        n = (int)Ask("_Use that one|_Make a new one|_Cancel", text);
        if (n == 1) {
            CopyStr(text, PiTop(), sizeof text);
            if (strcmp(text, T(strPiHome))) { JoinPath(text, name, dir, sizeof dir); SetT(strPiScripts, dir); }
            else SetT(strPiScripts, name);
            if (JoinPath(drive, name, dir, sizeof dir)) UseFolder(dir);
            GoOn(then);
            return;
        }
        if (n != 2) { SetStatus("Cancelled. Set \"Scripts folder\" on the Set-up page."); return; }
    } else if (!here) {
        CopyStr(text, "On the Pi there is no whdsync in\n   ", sizeof text);
        AppendStr(text, dir, sizeof text);
        AppendStr(text, "\n\nDownload it from GitHub, and put it there?", sizeof text);
        if (Ask("_Put it there|_Cancel", text) != 1) { SetStatus("Cancelled. Set \"Scripts folder\" on the Set-up page."); return; }
    }
    if (!GetCommand(cmd, sizeof cmd, FALSE)) {
        Ask("_OK", "whdsync can't be put on the Pi by this window: the scripts\n"
                   "folder on the Set-up page is too long, or has a space in it.");
        return;
    }
    suiteThen = then;
    AddLog(RULE);
    AddLog2("There is no whdsync on the Pi yet. It is downloaded from GitHub, into ", dir);
    StartSuite(S_GET, cmd);
}

/* A script has been started in the scripts folder: it is the right one */
static void SuiteFound(void) { otherOf[0] = 0; }

/* It is there now */
static void SuiteIsThere(void)
{
    static char dir[PATH_SIZE];
    int then = suiteThen;
    suiteThen = 0;
    suiteMade = TRUE;
    if (ScriptsHere(dir, sizeof dir)) UseFolder(dir);
    if (!ScriptsPath(dir, sizeof dir)) AddLog2("whdsync is on the Pi now, in ", dir);
    if (NewProgram(TRUE) && restartNow) return;
    if (then && then != ID_RELEASE) { GoOn(then); return; }
    GoPage(P_SETUP);
    SetStatus("whdsync is on the Pi now. Choose the filesystem, then \"Save settings\".");
}

/* A newer one, or scripts from before they could say their version */
static void OfferNew(void)
{
    static char cmd[CMD_SIZE], text[LINE_SIZE], why[LINE_SIZE];
    BOOL old = relPi[0] ? FALSE : TRUE;
    if (V(cyUpdates) != 1) {
        CopyStr(text, old ? "The scripts on the Pi are older than this program." : "There is a new version of whdsync: ", sizeof text);
        AppendStr(text, relNew, sizeof text);
        if (!old) { AppendStr(text, "\nThe Pi has ", sizeof text); AppendStr(text, relPi, sizeof text); }
        AppendStr(text, "\n\nDownload it from GitHub and install it, on the Pi and here?\n"
                        "Your settings, downloads and games stay as they are.", sizeof text);
        if (Ask("_Install it|_Not now", text) != 1) { SetStatus("Not installed. Tools, \"Look for a new version\", asks again."); return; }
    }
    if (old) {
        if (GetCommand(cmd, sizeof cmd, FALSE)) StartSuite(S_GET, cmd);
        else SetStatus("The path of the scripts folder is too long for that.");
    } else if (BuildInfo(cmd, sizeof cmd, "--update-suite", why, sizeof why)) StartSuite(S_NEW, cmd);
}

/* A step has ended */
static void SuiteNext(BOOL late, long rc)
{
    static char cmd[CMD_SIZE], why[LINE_SIZE], text[LINE_SIZE];
    if (stopAt) { suiteThen = 0; SetStatus("Stopped."); return; }
    if (sawNoCommand || sawNoService) {
        suiteThen = 0;
        if (!suiteQuiet) AddLog(sawNoCommand ? "The Amiga could not run the Pi command: see the Set-up page." : "The A314 did not answer. Is the Pi running?");
        SetStatus(sawNoCommand ? "The Pi command on the Set-up page did not work." : "The Pi does not answer yet.");
        return;
    }
    switch (suiteStep) {
    case S_LOOK:
        if (sawNoRunner) { NoSuite(suiteThen ? suiteThen : ID_RELEASE); return; }
        if (late || (rc < 0 && !relPi[0])) { SetStatus(suiteQuiet ? before : "It could not be found out. The Output page may say why."); return; }
        if (!relPi[0] || (relNew[0] && Newer(relNew, relPi))) { OfferNew(); return; }
        if (NewProgram(V(cyUpdates) != 1 ? TRUE : FALSE)) return;
        if (suiteQuiet) { SetStatus(before); return; }
        if (!relNew[0]) { SetStatus("GitHub could not be reached. The Output page may say more."); return; }
        CopyStr(text, "whdsync ", sizeof text);
        AppendStr(text, relPi, sizeof text);
        AppendStr(text, " is the newest version.", sizeof text);
        SetStatus(text);
        return;
    case S_GET:
        if (!suiteOk && GetCommand(cmd, sizeof cmd, TRUE)) {      /* a Pi without curl has wget */
            StartSuite(S_WGET, cmd);
            return;
        }
        /* fall through */
    case S_WGET:
        if (!suiteOk) {
            suiteThen = 0;
            AddLog("whdsync could not be put on the Pi. Does the Pi reach the internet, and may it");
            AddLog("write in that folder? The lines above are what it said.");
            SetStatus("whdsync could not be put on the Pi. The Output page says why.");
            return;
        }
        if (BuildInfo(cmd, sizeof cmd, "--tidy-install", why, sizeof why) && StartSuite(S_TIDY, cmd)) return;
        /* fall through */
    case S_TIDY:                             /* (an older version doesn't know how: never mind) */
        SuiteIsThere();
        return;
    case S_NEW:
        if (rc != 0 && rc != 2) { SetStatus("The new version was not installed. The Output page says why."); return; }
        if (NewProgram(FALSE)) {
            if (V(cyUpdates) != 1 && restartNow) {
                restartNow = wantQuit = FALSE;
                if (Ask("_Start it now|_Later", "The new version is installed, on the Pi and here.\n\n"
                                                "Close this window, and start the new one?") == 1) restartNow = wantQuit = TRUE;
            }
        } else SetStatus("The new version is installed on the Pi.");
        return;
    }
}

/* ================================================================== */
/* What is in the window                                               */
/* ================================================================== */
static const char *const helpText[] = {
    "\1Getting started",
    "1. Set-up page: check the lines about the Pi, press",
    "   \"Mount Pi\", then \"Check set-up\".",
    "2. Press \"Check server\" to see if downloads will work.",
    "3. Build page: choose a collection and press Start.",
    "The first build downloads everything and takes many hours.",
    "After that a run takes minutes.",
    "",
    "\1Finding out what something does",
    "Rest the pointer on it for a moment. A note appears.",
    "",
    "\1Simple and advanced",
    "Tick \"Advanced\" at the bottom left for every task, option",
    "and setting. Untick it to go back. Nothing is lost.",
    "",
    "\1The buttons at the bottom",
    "Start         Does what the Build page (or the Task page,",
    "              in advanced) says.",
    "Hide          Out of the way; the work goes on.",
    "Stop          Stops the run on the Pi, or a copy. A run",
    "              finishes tidily first; press Stop again to",
    "              cut it off. Five seconds later the buttons",
    "              are back, whatever the Pi does.",
    "Copy now      Copies games to this Amiga without a build.",
    "Status        How the last run went, and what is there.",
    "Check server  Can the download server be reached, does it",
    "              let us in, and if not, why not, and what to",
    "              do about it.",
    "              The answer is on the Server page.",
    "Save settings Writes your changes to retroplay.conf.",
    "",
    "\1What the server's answers mean",
    "working       Downloads will work.",
    "banned        Too many connections from your address.",
    "              Wait; asking again makes the ban longer.",
    "busy          Another download from your address is open.",
    "              The server allows one at a time.",
    "full          All the places for visitors are taken. That",
    "              is not your doing. Try again later.",
    "no answer     The server, your router or the Pi's network",
    "              is down.",
    "",
    "\1Using the Amiga while it works",
    "Hide, or \"Run in the background\" in the menu: whdsync",
    "becomes an icon on the Workbench, and a run or a copy goes",
    "on. Double-click the icon to have the window back. If",
    "there is something to ask, it comes back by itself. (On",
    "1.3 it is a small window with the progress; click in it.)",
    "",
    "\1The menu",
    "Hold the right mouse button and look at the top of the",
    "screen.",
    "whdsync       Stop, run in the background, clear the",
    "              output, Help, Quit.",
    "Window        A window you can resize; the whole Workbench",
    "              screen; or a screen of its own, for which",
    "              you choose the resolution. It is remembered.",
    "              Small window: only the output, the progress",
    "              and Stop. Making the window small yourself",
    "              does the same.",
    "",
    "\1The Output page",
    "\"Clear at each start\": Start and Copy now empty it first.",
    "Untick that to keep what earlier runs said.",
    "",
    "\1Settings",
    "The advanced pages Collections, Artwork, Downloads, Server",
    "and System hold the settings in retroplay.conf. Only the",
    "lines you change are changed; the previous file is kept as",
    "retroplay.conf.bak. The page \"This run\" changes nothing in",
    "the file: it is for one run only.",
    "",
    "\1Copying to this Amiga",
    "Choose the drawer once, at \"Copy into\". WHDLoad/,",
    "HD_Loaders/ and JST/ are made inside it. A file is only",
    "copied when this Amiga has no copy, or an older one.",
    "Full copy: every game. Update: only the games and demos",
    "that are here already. Files their new version doesn't",
    "have go to the drawer whdsync_removed, or are deleted.",
    "Saved games stay: they are newer than the game's files,",
    "so the Amiga's clock has to be right.",
    "Folders to copy: untick what you don't want of WHDLoad/,",
    "such as Languages, AGA or CD32. Copies made before stay.",
    "Files the Pi keeps write-protected can't be opened by the",
    "A314. The Pi is asked to change that, and they follow by",
    "themselves. If anything, an icon too, can't be copied, a",
    "window says so at the end.",
    "WHDLoad and its drawers get icons, if they have none.",
    "A name too long for the drive is made shorter before the",
    "dot: .info and .lha stay.",
    "",
    "\1The filesystem of your games drive",
    "Set-up page, \"Amiga filesystem\":",
    "PFS/SFS/FFS - Long Filenames",
    "  Names up to 106 characters. For PFS, SFS, and FFS with",
    "  long filenames (LNFS, DOS\\6 and DOS\\7, from OS 3.1.4).",
    "Original FFS - 30 characters",
    "  For the FFS of old: DOS\\0 to DOS\\5, International and",
    "  Directory Cache too. Names are cut to 30 characters, so",
    "  that the games still work.",
    "It is used when a collection is built: press Start after",
    "changing it. In brackets behind it, and on the Copy page:",
    "what the drive in \"Copy into\" has. If the two don't go",
    "together, this window says so, and offers to change it.",
    "",
    "\1Long names on a PFS drive",
    "SFS and FFS with long filenames take long names as they",
    "are: nothing to do.",
    "Some games have file names of more than 31 characters. A",
    "PFS drive has to be told once to allow them, or copying",
    "them could corrupt it. This window checks that before it",
    "copies, and offers to do it. For that it needs setfnsize",
    "in C:. It is on Aminet (www.aminet.net), in",
    "disk/misc/PFS3_53.lha. Copy ONLY setfnsize from it: the",
    "other tools may be out of date.",
    "",
    "\1Artwork of your own",
    "Artwork page (advanced): choose a drawer on the Pi's drive",
    "with a drawer for each game, and an iGame.iff in each.",
    "First: your pictures are used wherever you have one.",
    "Last: only for games that no pack has a picture of.",
    "",
    "\1The tools",
    "Install what's",
    "missing               The Pi installs the tools it needs.",
    "                      A run does this by itself as well.",
    "What failed           Archives that would not unpack, and",
    "                      games without artwork.",
    "Try those again       Puts them back in the queue. Then",
    "                      press Start.",
    "Clear a stale lock    If a run says another is going on",
    "                      and there is none.",
    "Save this output      Writes the Output page to a file, to",
    "                      send when asking for help.",
    "",
    "\1whdsync on the Pi, and new versions",
    "When there is no whdsync in the scripts folder on the Pi,",
    "this window downloads it from GitHub and puts it there.",
    "Once a day it looks on GitHub for a newer version, and",
    "offers to install it: the scripts on the Pi, and this",
    "program. Settings, downloads and games are not touched.",
    "Set-up page, \"New versions\": ask first, install them by",
    "themselves, or don't look. Tools, \"Look for a new",
    "version\", looks now.",
    "",
    "\1The Pi's drive",
    "The settings and the finished games are on the Pi's drive,",
    "which has to be mounted on this Amiga. \"Mount Pi\" does it,",
    "and this window offers to when it opens and at Start.",
    "On the Set-up page:",
    "Pi drive       Its name on this Amiga: PI0:",
    "Pi folder      Your folder on the Pi: /home/pi. If it is",
    "               another, give the full path, from the /",
    "Scripts folder whdsync/scripts, in the Pi folder; or a",
    "               full path, from the /",
    "From here      PI0:whdsync, and PI0:whdsync/build",
    "",
    "\1Restarting the Pi",
    "Do not restart or switch off the Pi while this Amiga uses",
    "it: whatever is waiting for the Pi's disk, Workbench too,",
    "then waits for ever. Close this window and all drawers on",
    "the Pi's disk first, and restart the Amiga afterwards.",
    "",
    "\1Keys",
    "Tab, Shift Tab        Next, previous control",
    "Space or Return       Use it",
    "Cursor keys           Change a slider; move through pages,",
    "                      lists and the Output page",
    "F1 to F10             The pages, from the top",
    "Underlined letters    Press that button (with the Amiga",
    "                      key while typing in a field)",
    "Amiga X               Empty the field",
    "Help                  Explain the control you are on",
    "Esc                   Cancel",
    "",
    "\1If a run does not start",
    "\"Unknown command\": what \"Pi command\" on the Set-up page",
    "says is not in C: on this Amiga. With the A314 software it",
    "is pi.",
    "\"Permission denied\": on the Pi, go to the folder you put",
    "the scripts in, such as whdsync/scripts, and type",
    "   sudo chmod +x *",
    "\"The A314 did not answer\": the Pi is still starting, or",
    "its A314 service is not running.",
    "On Workbench 1.3 the Run command has to be in C: as well.",
    NULL };

static int ViewCount(const struct Widget *w)
{
    int n;
    if (w == vwOut) return nLog;
    for (n = 0; helpText[n]; n++) ;
    return n;
}

static const char *ViewLine(const struct Widget *w, int n)
{
    return w == vwHelp ? helpText[n] : logLine[n] + 1;
}

/* The Tools page: a label, what start.sh is asked, and the tooltip */
struct Tool { const char *label, *option, *help; };
static const struct Tool tools[] = {
    { "Check set-up", "--doctor", "Looks over everything on the Pi - tools, settings, disk\nspace, the download server - and says how to fix what\nis wrong. Changes nothing. (--doctor)" },
    { "Check server", "--check-server", "Can the download server be reached, and if not, why\nnot. Downloads nothing. (--check-server)" },
    { "Install what's missing", "--install-missing-tools", "Installs every tool the Pi needs and does not have yet.\nIf the Pi wants a password for that, it says what to type.\n(--install-missing-tools)" },
    { "Status", "--status", "The last run, each collection, the drive and the\nnightly schedule. (--status)" },
    { "Artwork status", "--artwork-status", "Which artwork packs are there and how old they are.\n(--artwork-status)" },
    { "Fetch newer artwork", "--artwork-sync", "Asks the server for newer artwork packs now, without\na build. (--artwork-sync)" },
    { "What failed", "--show-failed", "Archives that would not unpack, and games with no\nartwork. (--show-failed)" },
    { "Try those again", "--retry-failed", "Puts the archives that were set aside back in the\nqueue. Press Start afterwards. (--retry-failed)" },
    { "Where the space went", "--why-space", "What is taking up room on the Pi's drive. (--why-space)" },
    { "Look for a new version", "--check-update", "Asks GitHub for the newest version of whdsync, and offers\nto install it, on the Pi and here. (--check-update,\n--update-suite)" },
    { "Test notification", "--test-notify", "Sends a test message to the ntfy topic or e-mail\naddress on the System page. (--test-notify)" },
    { "Clear a stale lock", "--unlock-stale", "For when a run says another one is going on and there\nis none. A lock still in use is left alone.\n(--unlock-stale)" },
    { NULL, NULL, NULL } };

static struct Widget *Add(int type, long pages, const char *label, const char *help)
{
    struct Widget *w = &wid[nwid < MAX_WIDGETS - 1 ? nwid++ : nwid];
    w->type = (short)type;
    w->pages = pages;
    w->label = label ? label : "";
    w->help = help;
    w->cols = w->rows = 1;
    return w;
}

static struct Widget *AddChoice(long pages, const char *label, const char *const *items, long val, const char *help)
{
    struct Widget *w = Add(W_CHOICE, pages, label, help);
    w->items = items;
    w->val = val;
    return w;
}

static struct Widget *AddStr(long pages, const char *label, char *buf, int size, int flags, const char *help)
{
    struct Widget *w = Add(W_STR, pages, label, help);
    w->buf = buf;
    w->size = size;
    w->flags = (short)flags;
    return w;
}

static struct Widget *AddNum(long pages, const char *label, long min, long max, long val, const char *fmt, const char *help)
{
    struct Widget *w = Add(W_NUM, pages, label, help);
    w->min = min; w->max = max; w->val = val; w->fmt = fmt;
    return w;
}

static struct Widget *AddButton(long pages, int cols, const char *label, int id, const char *help)
{
    struct Widget *w = Add(W_BUTTON, pages, label, help);
    w->cols = (short)cols;
    w->id = id;
    return w;
}

static struct Widget *AddPreview(long pages, char *buf, int size)
{
    struct Widget *w = Add(W_PREVIEW, pages, "", "The command this Amiga will give the Pi.");
    w->buf = buf;
    w->size = size;
    w->rows = 2;
    return w;
}

static void AddNote(long pages, int rows, const char *text)
{
    Add(W_NOTE, pages, text, NULL)->rows = (short)rows;
}

/* What the text settings are edited in: one buffer each */
#define MAX_TEXTS 8
static char textBuf[MAX_TEXTS][RAW_SIZE];
static int nTexts = 0;

/* The control for a setting, on one page or more */
static void AddSetting(struct Setting *s, long pb)
{
    int i, longest, l;
    {
        switch (s->kind) {
        case K_BOOL:
            SettingBaseline(s);
            s->obj = Add(W_CHECK, pb, s->label, s->help);
            s->obj->val = s->init;
            break;
        case K_CHOICE:
            for (i = 0; s->values[i] && i < MAX_CHOICE; i++) s->cyc[i] = s->labels[i];
            s->nvalues = i;
            SettingBaseline(s);
            if (s->init == s->nvalues) {
                /* The file has a value this window doesn't offer: keep it. */
                CopyStr(s->keepLabel, "As it is: ", sizeof s->keepLabel);
                AppendStr(s->keepLabel, s->raw, sizeof s->keepLabel);
                s->cyc[i++] = s->keepLabel;
            }
            s->cyc[i] = NULL;
            s->obj = AddChoice(pb, s->label, s->cyc, s->init, s->help);
            break;
        case K_NUM:
            SettingBaseline(s);
            s->obj = AddNum(pb, s->label, s->min, s->max, s->init, s->fmt, s->help);
            break;
        case K_TEXT:
            if (nTexts >= MAX_TEXTS) break;
            CopyStr(textBuf[nTexts], s->raw, RAW_SIZE);
            s->obj = AddStr(pb, s->label, textBuf[nTexts++], RAW_SIZE - 2,
                            (s->flags & SF_DRAWER) ? WF_DRAWER : 0, s->help);
            break;
        case K_LIST:
            SettingBaseline(s);
            for (i = longest = 0; s->labels[i]; i++) { l = (int)strlen(s->labels[i]); if (l > longest) longest = l; }
            for (i = 0; s->values[i] && i < MAX_LIST; i++) {
                struct Widget *w = Add(W_CHECK, pb, s->labels[i], s->help);
                w->cols = longest > 7 ? 2 : 3;
                w->flags = WF_GROUP;
                w->val = (s->init >> i) & 1;
                if (i == 0) { w->flags |= WF_LEAD; w->group = s->label; }
                s->box[i] = w;
            }
            s->obj = s->box[0];
            break;
        }
    }
}

/* All of a page, but for those that are there already */
static void AddSettings(int pg)
{
    struct Setting *s;
    for (s = settings; s->key; s++) if (s->page == pg && !s->obj) AddSetting(s, PB(pg));
}

static struct Setting *SettingFor(const char *key)
{
    struct Setting *s;
    for (s = settings; s->key && strcmp(s->key, key); s++) ;
    return s;
}

static void ShowConfNote(void)
{
    txConf->label = confFound
        ? "Settings: found retroplay.conf in the whdsync folder."
        : !NameThere(fConf) ? "The Pi's drive is not mounted: the usual values are shown."
        : "No retroplay.conf there yet: the usual values are shown.";
    Redraw(txConf);
}

static char destDir[PATH_SIZE], simpleCmd[CMD_SIZE + 16], taskCmd[CMD_SIZE + 16];

static const char mountHelp[] = "Makes the Pi's drive appear on this Amiga, if it is not\nthere yet, and checks that it answers. (Mount)";

static void BuildUI(void)
{
    struct Widget *w;
    int i;

    /* ---- Build ---- */
    w = rdSimple = Add(W_BIG, PB(P_BUILD), "", "All of them builds every collection in your settings.\nRTG, AGA and ECS build just that one.");
    w->items = simpleEntries; w->cols = 4; w->rows = 2; w->val = prefSimple;
    AddNote(PB(P_BUILD), 2, "Start downloads what is new, then builds with your settings. "
                            "For anything else, tick Advanced.");
    /* ---- Build and Copy share the lines about copying ---- */
    AddNote(PB(P_COPY), 1, "From the Pi to this Amiga: after a build, or with \"Copy now\".");
    chkCopyAfter = Add(W_CHECK, PB(P_BUILD) | PB(P_COPY), "Copy after a build",
        "After a build that worked, copy the games to the\ndrawer below.");
    chkCopyAfter->val = prefCopyAfter;
    strCopyDest = AddStr(PB(P_BUILD) | PB(P_COPY), "Copy into", prefCopyDest, PATH_SIZE - 1, WF_DRAWER,
        "Your games drive or drawer on this Amiga. WHDLoad/,\nHD_Loaders/ and JST/ are made inside it.");
    AddNote(PB(P_COPY), 1, destNote);
    txDest = &wid[nwid - 1];
    cyCopyMode = AddChoice(PB(P_BUILD) | PB(P_COPY), "Copy", copyModeEntries, prefCopyMode,
        "Latest: just what the last run made. Full copy: every file\nthis Amiga has no copy of, or an older one. Update: only\nfor the games and demos that are on this Amiga already.");
    cyRemoved = AddChoice(PB(P_COPY), "Files no longer used", removedEntries, prefRemoved,
        "Update: what to do with a game's files that its new\nversion doesn't have. Saved games are left where they are.");
    cyCopyVariant = AddChoice(PB(P_BUILD) | PB(P_COPY), "This Amiga uses", copyVariantEntries, prefCopyVariant,
        "Which collection to copy when a run builds them all.");
    for (i = 0; i < N_DIRS; i++) {
        w = chkDir[i] = Add(W_CHECK, i < 4 ? PB(P_BUILD) | PB(P_COPY) : PB(P_COPY), dirNames[i], dirHelp[i]);
        w->cols = 2;
        w->flags = WF_GROUP;
        w->val = Skipped(dirNames[i]) ? 0 : 1;
        if (i == 0) { w->flags |= WF_LEAD; w->group = "Folders to copy"; }
    }
    txSimpleCmd = AddPreview(PB(P_BUILD), simpleCmd, sizeof simpleCmd);

    /* ---- Task ---- */
    rdTask = AddChoice(PB(P_TASK), "What to do", taskEntries, T_SYNC,
        "What a run does this time. The options below that it\ndoesn't use are greyed out.");
    cyVariant = AddChoice(PB(P_TASK), "Collection", variantEntries, 0,
        "Which collection. \"As in settings\" builds every one\nticked on the Collections page.");
    AddSetting(SettingFor("ARTWORK_OTHER_DIR"), PB(P_TASK) | PB(P_ART));
    AddSetting(SettingFor("ARTWORK_OTHER_USE"), PB(P_TASK) | PB(P_ART));
    strOther = SettingFor("ARTWORK_OTHER_DIR")->obj;
    for (i = 0; i < O_COUNT; i++) {
        chkOpt[i] = Add(W_CHECK, PB(P_TASK), optLabels[i], optHelp[i]);
        chkOpt[i]->cols = 2;
        chkOpt[i]->flags = WF_WIDE;
    }
    txTaskCmd = AddPreview(PB(P_TASK), taskCmd, sizeof taskCmd);

    /* ---- This run ---- */
    AddNote(PB(P_RUN), 2, "These are for the next run only and are not saved. "
                          "Leave them alone to use your settings.");
    cyFs = AddChoice(PB(P_RUN), "Filesystem", fsEntries, 0,
        "The length limit for names, for this run only.\n(--pfs, --ffs)");
    cyDetox = AddChoice(PB(P_RUN), "Clean names with detox", detoxEntries, 0,
        "Whether to clean up names with detox before sorting,\nfor this run only. (--detox, --no-detox)");
    cyArt = AddChoice(PB(P_RUN), "Artwork order: games", orderEntries, 0,
        "Which picture iGame shows first, for this run only.\n(--art)");
    cyDemoArt = AddChoice(PB(P_RUN), "Artwork order: demos", orderEntries, 0,
        "Which picture iGame shows first for demos, for this run\nonly. (--demo-art)");
    slJobs = AddNum(PB(P_RUN), "Jobs at once (0 = same)", 0, 16, 0, "%ld",
        "How many things the Pi does at once, for this run only.\n0 = as in settings. (--jobs)");
    strDest = AddStr(PB(P_RUN), "Build into (Pi folder)", destDir, PATH_SIZE - 1, 0,
        "Build somewhere else on the Pi, for one collection only.\nLeave empty for the usual folder. (--dest)");

    txRunCmd = AddPreview(PB(P_RUN), taskCmd, 0);           /* the same text, once more */

    /* ---- the settings pages ---- */
    AddSettings(PG_ART);
    AddSettings(PG_DL);
    pnServer = Add(W_PANEL, PB(P_SERVER), "", "What the download server said when it was last asked.\nPress \"Check server\" below to ask it now.");
    pnServer->rows = 6;
    AddSettings(PG_SRV);

    /* ---- Tools ---- */
    AddNote(PB(P_TOOLS), 2, "Reports and small jobs. The answer appears on the Output page. "
                            "None of these builds or copies games.");
    AddButton(PB(P_TOOLS), 2, "Mount Pi", ID_MOUNT, mountHelp);
    for (i = 0; tools[i].label; i++) AddButton(PB(P_TOOLS), 2, tools[i].label, ID_TOOL + i, tools[i].help);
    AddButton(PB(P_TOOLS), 2, "Check name length", ID_NAMES,
        "Does the drive in \"Copy into\" take long names? If not,\noffers to change that. Only a PFS drive needs it: SFS\nand FFS with long filenames do as they are. (setfnsize)");
    AddButton(PB(P_TOOLS), 2, "Save this output", ID_LOG,
        "Writes the Output page to " N_OUTPUT "\nin this program's folder - useful when asking for help.");

    AddButton(PB(P_TOOLS), 2, "Run in the background", ID_HIDE,
        "whdsync becomes an icon on the Workbench (on 1.3 a small\nwindow); a run or a copy goes on. Double-click the icon,\nor click in that window, to have this one back.");
    AddButton(PB(P_TOOLS), 2, "Resolution of own screen", ID_MODE,
        "Choose the resolution, and show whdsync on a screen of\nits own.");

    /* ---- Set-up ---- */
    AddNote(PB(P_SETUP), 1, "How this Amiga reaches the Pi, and what its own drive is.");
    strDrive = AddStr(PB(P_SETUP), "Pi drive", prefDrive, sizeof prefDrive - 1, 0,
        "The name of the Pi's drive on this Amiga. With the A314\nsoftware it is PI0: unless you chose another.");
    strPiHome = AddStr(PB(P_SETUP), "Pi folder", prefPiHome, PATH_SIZE - 1, 0,
        "The full path of your folder on the Pi, starting with /\nUsually /home/pi - with another user name /home/name");
    strPiScripts = AddStr(PB(P_SETUP), "Scripts folder", prefPiScripts, PATH_SIZE - 1, 0,
        "The folder that holds start.sh and the rest. Usually\nwhdsync/scripts, inside the Pi folder. Anywhere else: the\nfull path, starting with /");
    strPiCmd = AddStr(PB(P_SETUP), "Pi command", prefPiCmd, sizeof prefPiCmd - 1, 0,
        "What you type in a Shell to run a program on the Pi.\nWith the A314 software this is: pi");
    strBase = AddStr(PB(P_SETUP), "whdsync folder, from here", prefBase, PATH_SIZE - 1, WF_DRAWER,
        "The whdsync folder as this Amiga sees it, for example\nPI0:whdsync. PROGDIR: means the drawer this program is in.");
    strBuild = AddStr(PB(P_SETUP), "Build folder, from here", prefBuild, PATH_SIZE - 1, WF_DRAWER,
        "The build folder as this Amiga sees it. Usually\nPI0:whdsync/build. Empty: build/ in the whdsync folder.");
    /* (these two are on a page of their own as well) */
    AddSettings(PG_COLL);
    cyFsSetting = SettingFor("FILESYSTEM")->obj;
    cyFsSetting->pages |= PB(P_SETUP);
    RefreshDest();
    AddSettings(PG_SYS);
    cyUpdates = SettingFor("UPDATE_CHECK")->obj;
    cyUpdates->pages |= PB(P_SETUP);
    cyShow = AddChoice(PB(P_SETUP), "Show whdsync in", showEntries, prefShow < 0 ? SH_WINDOW : prefShow,
        "Where whdsync shows itself. Also in the menu: hold the\nright mouse button, and look at the top of the screen.");
    AddNote(PB(P_SETUP), 1, "");
    txConf = &wid[nwid - 1];
    ShowConfNote();
    AddButton(PB(P_SETUP), 3, "Mount Pi", ID_MOUNT, mountHelp);
    AddButton(PB(P_SETUP), 3, "Check set-up", ID_TOOL, tools[0].help);
    AddButton(PB(P_SETUP), 3, "Check server", ID_TOOL + 1, tools[1].help);

    /* ---- Output and Help ---- */
    chkClear = Add(W_CHECK, PB(P_OUT), "Clear at each start", "Start and Copy now first empty this page, so that nothing\nof an earlier run is left on it.");
    chkClear->cols = 2;
    chkClear->flags = WF_WIDE;
    chkClear->val = prefClear;
    AddButton(PB(P_OUT), 2, "Clear it now", ID_CLEAR, "Empties this page.");
    vwOut = Add(W_VIEW, PB(P_OUT), "", NULL);
    vwHelp = Add(W_VIEW, PB(P_HELP), "", NULL);

    /* ---- the buttons at the bottom ---- */
    btStart = AddButton(PB_BAR, 1, "_Start", ID_START, "Starts the run: what the Build page says, or the Task\npage when Advanced is ticked.");
    btStop = AddButton(PB_BAR, 1, "Sto_p", ID_STOP, "Stops the run on the Pi, or a copy to this Amiga.\nPress it a second time to cut a run off.");
    btCopy = AddButton(PB_BAR, 1, "_Copy now", ID_COPY, "Copies the games to this Amiga now, without a build.");
    btStatus = AddButton(PB_BAR, 1, "S_tatus", ID_STATUS, "How the last run went, and where things stand.");
    btServer = AddButton(PB_BAR, 1, "Check ser_ver", ID_SERVER, "Asks whether the download server can be reached, and\nif not, why not. Downloads nothing. (--check-server)");
    btHide = AddButton(PB_BAR, 1, "_Hide", ID_HIDE, "whdsync becomes an icon on the Workbench (on 1.3 a small\nwindow); a run or a copy goes on. Double-click the icon,\nor click in that window, to have this one back.");
    btSave = AddButton(PB_BAR, 1, "Save sett_ings", ID_SAVE, "Writes your changes to retroplay.conf. The previous\nfile is kept as retroplay.conf.bak.");
    /* ---- and those of the small window ---- */
    smStop = AddButton(PB_SMALL, 1, "Sto_p", ID_STOP, btStop->help);
    smHide = AddButton(PB_SMALL, 1, "_Hide", ID_HIDE, btHide->help);
    smBig = AddButton(PB_SMALL, 1, "_Bigger", ID_BIG, "Back to the full window, with its pages and buttons.");
}

static void UpdateMenus(void);

static void UpdateButtons(void)
{
    BOOL busy = runState != 0 ? TRUE : FALSE;
    int i;
    SetOff(btStart, busy);
    SetOff(btStatus, busy);
    SetOff(btServer, busy);
    SetOff(btCopy, busy);
    SetOff(btStop, !busy);
    SetOff(smStop, !busy);
    if (!busy) SetBar(BAR_NONE);
    for (i = 0; i < nwid; i++)
        if (wid[i].type == W_BUTTON && (wid[i].id == ID_MOUNT || wid[i].id == ID_NAMES || wid[i].id >= ID_TOOL)) SetOff(&wid[i], busy);
    UpdateMenus();
}

static void ShowCmd(struct Widget *w, BOOL ok, const char *cmd, char *why)
{
    static char show[CMD_SIZE + 16];
    char *nl = strchr(why, '\n');
    if (!ok && nl) *nl = 0;
    CopyStr(show, ok ? "Will run: " : "Not ready: ", sizeof show);
    AppendStr(show, ok ? cmd : why, sizeof show);
    SetT(w, show);
}

/* Greys out what the chosen task does not use, and shows the command. */
static void RefreshTaskPage(void)
{
    long tbit = TB(V(rdTask));
    static char cmd[CMD_SIZE], why[LINE_SIZE];
    int i;
    BOOL ok, refresh;

    SetOff(cyVariant, !(tbit & MASK_VARIANT));
    SetOff(cyFs, !(tbit & MASK_FS));
    SetOff(cyDetox, !(tbit & MASK_DETOX));
    SetOff(cyArt, !(tbit & MASK_ART));
    SetOff(cyDemoArt, !(tbit & MASK_ART));
    SetOff(slJobs, !(tbit & MASK_JOBS));
    SetOff(strDest, !(tbit & MASK_DEST));
    refresh = (tbit & optMask[O_REFRESH]) && V(chkOpt[O_REFRESH]) ? TRUE : FALSE;
    for (i = 0; i < O_COUNT; i++)
        SetOff(chkOpt[i], !(tbit & optMask[i]) || (i == O_ONLYMISSING && refresh));  /* the two contradict */

    why[0] = 0;
    ok = BuildAdvanced(cmd, sizeof cmd, why, sizeof why);
    ShowCmd(txTaskCmd, ok, cmd, why);
    Redraw(txRunCmd);
    why[0] = 0;
    ok = BuildSimple(cmd, sizeof cmd, why, sizeof why);
    ShowCmd(txSimpleCmd, ok, cmd, why);
}

/* What is to be done about the window, once the message that asked for it has
   been dealt with: see ChangeShow() */
enum { D_NONE, D_HIDE, D_BACK, D_WINDOW, D_FULL, D_OWN, D_MODE, D_SMALL, D_BIG };
static int wantShow = D_NONE;

static void OnChange(struct Widget *w)
{
    if (w->pages & (PB(P_BUILD) | PB(P_TASK) | PB(P_RUN) | PB(P_SETUP))) RefreshTaskPage();
    if ((w->pages & (PB(P_COLL) | PB(P_ART) | PB(P_DL) | PB(P_SERVER) | PB(P_SYS))) && runState == 0)
        SetStatus(AnySettingChanged() ? "Changed. Press \"Save settings\" to keep it." : "Ready");
    if (w == cyShow) wantShow = D_WINDOW + (int)V(w);
    if (w == strCopyDest) RefreshDest();
    if (w == cyFsSetting) { RefreshDest(); NamesReady(0); }
}

static void DoAction(int id)
{
    if (id != ID_STOP) CheckBase();
    if ((id == ID_START || id == ID_COPY) && runState == 0 && !goingOn && V(chkClear)) ClearLog();
    if (runState == 0 && (id == ID_START || id == ID_COPY || id == ID_STATUS || id == ID_SERVER || id == ID_RELEASE || id >= ID_TOOL)
        && !DriveReady(id)) return;
    if ((id == ID_START || id == ID_COPY) && runState == 0 && !NamesReady(id)) return;
    if (runState == 0) runFor = (id == ID_START || id == ID_STATUS || id == ID_SERVER || id >= ID_TOOL) ? id : 0;
    switch (id) {
    case ID_ADVANCED:
        advanced = advanced ? FALSE : TRUE;
        NavList();
        if (page == P_BUILD) GoPage(P_TASK);
        else if (!advanced && !(PAGES_SIMPLE & PB(page))) GoPage(P_BUILD);
        else GoPage(page);
        break;
    case ID_START:  if (runState == 0) DoStart(); break;
    case ID_STOP:
        if (runState == 1) StopRun();
        else if (runState == 2) stopAsked = TRUE;
        break;
    case ID_COPY:   if (runState == 0) DoCopy(CopySuffixFor(advanced ? FALSE : TRUE)); break;
    case ID_STATUS: if (runState == 0) DoInfo("--status", RUN_INFO); break;
    case ID_SERVER: if (runState == 0) DoInfo("--check-server", RUN_SERVER); break;
    case ID_SAVE:   DoSave(); break;
    case ID_LOG:    SaveLog(); break;
    case ID_MOUNT:  StartMount(0); break;
    case ID_RELEASE: if (runState == 0) LookForNew(TRUE); break;
    case ID_CLEAR:  ClearLog(); break;
    case ID_HIDE:   wantShow = D_HIDE; break;
    case ID_BIG:    wantShow = D_BIG; break;
    case ID_MODE:   wantShow = D_MODE; break;
    case ID_NAMES:  if (runState == 0) CheckNames(); break;
    default:
        if (id >= ID_TOOL && runState == 0 && !strcmp(tools[id - ID_TOOL].option, "--check-update")) LookForNew(FALSE);
        else if (id >= ID_TOOL && runState == 0)
            DoInfo(tools[id - ID_TOOL].option, id == ID_TOOL + 1 ? RUN_SERVER : RUN_INFO);
    }
}

/* ================================================================== */
/* Where whdsync shows itself: a window that can be resized, the whole  */
/* Workbench screen, a screen of its own, or, while it works in the     */
/* background, an icon                                                  */
/* ================================================================== */
static struct IOStdReq conReq;
static int showAs = SH_WINDOW;         /* prefShow, or what suits this screen */
static BOOL smallWanted = FALSE;       /* open it as the small window */
static BOOL quiet = FALSE;             /* open it without taking the keyboard */
static BOOL sizable = FALSE;           /* the window open now has a size gadget */
static BOOL hidden = FALSE;            /* in the background */
static BOOL forceQuit = FALSE;         /* there is no way to show anything any more */
static int minW = 0, minH = 0;
static void Fail(const char *a, const char *b);

static void UseFont(struct TextFont *f)
{
    fw = f->tf_XSize;
    fh = f->tf_YSize;
    fbase = f->tf_Baseline;
}

/* ------------------------------------------------------------ the menu */
enum { M_NONE, M_STOP, M_HIDE, M_CLEAR, M_HELP, M_QUIT, M_WINDOW, M_FULL, M_OWN, M_MODE, M_SMALL };
struct MenuDef { int in; const char *text; char key; int act; };
#define MENU_ITEMS 12
static const struct MenuDef menuDef[MENU_ITEMS] = {
    { 0, "Stop",                      'P', M_STOP },
    { 0, "Run in the background",     'H', M_HIDE },
    { 0, "Clear the output",           0,  M_CLEAR },
    { 0, NULL,                         0,  M_NONE },
    { 0, "Help",                       0,  M_HELP },
    { 0, "Quit",                      'Q', M_QUIT },
    { 1, "Window you can resize",     'W', M_WINDOW },
    { 1, "Whole Workbench screen",    'F', M_FULL },
    { 1, "Screen of its own",         'O', M_OWN },
    { 1, "Resolution of own screen...", 'R', M_MODE },
    { 1, NULL,                         0,  M_NONE },
    { 1, "Small window: output only", 'L', M_SMALL } };
static const char *const menuTitle[2] = { "whdsync", "Window" };
static struct Menu menu[2];
static struct MenuItem menuItem[MENU_ITEMS];
static struct IntuiText menuText[MENU_ITEMS];
static struct Image menuLine[2];       /* the line between two groups, in each menu */

/* Lays the menus out for the font and colours of the screen. All of it is
   what Intuition has had from the start, so it is there on 1.3 as well. */
static void MakeMenus(struct Screen *s, int pen)
{
    int i, m, y[2], wide[2], x = 4, h = s->Font->ta_YSize + 2, l;
    memset(menu, 0, sizeof menu);
    memset(menuItem, 0, sizeof menuItem);
    memset(menuText, 0, sizeof menuText);
    memset(menuLine, 0, sizeof menuLine);
    y[0] = y[1] = wide[0] = wide[1] = 0;
    for (i = 0; i < MENU_ITEMS; i++) {
        struct MenuItem *it = &menuItem[i];
        struct IntuiText *t = &menuText[i];
        m = menuDef[i].in;
        it->TopEdge = y[m];
        it->Height = menuDef[i].text ? h : 6;
        y[m] += it->Height;
        if (i + 1 < MENU_ITEMS && menuDef[i + 1].in == m) it->NextItem = it + 1;
        if (!menuDef[i].text) {                          /* a line between two groups */
            it->Flags = HIGHNONE;
            it->ItemFill = (APTR)&menuLine[m];
            continue;
        }
        it->Flags = ITEMTEXT | HIGHCOMP | ITEMENABLED | (menuDef[i].key ? COMMSEQ : 0) | (m == 1 && menuDef[i].act != M_MODE ? CHECKIT : 0);
        it->Command = menuDef[i].key;
        it->ItemFill = (APTR)t;
        t->FrontPen = pen;
        t->DrawMode = JAM1;
        t->LeftEdge = m == 1 ? CHECKWIDTH + 2 : 4;
        t->TopEdge = 1;
        t->ITextFont = s->Font;
        t->IText = (UBYTE *)menuDef[i].text;
        l = t->LeftEdge + IntuiTextLength(t) + COMMWIDTH + 3 * 8;
        if (l > wide[m]) wide[m] = l;
    }
    for (i = 0; i < MENU_ITEMS; i++) menuItem[i].Width = wide[menuDef[i].in];
    for (i = 0; i < 2; i++) {
        struct IntuiText t;
        menuLine[i].LeftEdge = menuLine[i].TopEdge = menuLine[i].Height = 2;
        menuLine[i].Width = wide[i] - 4;
        menuLine[i].Depth = s->BitMap.Depth < 1 || s->BitMap.Depth > 8 ? 8 : s->BitMap.Depth;
        menuLine[i].PlaneOnOff = pen;                    /* no picture: that colour all over */
        memset(&t, 0, sizeof t);
        t.ITextFont = s->Font;
        t.IText = (UBYTE *)menuTitle[i];
        menu[i].LeftEdge = x;
        menu[i].Width = IntuiTextLength(&t) + 16;
        menu[i].Height = 10;
        menu[i].Flags = MENUENABLED;
        menu[i].MenuName = (BYTE *)menuTitle[i];
        menu[i].FirstItem = &menuItem[i ? 6 : 0];
        x += menu[i].Width + 8;
    }
    menu[0].NextMenu = &menu[1];
}

/* What can be chosen, and which ticks there are, as things are now */
static UWORD MenuFlags(int i)
{
    UWORD f = menuItem[i].Flags & ~(ITEMENABLED | CHECKED);
    BOOL on = TRUE, tick = FALSE;
    switch (menuDef[i].act) {
    case M_NONE:   return menuItem[i].Flags;
    case M_STOP:   on = runState != 0 ? TRUE : FALSE; break;
    case M_WINDOW: tick = !small && showAs == SH_WINDOW ? TRUE : FALSE; break;
    case M_FULL:   tick = !small && showAs == SH_FULL ? TRUE : FALSE; break;
    case M_OWN:    tick = !small && showAs == SH_OWN ? TRUE : FALSE; break;
    case M_SMALL:  tick = small; break;
    }
    return (UWORD)(f | (on ? ITEMENABLED : 0) | (tick ? CHECKED : 0));
}

static void UpdateMenus(void)
{
    int i;
    BOOL same = TRUE;
    if (!win) return;
    for (i = 0; i < MENU_ITEMS; i++) if (MenuFlags(i) != menuItem[i].Flags) same = FALSE;
    if (same) return;
    ClearMenuStrip(win);
    for (i = 0; i < MENU_ITEMS; i++) menuItem[i].Flags = MenuFlags(i);
    SetMenuStrip(win, menu);
}

static void MenuDo(int act)
{
    switch (act) {
    case M_STOP:   if (overlay == OV_NONE) DoAction(ID_STOP); break;
    case M_HIDE:   wantShow = D_HIDE; break;
    case M_CLEAR:  ClearLog(); break;
    case M_HELP:
        if (overlay != OV_NONE) break;
        GoPage(P_HELP);
        if (small) wantShow = D_BIG;
        break;
    case M_QUIT:
        wantQuit = TRUE;
        if (runState == 2) stopAsked = TRUE;
        break;
    case M_WINDOW: wantShow = D_WINDOW; break;
    case M_FULL:   wantShow = D_FULL; break;
    case M_OWN:    wantShow = D_OWN; break;
    case M_MODE:   wantShow = D_MODE; break;
    case M_SMALL:  wantShow = small ? D_BIG : D_SMALL; break;
    }
}

/* ------------------------------------------------ a screen of our own */
struct Mode { ULONG id; int w, h, d; };
static struct Mode *modes = NULL;

static void AddMode(const char *name, ULONG id, int w, int h, int d)
{
    char *p = pickList + pickN * PICK_NAME;
    int n;
    if (pickN >= PICK_MAX) return;
    CopyStr(p, name, 34);
    for (n = (int)strlen(p); n < 34; n++) p[n] = ' ';
    p[n] = 0;
    AppendNum(p, w, PICK_NAME);
    AppendStr(p, " x ", PICK_NAME);
    AppendNum(p, h, PICK_NAME);
    modes[pickN].id = id;
    modes[pickN].w = w;
    modes[pickN].h = h;
    modes[pickN].d = d;
    pickN++;
}

/* How large a screen in this mode is: as set in Prefs, "Overscan", or as the
   mode has it when that is smaller than whdsync needs */
static BOOL ModeSize(ULONG id, int *w, int *h, int *deep)
{
    struct DimensionInfo dim;
    if (!v36 || !GetDisplayInfoData(NULL, (UBYTE *)&dim, sizeof dim, DTAG_DIMS, id)) return FALSE;
    *w = dim.TxtOScan.MaxX - dim.TxtOScan.MinX + 1;
    *h = dim.TxtOScan.MaxY - dim.TxtOScan.MinY + 1;
    if (*w < 640 || *h < 200) {
        *w = dim.Nominal.MaxX - dim.Nominal.MinX + 1;
        *h = dim.Nominal.MaxY - dim.Nominal.MinY + 1;
    }
    *deep = dim.MaxDepth;
    return *w >= 640 && *h >= 200 && *deep >= 2 ? TRUE : FALSE;
}

/* The modes this Amiga has that are big enough. anyId: also the ones of no
   monitor in particular, which are the others once more. */
static void ListModes(BOOL anyId)
{
    if (v36) {
        ULONG id = (ULONG)INVALID_ID;
        int deep = win->WScreen->BitMap.Depth;
        if (deep < 2) deep = 2;
        if (deep > 8) deep = 8;
        while ((id = NextDisplayInfo(id)) != (ULONG)INVALID_ID) {
            struct DisplayInfo di;
            struct NameInfo name;
            int w, h, d;
            if (!anyId && (id & MONITOR_ID_MASK) == DEFAULT_MONITOR_ID) continue;
            if (!GetDisplayInfoData(NULL, (UBYTE *)&di, sizeof di, DTAG_DISP, id) || di.NotAvailable) continue;
            if (di.PropertyFlags & (DIPF_IS_DUALPF | DIPF_IS_PF2PRI | DIPF_IS_HAM | DIPF_IS_EXTRAHALFBRITE)) continue;
            if (!ModeSize(id, &w, &h, &d)) continue;
            if (!GetDisplayInfoData(NULL, (UBYTE *)&name, sizeof name, DTAG_NAME, id)) CopyStr((char *)name.Name, "(no name)", 32);
            AddMode((char *)name.Name, id, w, h, d < deep ? d : deep);
        }
    } else {
        int rows = GfxBase->NormalDisplayRows;
        if (rows < 200) rows = 200;
        AddMode("High resolution", HIRES, 640, rows, 2);
        AddMode("High resolution, interlaced", HIRES | LACE, 640, 2 * rows, 2);
    }
}

static BOOL OwnModeList(void)
{
    BOOL ok = FALSE;
    pickList = (char *)AllocMem(PICK_MAX * PICK_NAME, MEMF_PUBLIC);
    modes = (struct Mode *)AllocMem(PICK_MAX * sizeof *modes, MEMF_PUBLIC);
    if (pickList && modes) {
        pickN = pickTop = 0;
        pickPath[0] = 0;
        ListModes(FALSE);
        if (!pickN) ListModes(TRUE);
        pickModes = TRUE;
        ok = PickRun();
        if (ok) {
            prefScreen[0] = (long)modes[pickMode].id;
            prefScreen[1] = modes[pickMode].w;
            prefScreen[2] = modes[pickMode].h;
            prefScreen[3] = modes[pickMode].d;
        }
        pickModes = FALSE;
    }
    if (pickList) FreeMem(pickList, PICK_MAX * PICK_NAME);
    if (modes) FreeMem(modes, PICK_MAX * sizeof *modes);
    pickList = NULL;
    modes = NULL;
    return ok;
}

/* The system's own requester for it came with 2.1; before that, a list */
static BOOL ChooseMode(void)
{
    if (!win) return FALSE;
    if (v36 && !AslBase) AslBase = OpenLibrary((STRPTR)"asl.library", 36);
    if (v36 && AslBase && AslBase->lib_Version >= 38) {
        struct ScreenModeRequester *sm;
        struct TagItem t[12];
        BOOL ok = FALSE, set = prefScreen[2] > 0 ? TRUE : FALSE;
        struct Screen *s = win->WScreen;
        t[0].ti_Tag = ASLSM_TitleText;            t[0].ti_Data = (ULONG)"Resolution of whdsync's own screen";
        t[1].ti_Tag = ASLSM_Window;               t[1].ti_Data = (ULONG)win;
        t[2].ti_Tag = ASLSM_InitialDisplayID;     t[2].ti_Data = set ? (ULONG)prefScreen[0] : (ULONG)GetVPModeID(&s->ViewPort);
        t[3].ti_Tag = ASLSM_InitialDisplayWidth;  t[3].ti_Data = set ? prefScreen[1] : s->Width;
        t[4].ti_Tag = ASLSM_InitialDisplayHeight; t[4].ti_Data = set ? prefScreen[2] : s->Height;
        t[5].ti_Tag = ASLSM_InitialDisplayDepth;  t[5].ti_Data = set ? prefScreen[3] : s->BitMap.Depth;
        t[6].ti_Tag = ASLSM_MinWidth;             t[6].ti_Data = 640;
        t[7].ti_Tag = ASLSM_MinHeight;            t[7].ti_Data = 200;
        t[8].ti_Tag = ASLSM_DoDepth;              t[8].ti_Data = TRUE;
        t[9].ti_Tag = ASLSM_MinDepth;             t[9].ti_Data = 2;
        t[10].ti_Tag = ASLSM_DoWidth;             t[10].ti_Data = FALSE;
        t[11].ti_Tag = TAG_DONE;                  t[11].ti_Data = 0;
        sm = (struct ScreenModeRequester *)AllocAslRequest(ASL_ScreenModeRequest, t);
        if (sm) {
            if (AslRequest(sm, NULL)) {
                int w, h, d;
                if (!ModeSize(sm->sm_DisplayID, &w, &h, &d)) {
                    w = (int)sm->sm_DisplayWidth;
                    h = (int)sm->sm_DisplayHeight;
                }
                prefScreen[0] = (long)sm->sm_DisplayID;
                prefScreen[1] = w;
                prefScreen[2] = h;
                prefScreen[3] = sm->sm_DisplayDepth;
                ok = TRUE;
            }
            FreeAslRequest(sm);
            return ok;
        }
    }
    return OwnModeList();
}

static struct Screen *OpenOwn(void)
{
    if (prefScreen[2] <= 0) return NULL;
    if (v36) {
        static UWORD usual[1] = { (UWORD)~0 };
        struct TagItem t[11];
        int n = 0;
        /* The colours and pens set in Prefs. (SA_LikeWorkbench of 3.0 would do
           that too, but not every system then keeps to the mode given.) */
        t[n].ti_Tag = SA_Pens;        t[n++].ti_Data = (ULONG)usual;
        t[n].ti_Tag = SA_FullPalette; t[n++].ti_Data = TRUE;
        t[n].ti_Tag = SA_SharePens;   t[n++].ti_Data = TRUE;               /* before 3.0: not looked at */
        t[n].ti_Tag = SA_DisplayID;  t[n++].ti_Data = (ULONG)prefScreen[0];
        t[n].ti_Tag = SA_Width;      t[n++].ti_Data = prefScreen[1];
        t[n].ti_Tag = SA_Height;     t[n++].ti_Data = prefScreen[2];
        t[n].ti_Tag = SA_Depth;      t[n++].ti_Data = prefScreen[3];
        t[n].ti_Tag = SA_Title;      t[n++].ti_Data = (ULONG)"whdsync " APP_RELEASE;
        t[n].ti_Tag = SA_Type;       t[n++].ti_Data = CUSTOMSCREEN;
        t[n].ti_Tag = SA_AutoScroll; t[n++].ti_Data = TRUE;
        t[n].ti_Tag = TAG_DONE;      t[n].ti_Data = 0;
        return OpenScreenTagList(NULL, t);
    } else {
        struct NewScreen ns;
        memset(&ns, 0, sizeof ns);
        ns.Width = (WORD)prefScreen[1];
        ns.Height = (WORD)prefScreen[2];
        ns.Depth = (WORD)prefScreen[3];
        ns.BlockPen = 1;
        ns.ViewModes = (UWORD)prefScreen[0];
        ns.Type = CUSTOMSCREEN;
        ns.DefaultTitle = (UBYTE *)"whdsync " APP_RELEASE;
        return OpenScreen(&ns);
    }
}

/* ---------------------------------------------------------- the window */
/* Where the window goes: left, top, width, height. As it was left the last
   time, if that still fits the screen. */
static void PlaceWindow(struct Screen *s, int bars, BOOL asSmall, long *p)
{
    long *was = asSmall ? prefSmallPos : prefWinPos;
    int top = s->BarHeight + 1, room = s->Height - top, r, i;
    int lowW = asSmall ? minW : 75 * fw + 38, lowH = asSmall ? minH : WindowHeight(bars, 12, fh + 3, FALSE);
    if (was[2] > 0) {
        for (i = 0; i < 4; i++) p[i] = was[i];
    } else if (asSmall) {
        p[2] = 44 * fw + 22;
        p[3] = minH + 5 * (fh + 1);
        p[0] = s->Width - p[2] - 4;
        p[1] = s->Height - p[3] - 4;
    } else {
        p[2] = lowW;
        if (s->Height >= 400) {
            for (r = fh + 8; r > fh + 3 && WindowHeight(bars, 14, r, TRUE) > room - 20; r--) ;
            p[3] = WindowHeight(bars, 14, r, TRUE);
        } else {                                         /* leave some of the Workbench in view */
            for (r = fh + 6; r > fh + 3 && WindowHeight(bars, 12, r, FALSE) > room * 7 / 8; r--) ;
            p[3] = WindowHeight(bars, 12, r, FALSE);
        }
        p[0] = (s->Width - p[2]) / 2;
        p[1] = s->Height >= 400 ? (s->Height - p[3]) / 2 : top;
    }
    if (p[2] < lowW) p[2] = lowW;
    if (p[3] < lowH) p[3] = lowH;
    if (p[2] > s->Width) p[2] = s->Width;
    if (p[3] > s->Height) p[3] = s->Height;
    if (p[0] > s->Width - p[2]) p[0] = s->Width - p[2];
    if (p[1] > s->Height - p[3]) p[1] = s->Height - p[3];
    if (p[0] < 0) p[0] = 0;
    if (p[1] < 0) p[1] = 0;
}

static void KeepPlace(void)
{
    long *p = small ? prefSmallPos : prefWinPos;
    if (!win || !sizable) return;
    p[0] = win->LeftEdge;
    p[1] = win->TopEdge;
    p[2] = win->Width;
    p[3] = win->Height;
}

/* While there is a question the window can't be made too small for it */
static void KeepRoom(BOOL full)
{
    if (win && sizable) WindowLimits(win, full ? fullW : minW, full ? fullH : minH, (UWORD)~0, (UWORD)~0);
}

static void CloseWin(void)
{
    int i;
    HideTip();
    held = hover = NULL;
    if (win) {
        KeepPlace();
        ClearMenuStrip(win);
        CloseWindow(win);
        win = NULL;
    }
    if (pubScreen) UnlockPubScreen(NULL, pubScreen);
    pubScreen = NULL;
    if (ownScreen) {
        /* 2.0 and later say whether it went: something may still be on it */
        if (!v36) CloseScreen(ownScreen);
        else for (i = 0; i < 10 && !CloseScreen(ownScreen); i++) Delay(10);
        ownScreen = NULL;
    }
}

static BOOL OpenWin(void)
{
    static struct Screen wb;                     /* a copy, on 1.3 */
    static WORD zoom[4];
    struct Screen *s = NULL;
    struct NewWindow nw;
    struct TextFont *f;
    struct TextAttr ta;
    long p[4], q[4];
    int bars, i, menuPen = 0, top;
    static int thicker = 0;
    static BOOL again = FALSE;
    BOOL ok, own = !smallWanted && showAs == SH_OWN ? TRUE : FALSE;

    if (own) {
        s = ownScreen = OpenOwn();
        if (!s) return FALSE;
    } else if (v36) {
        s = pubScreen = LockPubScreen(NULL);
        if (!s) return FALSE;
    } else {
        s = &wb;
        if (!GetScreenData((APTR)s, sizeof wb, WBENCHSCREEN, NULL)) return FALSE;
    }
    if (prefShow < 0) {                          /* never chosen: what suits the screen */
        showAs = s->Height >= 400 ? SH_WINDOW : SH_FULL;
        SetV(cyShow, showAs);
    }
    if (v36) {
        struct DrawInfo *di = GetScreenDrawInfo(s);
        if (di) {
            pBack = di->dri_Pens[BACKGROUNDPEN];
            pText = di->dri_Pens[TEXTPEN];
            pShine = di->dri_Pens[SHINEPEN];
            pShadow = di->dri_Pens[SHADOWPEN];
            pFill = di->dri_Pens[FILLPEN];
            pFillText = di->dri_Pens[FILLTEXTPEN];
            pHi = di->dri_Pens[HIGHLIGHTTEXTPEN];
            if (pHi == pBack) pHi = pText;
            if (di->dri_NumPens > BARDETAILPEN) menuPen = di->dri_Pens[BARDETAILPEN];
            FreeScreenDrawInfo(s, di);
        }
    } else {
        /* Workbench 1.3: 0 blue, 1 white, 2 black, 3 orange */
        pBack = 0; pText = pShine = 1; pShadow = 2; pFill = 3; pFillText = 2; pHi = 3;
    }

    /* The system's own fixed-width font where the window then fits, or else
       topaz 8, which is in every ROM. */
    sizable = (smallWanted || showAs == SH_WINDOW) ? TRUE : FALSE;
    ta.ta_Name = (STRPTR)"topaz.font"; ta.ta_YSize = 8; ta.ta_Style = 0; ta.ta_Flags = FPF_ROMFONT;
    if (!topaz) topaz = OpenFont(&ta);
    f = GfxBase->DefaultFont;
    UseFont(f);
    top = s->BarHeight + 1;
    bars = s->WBorTop + s->Font->ta_YSize + 1 + (sizable ? 10 + thicker : s->WBorBottom);
    if ((f->tf_Flags & FPF_PROPORTIONAL) || 75 * fw + 38 > s->Width
        || WindowHeight(bars, 12, fh + 4, FALSE) > s->Height) {
        if (!topaz) return FALSE;
        f = topaz;
        UseFont(f);
    }
    minW = 34 * fw + 22;
    minH = WindowHeight(bars, 2, fh + 1, FALSE) + 6;

    if (sizable) {
        PlaceWindow(s, bars, smallWanted, p);
        PlaceWindow(s, bars, !smallWanted, q);   /* the other size, for the zoom gadget */
        for (i = 0; i < 4; i++) zoom[i] = (WORD)q[i];
    } else {
        /* all of the screen, but for its title bar where there is room */
        p[0] = 0;
        p[1] = WindowHeight(bars, 12, fh + 4, FALSE) <= s->Height - top ? top : 0;
        p[2] = s->Width;
        p[3] = s->Height - p[1];
    }

    memset(&nw, 0, sizeof nw);
    nw.LeftEdge = (WORD)p[0]; nw.TopEdge = (WORD)p[1];
    nw.Width = (WORD)p[2]; nw.Height = (WORD)p[3];
    nw.DetailPen = nw.BlockPen = 0xFF;
    nw.IDCMPFlags = IDCMP_CLOSEWINDOW | IDCMP_MOUSEBUTTONS | IDCMP_RAWKEY | IDCMP_INTUITICKS | IDCMP_MENUPICK
                  | IDCMP_NEWSIZE | IDCMP_REFRESHWINDOW | IDCMP_INACTIVEWINDOW;
    nw.Flags = WFLG_CLOSEGADGET | WFLG_SMART_REFRESH | (own ? 0 : WFLG_DRAGBAR | WFLG_DEPTHGADGET)
             | (quiet ? 0 : WFLG_ACTIVATE) | (sizable ? WFLG_SIZEGADGET | WFLG_SIZEBBOTTOM : 0);
    nw.Title = (UBYTE *)"whdsync " APP_RELEASE;
    nw.MinWidth = minW; nw.MinHeight = minH;
    nw.MaxWidth = nw.MaxHeight = (UWORD)~0;
    nw.Type = own ? CUSTOMSCREEN : WBENCHSCREEN;
    nw.Screen = own ? s : NULL;
    if (v36) {
        struct TagItem tags[4];
        int n = 0;
        if (!own) { tags[n].ti_Tag = WA_PubScreen; tags[n++].ti_Data = (ULONG)pubScreen; }
        if (sizable) { tags[n].ti_Tag = WA_Zoom; tags[n++].ti_Data = (ULONG)zoom; }
        tags[n].ti_Tag = WA_NewLookMenus; tags[n++].ti_Data = TRUE;       /* before 3.0: not looked at */
        tags[n].ti_Tag = TAG_DONE; tags[n].ti_Data = 0;
        win = OpenWindowTagList(&nw, tags);
    } else {
        win = OpenWindow(&nw);
    }
    if (!win) return FALSE;
    SetFont(win->RPort, f);
    MakeMenus(s, menuPen);
    Layout();
    for (i = 0; i < MENU_ITEMS; i++) menuItem[i].Flags = MenuFlags(i);
    SetMenuStrip(win, menu);
    if (sizable && small && !smallWanted && win->Height < fullH && fullH <= s->Height && !again) {
        /* a border thicker than was reckoned with: once more, with room for that */
        thicker += fullH - win->Height;
        sizable = FALSE;                         /* (this place is not to be kept) */
        CloseWin();
        again = TRUE;
        ok = OpenWin();
        again = FALSE;
        return ok;
    }
    return TRUE;
}

/* As was asked for, or if that can't be, in the simplest way there is */
static BOOL OpenBest(void)
{
    if (OpenWin()) return TRUE;
    CloseWin();
    if (showAs == SH_OWN && !smallWanted) {
        SetStatus("That screen could not be opened. Choose another resolution.");
        AddLog("whdsync's own screen could not be opened, so it is on the Workbench.");
        AddLog("Another resolution can be chosen in the menu \"Window\".");
        showAs = SH_FULL;
        if (OpenWin()) return TRUE;
        CloseWin();
    }
    if (!smallWanted) {
        smallWanted = TRUE;                      /* the least memory */
        if (OpenWin()) return TRUE;
        CloseWin();
    }
    return FALSE;
}

/* ---------------------------------------------------- in the background */
/* An icon on the Workbench (2.0 and later, with the Workbench running), or
   else a small window that shows how far things are. */
static struct MsgPort *iconPort = NULL;
static struct DiskObject *iconImage = NULL;
static struct AppIcon *icon = NULL;
static const char *iconText = NULL;
static struct Window *tiny = NULL;
static char tinyText[LINE_SIZE];
static int tinyPct = 0;
static BOOL worked = FALSE;            /* something went on while it was hidden */

static const char *IconText(void)
{
    if (overlay == OV_ASK) return "whdsync: a question";
    if (runState == 2) return "whdsync: copying";
    if (runState == 1) return "whdsync: working";
    return worked ? "whdsync: finished" : "whdsync";
}

static void TakeAppIcon(void)
{
    struct Message *m;
    if (v36 && icon) RemoveAppIcon(icon);
    icon = NULL;
    while (iconPort && (m = GetMsg(iconPort)) != NULL) ReplyMsg(m);
}

static void PutAppIcon(void)
{
    if (!v36) return;
    /* Without a Workbench nobody would show the icon: then the small window */
    if (!FindTask((STRPTR)"Workbench")) return;
    if (!WorkbenchBase) WorkbenchBase = OpenLibrary((STRPTR)"workbench.library", 36);
    if (!IconBase) IconBase = OpenLibrary((STRPTR)"icon.library", 36);
    if (!WorkbenchBase || !IconBase) return;
    if (!iconPort) iconPort = MakePort();
    if (!iconPort) return;
    if (!iconImage) {
        /* this program's own icon; not when it is on the disk of a Pi that
           doesn't answer */
        if (!piDeaf) iconImage = GetDiskObject((STRPTR)fProgram);
        if (!iconImage) iconImage = GetDefDiskObject(WBTOOL);
        if (!iconImage) return;
        iconImage->do_Type = 0;
        iconImage->do_CurrentX = iconImage->do_CurrentY = NO_ICON_POSITION;
    }
    iconText = IconText();
    icon = AddAppIconA(0, 0, (UBYTE *)iconText, iconPort, 0, iconImage, NULL);
}

static void DrawTiny(void)
{
    struct RastPort *rp = tiny->RPort;
    int x = tiny->BorderLeft + 4, y = tiny->BorderTop + 3, n = (tiny->Width - tiny->BorderLeft - tiny->BorderRight - 8) / 8;
    int len = (int)strlen(statusText), i, w = n * 8, done = barPct > 0 ? (int)((long)w * barPct / 100) : 0;
    CopyStr(tinyText, statusText, sizeof tinyText);
    tinyPct = barPct;
    if (topaz) SetFont(rp, topaz);
    SetAPen(rp, 1);
    SetBPen(rp, 0);
    SetDrMd(rp, JAM2);
    Move(rp, x, y + 6);
    Text(rp, (STRPTR)statusText, len < n ? len : n);
    for (i = len; i < n; i++) Text(rp, (STRPTR)" ", 1);
    SetAPen(rp, 3);
    if (done > 0) RectFill(rp, x, y + 11, x + done - 1, y + 16);
    SetAPen(rp, 0);
    if (done < w) RectFill(rp, x + done, y + 11, x + w - 1, y + 16);
    SetAPen(rp, 1);
    RectFill(rp, x, y + 17, x + w - 1, y + 17);
}

static void OpenTiny(void)
{
    static struct Screen wb;
    struct NewWindow nw;
    if (!GetScreenData((APTR)&wb, sizeof wb, WBENCHSCREEN, NULL)) return;
    memset(&nw, 0, sizeof nw);
    nw.Width = 320;
    nw.Height = wb.WBorTop + wb.Font->ta_YSize + 1 + wb.WBorBottom + 23;
    if (nw.Width > wb.Width) nw.Width = wb.Width;
    nw.LeftEdge = wb.Width - nw.Width;
    nw.TopEdge = wb.Height - nw.Height;
    nw.DetailPen = nw.BlockPen = 0xFF;
    nw.IDCMPFlags = IDCMP_MOUSEBUTTONS;
    nw.Flags = WFLG_DRAGBAR | WFLG_DEPTHGADGET | WFLG_SMART_REFRESH | WFLG_NOCAREREFRESH;
    nw.Title = (UBYTE *)"whdsync: click inside to open";
    nw.Type = WBENCHSCREEN;
    tiny = OpenWindow(&nw);
    if (tiny) DrawTiny();
}

static BOOL Hide(void)
{
    if (hidden) return TRUE;
    worked = runState != 0 ? TRUE : FALSE;
    PutAppIcon();
    if (!icon) OpenTiny();
    if (!icon && !tiny) return FALSE;
    CloseWin();
    hidden = TRUE;
    return TRUE;
}

static void EndHide(void)
{
    TakeAppIcon();
    if (tiny) CloseWindow(tiny);
    tiny = NULL;
    hidden = FALSE;
}

/* What the icon says, or the small window; and whether it was clicked */
static void HiddenTick(void)
{
    struct Message *m;
    if (!hidden) return;
    if (runState != 0) worked = TRUE;
    while (iconPort && (m = GetMsg(iconPort)) != NULL) { ReplyMsg(m); wantShow = D_BACK; }
    while (tiny && (m = GetMsg(tiny->UserPort)) != NULL) {
        UWORD code = ((struct IntuiMessage *)m)->Code;
        ReplyMsg(m);
        if (code == SELECTDOWN) wantShow = D_BACK;
    }
    if (tiny && (tinyPct != barPct || strcmp(tinyText, statusText))) DrawTiny();
    if (icon && IconText() != iconText) { TakeAppIcon(); PutAppIcon(); if (!icon) OpenTiny(); }
}

/* ------------------------------------------------- from one to another */
static BOOL Show(void)
{
    if (!OpenBest()) return FALSE;
    EndHide();
    SetV(cyShow, showAs);
    if (overlay == OV_DROP) overlay = OV_NONE;
    if (small && overlay != OV_NONE) wantShow = D_BIG;
    DrawAll();
    RedrawOverlay();
    UpdateMenus();
    return TRUE;
}

static void Reopen(void)
{
    CloseWin();
    if (Show() || Hide()) return;
    Fail("There is not enough memory for the window of whdsync.", "It stops now. The next run carries on where it left off.");
    forceQuit = wantQuit = TRUE;
    if (runState == 2) stopAsked = TRUE;
}

/* Up from the background, because there is something to ask: without taking
   the keyboard from what is being typed elsewhere. */
static BOOL ComeBack(void)
{
    if (!hidden) return FALSE;
    quiet = TRUE;
    Show();
    quiet = FALSE;
    return win ? TRUE : FALSE;
}

static void SmallWindow(BOOL on)
{
    smallWanted = on;
    Reopen();
}

/* What wantShow asks for. Not done where it is asked for: that is mostly in
   the middle of dealing with a message of the very window that goes. */
static void ChangeShow(void)
{
    int d = wantShow;
    wantShow = D_NONE;
    if (overlay == OV_DROP) CloseOverlay();
    if ((d == D_OWN || d == D_MODE || d == D_SMALL) && overlay != OV_NONE) d = D_NONE;
    switch (d) {
    case D_HIDE:
        if (!Hide()) SetStatus("Neither an icon nor a small window could be opened.");
        break;
    case D_BACK:
        if (hidden) Show();
        break;
    case D_SMALL: SmallWindow(TRUE); break;
    case D_BIG:   if (win) SmallWindow(FALSE); break;
    case D_OWN: case D_MODE:
        if ((d == D_MODE || prefScreen[2] <= 0) && !ChooseMode()) break;
        /* fall through */
    case D_WINDOW: case D_FULL:
        prefShow = showAs = d == D_WINDOW ? SH_WINDOW : d == D_FULL ? SH_FULL : SH_OWN;
        smallWanted = FALSE;
        Reopen();
        break;
    }
    SetV(cyShow, showAs);
    UpdateMenus();
}

/* ------------------------------------------ the messages of the window */
/* A click or key for whatever is in front of the page */
static void OverlayClick(int mx, int my)
{
    int i;
    if (overlay == OV_DROP) DropDone(DropAt(mx, my));
    else if (overlay == OV_PICK) PickClick(mx, my);
    else if (overlay == OV_ASK) {
        for (i = 0; i < askN; i++)
            if (mx >= askBX[i] && mx < askBX[i] + askBW[i] && my >= askBY && my < askBY + fh + 6) {
                DrawAskButton(i, TRUE);
                askAnswer = i;
            }
    }
}

static void WindowMessages(void)
{
    struct IntuiMessage *im;
    while (win && (im = (struct IntuiMessage *)GetMsg(win->UserPort)) != NULL) {
        ULONG cls = im->Class;
        UWORD code = im->Code, qual = im->Qualifier;
        int mx = im->MouseX, my = im->MouseY;
        APTR dead = cls == IDCMP_RAWKEY && im->IAddress ? *(APTR *)im->IAddress : NULL;
        ReplyMsg((struct Message *)im);
        switch (cls) {
        case IDCMP_CLOSEWINDOW:
            wantQuit = TRUE;
            if (runState == 2) stopAsked = TRUE;
            break;
        case IDCMP_MOUSEBUTTONS:
            HideTip();
            hoverTicks = -10;                    /* no tooltip right after a click */
            if (code == SELECTDOWN) {
                if (overlay != OV_NONE) OverlayClick(mx, my);
                else Click(mx, my, (qual & (IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT)) ? TRUE : FALSE);
            } else if (code == SELECTUP) {
                /* press, slide to a line of the list and let go: also a choice */
                if (overlay == OV_DROP) { int i = DropAt(mx, my); if (i >= 0 && i != dropFor->val) DropDone(i); }
                else if (overlay == OV_NONE) Release(mx, my);
            }
            break;
        case IDCMP_INTUITICKS:
            Tick(mx, my);
            break;
        case IDCMP_RAWKEY:
            if (!(code & 0x80)) {
                struct InputEvent ie;
                UBYTE out[8];
                int n = 0;
                memset(&ie, 0, sizeof ie);
                ie.ie_Class = IECLASS_RAWKEY;
                ie.ie_Code = code;
                ie.ie_Qualifier = qual & ~(IEQUALIFIER_LCOMMAND | IEQUALIFIER_RCOMMAND);
                ie.ie_EventAddress = dead;
                if (ConsoleDevice) n = (int)RawKeyConvert(&ie, (STRPTR)out, sizeof out, NULL);
                Key(code, n == 1 ? out[0] : 0, qual);
            }
            break;
        case IDCMP_INACTIVEWINDOW:
            HideTip();
            hover = NULL;
            break;
        case IDCMP_NEWSIZE:
            HideTip();
            held = NULL;
            if (overlay == OV_DROP) overlay = OV_NONE;
            Layout();
            DrawAll();
            /* a question has to stay readable */
            if (overlay != OV_NONE && small) wantShow = D_BIG;
            RedrawOverlay();
            UpdateMenus();
            break;
        case IDCMP_MENUPICK:
            HideTip();
            while (code != MENUNULL) {
                struct MenuItem *it = ItemAddress(menu, code);
                if (!it) break;
                code = it->NextSelect;
                MenuDo(menuDef[it - menuItem].act);
            }
            UpdateMenus();
            break;
        case IDCMP_REFRESHWINDOW:
            BeginRefresh(win);
            EndRefresh(win, TRUE);
            if (overlay != OV_DROP) { DrawAll(); RedrawOverlay(); }
            break;
        }
    }
}

/* Everything that can happen goes through here, also while a question or a
   list is open, and during a copy (wait FALSE: look, and come straight
   back). */
static BOOL HandleEvents(BOOL wait)
{
    if (wait && wantShow == D_NONE) {
        ULONG got = Wait((win ? 1UL << win->UserPort->mp_SigBit : 0) | (iconPort ? 1UL << iconPort->mp_SigBit : 0)
                       | (tiny ? 1UL << tiny->UserPort->mp_SigBit : 0) | (1UL << timerPort->mp_SigBit)
                       | ConSignals() | SIGBREAKF_CTRL_C);
        if (got & SIGBREAKF_CTRL_C) wantQuit = TRUE;
    }
    RunPackets();
    if (timerPending && CheckIO((struct IORequest *)timerReq)) {
        WaitIO((struct IORequest *)timerReq);
        timerPending = FALSE;
        AnswerWaits();
        if (runState == 1) RunTick();
        if (runState == 1 || AnyBusy()) StartTimer();
    }
    WindowMessages();
    HiddenTick();
    if (wantShow != D_NONE) ChangeShow();
    FlushViews();
    return TRUE;
}

/* ================================================================== */
/* Start and finish                                                    */
/* ================================================================== */
/* Ends a run that is still going, before leaving: 10 seconds to finish
   tidily, a few more once it is cut off, and then the window goes anyway. */
static void EndRunFirst(void)
{
    long started = ElapsedSeconds();
    if (!stopAt) StopRun();
    while (runState == 1 && !RunOver()) {
        StartTimer();
        HandleEvents(TRUE);
        if (!cutAt && ElapsedSeconds() >= started + 10) StopRun();
    }
    if (RunOver()) FinishRun();
}

/* With the window closed. A run that was let go of still has our console, and
   the process that started it runs our code; so this program stays, unseen,
   until they have gone. Mostly that is at once. */
static void Linger(void)
{
    int i, ticks = 0;
    cur = NULL;
    while (AnyBusy()) {
        StartTimer();
        Wait(ConSignals() | (1UL << timerPort->mp_SigBit));
        RunPackets();
        if (timerPending && CheckIO((struct IORequest *)timerReq)) {
            WaitIO((struct IORequest *)timerReq);
            timerPending = FALSE;
            /* "--stop" gets a quarter of a minute to do its work */
            if (++ticks == 60) for (i = 0; i < CONS; i++) con[i].key = 3;
            AnswerWaits();
        }
    }
    RunPackets();
}

static BOOL ConfirmQuit(void)
{
    if (forceQuit) {
        copyAfterRun = FALSE;
        if (runState == 1) EndRunFirst();
        return TRUE;
    }
    if (runState == 1) {
        if (Ask("_Stop it and quit|_Keep going",
                    "A run is still going on the Pi. Closing this window\n"
                    "stops it; the next run carries on where it left off.") != 1) return FALSE;
        copyAfterRun = FALSE;
        EndRunFirst();
    }
    if (AnySettingChanged()) {
        long r = Ask("_Save and quit|_Quit without saving|_Cancel",
                         "Some settings have changed but are not saved yet.");
        if (r == 1) return SaveConf();
        return r == 2 ? TRUE : FALSE;
    }
    return TRUE;
}

/* 1.3 has no PROGDIR:. Makes the drawer this program was started from the
   current one; returns the one that was, to put back. */
static BPTR oldDir = 0, ownDir = 0;

static void GoHome(int argc, char **argv)
{
    static char dir[PATH_SIZE];
    int n;
    if (v36) return;
    if (argc == 0) {                             /* from Workbench */
        struct WBStartup *wb = (struct WBStartup *)argv;
        if (wb && wb->sm_NumArgs > 0 && wb->sm_ArgList[0].wa_Lock) ownDir = DupLock(wb->sm_ArgList[0].wa_Lock);
    } else if (argv && argv[0]) {
        CopyStr(dir, argv[0], sizeof dir);
        for (n = (int)strlen(dir); n > 0 && dir[n - 1] != '/' && dir[n - 1] != ':'; n--) ;
        dir[n] = 0;
        if (n > 1 && dir[n - 1] == '/') dir[n - 1] = 0;
        if (n) ownDir = Lock((STRPTR)dir, ACCESS_READ);
    }
    if (ownDir) oldDir = CurrentDir(ownDir);
}

/* For when there is no window to say it in. AutoRequest has been there since
   the first Kickstart. */
static void Fail(const char *a, const char *b)
{
    static struct IntuiText line1, line2, ok;
    line1.FrontPen = line2.FrontPen = ok.FrontPen = 1;
    line1.LeftEdge = line2.LeftEdge = 14;
    line1.TopEdge = 8;
    line2.TopEdge = 20;
    line1.IText = (UBYTE *)a;
    line2.IText = (UBYTE *)b;
    line1.NextText = &line2;
    ok.LeftEdge = 6;
    ok.TopEdge = 3;
    ok.IText = (UBYTE *)"OK";
    AutoRequest(NULL, &line1, NULL, &ok, 0, 0, 500, 72);
}

static int Run(void)
{
    char drive[36];
    BOOL away;
    LoadPrefs();
    SetConfPaths();
    LoadConf();
    advanced = prefMode ? TRUE : FALSE;
    page = advanced ? P_TASK : P_BUILD;
    BuildUI();
    NavList();
    if (prefShow >= 0) showAs = (int)prefShow;
    if (!SetupTimer() || !OpenBest()) {
        Fail("whdsync could not open its window. It needs a", "Workbench screen of 640 x 200 or more, and memory.");
        return 20;
    }
    conReq.io_Message.mn_Length = sizeof conReq;
    if (OpenDevice((STRPTR)"console.device", (ULONG)-1, (struct IORequest *)&conReq, 0) == 0)
        ConsoleDevice = conReq.io_Device;
    RefreshTaskPage();
    UpdateButtons();
    AddLog("Ready. Choose what to build and press Start.");
    away = (DriveName(drive, sizeof drive) && !NameThere(drive)) ? TRUE : FALSE;
    if (!NameThere(fConf)) {
        page = P_SETUP;
        AddLog("The Pi's drive is not mounted yet, so the usual settings are shown. Press \"Mount Pi\".");
    } else if (!confFound) AddLog("There is no retroplay.conf in the whdsync folder yet, so the usual values are shown.");
    if (!prefsFound) {
        page = P_SETUP;
        SetStatus("First time? Check the lines about the Pi, then press \"Mount Pi\".");
    } else SetStatus(!away ? "Ready" : "The Pi's drive is not mounted yet. Press \"Mount Pi\".");
    SetV(cyShow, showAs);
    DrawAll();
    UpdateMenus();
    /* The drive is not there yet: Status, which offers to mount it first */
    if (away) DoAction(ID_STATUS);
    if (lookDue && runState == 0) FirstLook();
    for (;;) {
        HandleEvents(TRUE);
        if (RunOver()) FinishRun();
        if (lookDue && runState == 0 && !wantQuit) FirstLook();
        if (wantQuit) {
            wantQuit = FALSE;
            if (ConfirmQuit()) break;
            restartNow = FALSE;
        }
    }
    if (!piDeaf) SavePrefs();
    return 0;
}

int main(int argc, char **argv)
{
    int rc = 20;
    IntuitionBase = (struct IntuitionBase *)OpenLibrary((STRPTR)"intuition.library", 33);
    GfxBase = (struct GfxBase *)OpenLibrary((STRPTR)"graphics.library", 33);
    if (IntuitionBase && GfxBase) {
        v36 = ((struct Library *)IntuitionBase)->lib_Version >= 36
           && ((struct Library *)DOSBase)->lib_Version >= 36 ? TRUE : FALSE;
#ifdef TEST_AS_V34
        v36 = FALSE;                             /* take the 1.3 way everywhere */
#endif
        SetPaths();
        GoHome(argc, argv);
        rc = Run();
        CloseWin();
        EndHide();
        FreePort(iconPort);
        if (iconImage) FreeDiskObject(iconImage);
        if (topaz) CloseFont(topaz);
        if (ConsoleDevice) CloseDevice((struct IORequest *)&conReq);
        Linger();
        CleanupTimer();
        FreeCons();
        FreeChild();
        FreeLog();
        if (AslBase) CloseLibrary(AslBase);
        if (IconBase) CloseLibrary(IconBase);
        if (WorkbenchBase) CloseLibrary(WorkbenchBase);
        StartAgain();
        if (ownDir) { CurrentDir(oldDir); UnLock(ownDir); }
    }
    if (GfxBase) CloseLibrary((struct Library *)GfxBase);
    if (IntuitionBase) CloseLibrary((struct Library *)IntuitionBase);
    return rc;
}
