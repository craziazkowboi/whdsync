/* Runs a314_retroplay_gui.c's own code on the build machine, with a fake
   AmigaDOS underneath (files map to the current folder) and no window. Used
   by tests/run_tests.sh, which compiles it against amiga_stub.h:
       harness <scenario>     exit 0 = every check in it passed
   PROGDIR: is the current folder, so run it inside a scratch folder that
   holds the retroplay.conf to work on. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <dirent.h>
#include <utime.h>
#include <unistd.h>
#define timeval amiga_timeval      /* the system has one of its own */
#define main gui_main
#include "a314_retroplay_gui.c"
#undef main

static struct RootNode root; static struct DosInfo info; static struct DosLibrary dosLib;
struct DosLibrary *DOSBase = &dosLib;
static BPTR volume(int pi) { static struct DeviceList v[2]; static char *n[2]; if (!n[pi]) { n[pi] = (char *)calloc(1, 16); strcpy(n[pi] + 1, pi ? "PiDisk" : "Work"); n[pi][0] = (char)strlen(n[pi] + 1); v[pi].dl_Name = MKBADDR(n[pi]); } return MKBADDR(&v[pi]); }
/* the list of drives, disks and assigns DOS keeps */
static struct DeviceNode *lastDrive; static struct MsgPort ports[16]; static int nPorts = 0;
static void drive(const char *name) {
    struct DeviceNode *n = (struct DeviceNode *)calloc(1, sizeof *n); struct DeviceList *d = (struct DeviceList *)n;
    lastDrive = n; n->dn_Task = &ports[nPorts++ % 16];
    char *b = (char *)calloc(1, 40);
    b[0] = (char)strlen(name); strcpy(b + 1, name);
    d->dl_Name = MKBADDR(b); d->dl_Next = info.di_DevInfo; info.di_DevInfo = MKBADDR(d);
    root.rn_Info = MKBADDR(&info); dosLib.dl_Root = &root;
}
/* ...one with a filesystem of its own: 0x50465303 is PFS3, and so on */
static ULONG fsEnv[8][20]; static struct FileSysStartupMsg fsMsg[8]; static int nFs = 0;
static void fsdrive(const char *name, ULONG type) {
    drive(name); fsEnv[nFs][0] = 16; fsEnv[nFs][16] = type; fsMsg[nFs].fssm_Environ = MKBADDR(fsEnv[nFs]); lastDrive->dn_Startup = MKBADDR(&fsMsg[nFs]); nFs++;
}
/* ...and the disk in it, formatted as type */
static void disk(const char *name, ULONG type) { struct MsgPort *p = lastDrive->dn_Task; drive(name); lastDrive->dn_Task = p; lastDrive->dn_Type = DLT_VOLUME; ((struct DeviceList *)lastDrive)->dl_DiskType = type; }
static struct MsgPort *portOf(const char *n) {
    struct DeviceNode *d; for (d = (struct DeviceNode *)BADDR(info.di_DevInfo); d; d = (struct DeviceNode *)BADDR(d->dn_Next)) { char *b = (char *)BADDR(d->dn_Name); if (!strncmp(n, b + 1, b[0]) && n[(int)b[0]] == ':') return d->dn_Task; } return NULL;
}
static int cutNames = 0;     /* FF: is a real original FFS drive, which keeps 30 */
static void mapname(const char *in, char *out) {
    if (!strncmp(in, "PROGDIR:", 8)) sprintf(out, "./%s", in + 8);
    else if (!strncmp(in, "Short:", 6)) {       /* a drive that cuts names off after 31 */
        int n = 0; char *o = out + 6; strcpy(out, "Short:");
        for (in += 6; *in; in++) { if (*in == '/') n = 0; else if (++n > 31) continue; *o++ = *in; }
        *o = 0;
    } else if (cutNames && !strncmp(in, "FF:", 3)) {
        int n = 0; char *o = out + 3; strcpy(out, "FF:");
        for (in += 3; *in; in++) { if (*in == '/') n = 0; else if (++n > cutNames) continue; *o++ = *in; }
        *o = 0;
    } else strcpy(out, in);
}
static LONG ioErr = 0; static long room = -1;       /* bytes the drive still takes; -1 plenty */
/* ---- fake DOS on stdio ---- */
BPTR Open(STRPTR n, LONG mode) { char p[512];
  if (!strcmp((char *)n, "NIL:")) return MKBADDR(calloc(1, sizeof(struct FileHandle)));
  mapname((char *)n, p);
  if (mode == MODE_OLDFILE && !strncmp(p, "PI0:", 4)) {   /* a314fs.py: open(path, 'r+b') */
    struct stat st; if (stat(p, &st) != 0 || !(st.st_mode & 0200)) { ioErr = 205; return 0; } }
  return (BPTR)fopen(p, mode == MODE_OLDFILE ? "r" : "w"); }
LONG Close(BPTR f) { return fclose((FILE *)f) == 0; }
LONG Read(BPTR f, APTR b, LONG n) { return (LONG)fread(b, 1, n, (FILE *)f); }
LONG Write(BPTR f, APTR b, LONG n) { if (room >= 0 && runState == 2) { if (n > room) { ioErr = ERROR_DISK_FULL; return -1; } room -= n; }
  return (LONG)fwrite(b, 1, n, (FILE *)f); }
LONG DeleteFile(STRPTR n) { char p[512]; mapname((char *)n, p); return remove(p) == 0; }
LONG Rename(STRPTR a, STRPTR b) { char p[512], q[512]; struct stat st; mapname((char *)a, p); mapname((char *)b, q);
  if (stat(q, &st) == 0) return 0;            /* AmigaDOS: never overwrites */
  return rename(p, q) == 0; }
/* A lock knows its path, for the way up. Two disks: the Amiga's, and the Pi's */
struct NamedLock { struct FileLock fl; char path[512]; };
static BPTR lockOn(const char *n) { struct NamedLock *l = (struct NamedLock *)calloc(1, sizeof *l);
  strcpy(l->path, n); l->fl.fl_Volume = volume(!strncmp(n, "PI0:", 4)); return MKBADDR(l); }
BPTR Lock(STRPTR n, LONG m) { char p[512]; struct stat st; mapname((char *)n, p); return stat(p, &st) == 0 ? lockOn((char *)n) : 0; }
void UnLock(BPTR l) { free(BADDR(l)); } BPTR DupLock(BPTR l) { return 0; } BPTR CurrentDir(BPTR l) { return 0; }
BPTR ParentDir(BPTR l) { char p[512], *e; strcpy(p, ((struct NamedLock *)BADDR(l))->path);
  if (!*p || p[strlen(p) - 1] == ':') return 0;
  if ((e = strrchr(p, '/')) != NULL) *e = 0; else if ((e = strchr(p, ':')) != NULL) e[1] = 0; else return 0;
  return lockOn(p); }
static void fillFib(struct FileInfoBlock *f, const char *path) { char p[512]; struct stat st; const char *e;
  mapname(path, p); e = strrchr(p, '/'); if (!e) e = strchr(p, ':'); strcpy((char *)f->fib_FileName, e ? e + 1 : p);
  memset(&st, 0, sizeof st); stat(p, &st); f->fib_DirEntryType = p[strlen(p) - 1] == ':' || S_ISDIR(st.st_mode) ? 2 : -3;
  f->fib_Size = (LONG)st.st_size; f->fib_Date.ds_Days = (LONG)(st.st_mtime / 86400); f->fib_Date.ds_Minute = (LONG)(st.st_mtime % 86400 / 60); f->fib_Date.ds_Tick = (LONG)(st.st_mtime % 60 * 50); }
LONG Examine(BPTR l, struct FileInfoBlock *f) { fillFib(f, ((struct NamedLock *)BADDR(l))->path); f->fib_DiskKey = 0; return 1; }
static const char *breakIn = NULL;                 /* a drawer whose list breaks off */
LONG ExNext(BPTR l, struct FileInfoBlock *f) { const char *top = ((struct NamedLock *)BADDR(l))->path; char p[512]; DIR *d; struct dirent *e; long i = 0;
  mapname(top, p); if (!(d = opendir(p))) { ioErr = 218; return 0; }
  while ((e = readdir(d)) != NULL) { if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
    if (i++ < f->fib_DiskKey) continue;
    if (breakIn && strstr(top, breakIn)) break;
    f->fib_DiskKey = i; snprintf(p, sizeof p, "%s%s%s", top, top[strlen(top) - 1] == ':' ? "" : "/", e->d_name); fillFib(f, p); closedir(d); return 1; }
  ioErr = e ? 218 : ERROR_NO_MORE_ENTRIES; closedir(d); return 0; }
BPTR CreateDir(STRPTR n) { char p[512]; mapname((char *)n, p); return mkdir(p, 0755) == 0 ? lockOn((char *)n) : 0; }
/* icon.library */
static int iconsPut = 0; static struct DiskObject anIcon;
struct DiskObject *GetDefDiskObject(LONG t) { return t == WBDRAWER ? &anIcon : NULL; }
void FreeDiskObject(struct DiskObject *d) { }
LONG PutDiskObject(STRPTR n, struct DiskObject *d) { char p[600], q[600]; FILE *f; sprintf(q, "%s.info", (char *)n); mapname(q, p);
  if (d->do_CurrentX != NO_ICON_POSITION || !(f = fopen(p, "w"))) return 0; fputs("default drawer", f); fclose(f); iconsPut++; return 1; }
LONG SetProtection(STRPTR n, LONG p) { return 1; } LONG IoErr(void) { return ioErr; }
LONG SetFileDate(STRPTR n, struct DateStamp *d) { char p[512]; struct utimbuf t; mapname((char *)n, p);
  t.actime = t.modtime = d->ds_Days * 86400L + d->ds_Minute * 60L + d->ds_Tick / 50; return utime(p, &t) == 0; } LONG SetComment(STRPTR n, STRPTR c) { return 1; }
struct MsgPort *DeviceProc(STRPTR n) { return portOf((char *)n); } ULONG TypeOfMem(APTR a) { return 1; }
static long seconds = 0;      /* the time, as the scenario wants it */
struct DateStamp *DateStamp(struct DateStamp *d) { memset(d, 0, sizeof *d); d->ds_Days = 17897; d->ds_Minute = seconds / 60; d->ds_Tick = seconds % 60 * 50; return d; }
LONG Execute(STRPTR s, BPTR a, BPTR b) { return 0; } LONG SystemTagList(STRPTR c, struct TagItem *t) { return -1; }
static int started = 0;
struct MsgPort *CreateProc(STRPTR n, LONG p, BPTR s, LONG k) { started++; return (struct MsgPort *)&started; }
struct Process *CreateNewProc(struct TagItem *t) { started++; starting = NULL; return (struct Process *)&started; }
/* ---- fake exec: one queue of packets in, one of answers out ---- */
APTR AllocMem(ULONG n, ULONG f) { return calloc(1, n); } void FreeMem(APTR p, ULONG n) { free(p); }
BYTE AllocSignal(LONG n) { return 20; } void FreeSignal(LONG n) {}
static struct Process self; struct Task *FindTask(STRPTR n) { return (struct Task *)&self; }
void Forbid(void) {} void Permit(void) {} void Signal(struct Task *t, ULONG s) {} static ULONG user(void); ULONG Wait(ULONG s) { return user(); }
static struct Con *to = NULL;  /* whose console the packets go to; NULL: the run shown */
static struct Message *inbox[16]; static int nIn = 0, atIn = 0; static struct DosPacket *answered = NULL;
static struct Message *display(struct MsgPort *p);
struct Message *GetMsg(struct MsgPort *p) { struct Message *m = display(p); return m ? m : (to ? to : cur) && p == (to ? to : cur)->port && atIn < nIn ? inbox[atIn++] : NULL; }
void PutMsg(struct MsgPort *p, struct Message *m) { answered = (struct DosPacket *)m->mn_Node.ln_Name; }
void ReplyMsg(struct Message *m) {} struct Message *WaitPort(struct MsgPort *p) { return NULL; }
struct Library *OpenLibrary(STRPTR n, ULONG v) { static struct Library icon; return !strcmp((char *)n, "icon.library") || !strcmp((char *)n, "workbench.library") ? &icon : NULL; } void CloseLibrary(struct Library *l) {}
BYTE OpenDevice(STRPTR n, ULONG u, struct IORequest *r, ULONG f) { return 1; } void CloseDevice(struct IORequest *r) {}
void SendIO(struct IORequest *r) {} struct IORequest *CheckIO(struct IORequest *r) { return NULL; }
BYTE WaitIO(struct IORequest *r) { return 0; } void AbortIO(struct IORequest *r) {}
/* ---- the display: no screen to begin with, and then nothing may be drawn.
   With one (scenario "show") every stroke has to be inside its window. ---- */
static int drew = 0, outside = 0;
static struct TextAttr font8 = { (STRPTR)"topaz.font", 8, 0, 1 }; static struct TextFont topaz8 = { 8, 0, 1, 8, 6 };
static struct FakeScreen { struct Screen s; int open; ULONG id; } wbScreen, ownOne;
static struct FakeWin { struct Window w; struct RastPort rp; struct MsgPort port; int open, x, y; struct Menu *strip; ULONG flags; } fake[8];
static int nFake = 0, noOwn = 0;
static struct { struct MsgPort *port; struct IntuiMessage m; } queue[40]; static int nQueue = 0, atQueue = 0;
static struct FakeWin *on(struct RastPort *r) { int i; for (i = 0; i < 8; i++) if (fake[i].open && r == &fake[i].rp) return &fake[i]; drew++; return NULL; }
void SetAPen(struct RastPort *r, ULONG p) { on(r); } void SetBPen(struct RastPort *r, ULONG p) { on(r); } void SetDrMd(struct RastPort *r, ULONG p) { on(r); }
static void inside(struct FakeWin *f, long x0, long y0, long x1, long y1) { if (f && (x0 < 0 || y0 < 0 || x1 >= f->w.Width || y1 >= f->w.Height || x1 < x0 || y1 < y0)) {
  if (outside++ < 5) printf("    outside: %ld,%ld - %ld,%ld of %d x %d\n", x0, y0, x1, y1, f->w.Width, f->w.Height); } }
void Move(struct RastPort *r, LONG x, LONG y) { struct FakeWin *f = on(r); if (f) { f->x = x; f->y = y; } }
LONG Text(struct RastPort *r, STRPTR s, ULONG n) { struct FakeWin *f = on(r); if (f) { inside(f, f->x, f->y - 6, f->x + 8 * (long)n - 1, f->y + 1); f->x += 8 * n; } return 0; }
void RectFill(struct RastPort *r, LONG a, LONG b, LONG c, LONG d) { inside(on(r), a, b, c, d); }
static void screen(struct FakeScreen *f, int w, int h) { memset(f, 0, sizeof *f); f->s.Width = w; f->s.Height = h; f->s.BarHeight = 10; f->s.WBorTop = 2; f->s.WBorBottom = 2; f->s.Font = &font8; f->s.BitMap.Depth = 2; f->open = 1; }
struct Window *OpenWindow(struct NewWindow *n) { struct FakeWin *f = &fake[nFake++ % 8]; struct FakeScreen *s = n->Type == CUSTOMSCREEN ? &ownOne : &wbScreen;
  if (!s->open) return NULL;
  memset(f, 0, sizeof *f); f->open = 1; f->flags = n->Flags; f->w.LeftEdge = n->LeftEdge; f->w.TopEdge = n->TopEdge; f->w.Width = n->Width; f->w.Height = n->Height; f->w.RPort = &f->rp; f->w.UserPort = &f->port; f->w.WScreen = &s->s;
  f->w.BorderLeft = f->w.BorderRight = 4; f->w.BorderTop = 11; f->w.BorderBottom = n->Flags & WFLG_SIZEGADGET ? 10 : 2;
  if (n->Flags & WFLG_BORDERLESS) f->w.BorderLeft = f->w.BorderTop = 0;
  if (n->LeftEdge < 0 || n->TopEdge < 0 || n->LeftEdge + n->Width > s->s.Width || n->TopEdge + n->Height > s->s.Height) { printf("    a window off the screen: %d,%d %d x %d\n", n->LeftEdge, n->TopEdge, n->Width, n->Height); outside++; return NULL; }
  return &f->w; }
struct Window *OpenWindowTagList(struct NewWindow *n, struct TagItem *t) { return OpenWindow(n); }
void CloseWindow(struct Window *w) { struct FakeWin *f = (struct FakeWin *)w; if (!f->open || f->strip) { puts("    closed twice, or with its menu"); outside++; } f->open = 0; }
static int windows(void) { int i, n = 0; for (i = 0; i < 8; i++) n += fake[i].open; return n; }
struct Screen *OpenScreen(struct NewScreen *n) { return NULL; }
struct Screen *OpenScreenTagList(struct NewScreen *n, struct TagItem *t) { long w = 0, h = 0, id = 0; if (noOwn) return NULL;
  for (; t->ti_Tag; t++) if (t->ti_Tag == SA_Width) w = t->ti_Data; else if (t->ti_Tag == SA_Height) h = t->ti_Data; else if (t->ti_Tag == SA_DisplayID) id = t->ti_Data;
  screen(&ownOne, w, h); ownOne.id = id; return &ownOne.s; }
BOOL CloseScreen(struct Screen *s) { int i; for (i = 0; i < 8; i++) if (fake[i].open && fake[i].w.WScreen == s) return 0; ((struct FakeScreen *)s)->open = 0; return 1; }
/* the modes: one of no monitor in particular, a small one, HAM, and two that will do */
static const struct { ULONG id; int w, h; ULONG f; const char *n; } dm[5] = { { 0x8000, 640, 256, 0, "default" }, { 0x21000, 320, 256, 0, "PAL:Low Res" },
  { 0x29800, 640, 256, 8, "PAL:High Res HAM" }, { 0x29000, 640, 256, 0, "PAL:High Res" }, { 0x50001000, 1024, 768, 0, "RTG:1024x768" } };
ULONG NextDisplayInfo(ULONG id) { int i; for (i = 0; i < 5; i++) if (dm[i].id == id) return i < 4 ? dm[i + 1].id : (ULONG)INVALID_ID; return dm[0].id; }
ULONG GetDisplayInfoData(APTR h, UBYTE *b, ULONG n, ULONG t, ULONG id) { int i; for (i = 0; dm[i].id != id; i++) ; memset(b, 0, n);
  if (t == DTAG_DISP) ((struct DisplayInfo *)b)->PropertyFlags = dm[i].f;
  else if (t == DTAG_DIMS) { ((struct DimensionInfo *)b)->MaxDepth = 8; ((struct DimensionInfo *)b)->Nominal.MaxX = dm[i].w - 1; ((struct DimensionInfo *)b)->Nominal.MaxY = dm[i].h - 1; }
  else strcpy((char *)b, dm[i].n); return n; }
LONG GetVPModeID(struct ViewPort *v) { return 0x29000; } void Delay(LONG t) {}
BOOL SetMenuStrip(struct Window *w, struct Menu *m) { ((struct FakeWin *)w)->strip = m; return 1; } void ClearMenuStrip(struct Window *w) { ((struct FakeWin *)w)->strip = NULL; }
struct MenuItem *ItemAddress(struct Menu *m, ULONG n) { struct MenuItem *i; long k; for (k = n & 31; k > 0; k--) m = m->NextMenu; for (i = m->FirstItem, k = n >> 5 & 63; k > 0; k--) i = i->NextItem; return i; }
LONG IntuiTextLength(struct IntuiText *t) { return 8 * (long)strlen((char *)t->IText); } BOOL WindowLimits(struct Window *w, LONG a, LONG b, ULONG c, ULONG d) { return 1; }
static char appIcon[40]; static int appIcons = 0, noIcons = 0; static struct MsgPort *appPort;
struct AppIcon *AddAppIconA(ULONG i, ULONG u, UBYTE *t, struct MsgPort *p, BPTR l, struct DiskObject *d, struct TagItem *g) { if (noIcons) return NULL; strcpy(appIcon, (char *)t); appIcons++; appPort = p; return (struct AppIcon *)appIcon; }
BOOL RemoveAppIcon(struct AppIcon *i) { appIcons--; return 1; }
struct DiskObject *GetDiskObject(STRPTR n) { return &anIcon; }
static struct Message *display(struct MsgPort *p) { return atQueue < nQueue && queue[atQueue].port == p ? &queue[atQueue++].m.ExecMessage : NULL; }
/* something the user does: a message for the window open now */
static void does(ULONG cls, int code, int x, int y) { if (atQueue == nQueue) atQueue = nQueue = 0; memset(&queue[nQueue], 0, sizeof queue[0]);
  queue[nQueue].port = win ? win->UserPort : tiny ? tiny->UserPort : appPort; queue[nQueue].m.Class = cls; queue[nQueue].m.Code = code; queue[nQueue].m.MouseX = x; queue[nQueue].m.MouseY = y; nQueue++; }
static void picks(int act) { int i; for (i = 0; menuDef[i].act != act; i++) ; does(IDCMP_MENUPICK, menuDef[i].in | (i - (menuDef[i].in ? 6 : 0)) << 5, 0, 0); for (i = 0; i < MENU_ITEMS; i++) menuItem[i].NextSelect = MENUNULL; HandleEvents(FALSE); }
static void resize(int w, int h) { win->Width = w; win->Height = h; does(IDCMP_NEWSIZE, 0, 0, 0); HandleEvents(FALSE); }
/* what the user does while a list or a question is open: called where the program waits */
static int choice = 0, seen[2], shrink = 0, hideIt = 0, waits = 0; static char seenRow[PICK_NAME];
static ULONG user(void) {
  if (++waits > 2000) { puts("  FAIL it waits for ever"); exit(1); }
  if (!win) { if (hidden) does(0, 0, 0, 0); return 0; }
  if (overlay == OV_PICK) { seen[0] = pickN; if (choice >= 0) strcpy(seenRow, pickList + choice * PICK_NAME);
    if (choice < 0) does(IDCMP_MOUSEBUTTONS, SELECTDOWN, pickBX[2] + 2, pickBY + 2); else does(IDCMP_MOUSEBUTTONS, SELECTDOWN, ovX + 20, ovY + 2 * fh + 21 + choice * (fh + 2)); }
  else if (overlay == OV_ASK) { if (shrink) { shrink = 0; win->Width = minW; win->Height = minH; does(IDCMP_NEWSIZE, 0, 0, 0); return 0; }
    if (hideIt) { hideIt = 0; wantShow = D_HIDE; return 0; }
    seen[1]++; does(IDCMP_MOUSEBUTTONS, SELECTDOWN, askBX[choice] + 2, askBY + 2); }
  return 0; }
static UWORD fakePens[12] = { 0, 1, 1, 2, 1, 3, 1, 0, 2, 1, 2, 1 }; static struct DrawInfo fakeInfo = { 12, fakePens };
struct TextFont *OpenFont(struct TextAttr *t) { return &topaz8; } void CloseFont(struct TextFont *f) {} LONG SetFont(struct RastPort *r, struct TextFont *f) { return 0; }
void SetWindowTitles(struct Window *w, UBYTE *a, UBYTE *b) {} void BeginRefresh(struct Window *w) {} void EndRefresh(struct Window *w, LONG l) {}
BOOL AutoRequest(struct Window *w, struct IntuiText *a, struct IntuiText *b, struct IntuiText *c, ULONG d, ULONG e, ULONG f, ULONG g) { return 0; }
LONG GetScreenData(APTR a, ULONG n, ULONG t, struct Screen *s) { if (!wbScreen.open) return 0; memcpy(a, &wbScreen.s, n); return 1; } struct Screen *LockPubScreen(STRPTR n) { return wbScreen.open ? &wbScreen.s : NULL; } void UnlockPubScreen(STRPTR n, struct Screen *s) {}
struct DrawInfo *GetScreenDrawInfo(struct Screen *s) { return &fakeInfo; } void FreeScreenDrawInfo(struct Screen *s, struct DrawInfo *d) {}
static struct ScreenModeRequester aslMode; static int aslSays = 0;
APTR AllocAslRequest(ULONG t, struct TagItem *g) { return t == ASL_ScreenModeRequest ? &aslMode : NULL; } void FreeAslRequest(APTR r) {} BOOL AslRequest(APTR r, struct TagItem *t) { return (BOOL)aslSays; }
LONG RawKeyConvert(struct InputEvent *e, STRPTR b, LONG n, APTR k) { return 0; }

/* ---- helpers for the scenarios ---- */
static struct Setting *S(const char *k) { struct Setting *s; for (s = settings; s->key; s++) if (!strcmp(s->key, k)) return s; abort(); }
static void put(struct Widget *w, const char *s) { SetT(w, s); }
static int fails = 0;
static void check(const char *what, int ok) { printf("  %s %s\n", ok ? "PASS" : "FAIL", what); if (!ok) fails++; }
static const char *L(int n) { return logLine[n] + 1; }
static int said(const char *t) { int i; for (i = nLog > 8 ? nLog - 8 : 0; i < nLog; i++) if (strstr(L(i), t)) return 1; return 0; }
static const char *ask(const char *t) { return askText && strstr(askText, t) ? "yes" : NULL; }
static struct StandardPacket pk; static struct MsgPort sender;
static struct DosPacket *send(LONG type, LONG a1, LONG a2, LONG a3) {
  memset(&pk, 0, sizeof pk); pk.sp_Msg.mn_Node.ln_Name = (char *)&pk.sp_Pkt; pk.sp_Pkt.dp_Link = &pk.sp_Msg; pk.sp_Pkt.dp_Port = &sender;
  pk.sp_Pkt.dp_Type = type; pk.sp_Pkt.dp_Arg1 = a1; pk.sp_Pkt.dp_Arg2 = a2; pk.sp_Pkt.dp_Arg3 = a3;
  answered = NULL; nIn = atIn = 0; inbox[nIn++] = &pk.sp_Msg; RunPackets(); return answered; }
static void out(const char *s) { send(ACTION_WRITE, 0, (LONG)s, (LONG)strlen(s)); }
static void over(void) { if (!cur) { check("a run was started", 0); return; } send(ACTION_END, 0, 0, 0); send(ACTION_END, 0, 0, 0); cur->busy = FALSE; if (RunOver()) FinishRun(); }
static void fits(const char *kind, const char *s, int max, int *bad) {
  if (s && (int)strlen(s) > max) { printf("    too long (%d > %d): %s %s\n", (int)strlen(s), max, kind, s); (*bad)++; } }

int main(int argc, char **argv) {
  const char *scenario = argc > 1 ? argv[1] : "";
  setbuf(stdout, NULL);
  char cmd[CMD_SIZE], why[LINE_SIZE];
  int i, bad = 0;
  if (!strcmp(scenario, "mount") || !strcmp(scenario, "copy")) { drive("SYS"); drive("DEVS"); drive("L"); drive("Ram Disk"); drive("RAM"); } else drive("PI0");
  /* most scenarios: a program set up before 0.9.10, in the whdsync folder itself */
  if (strcmp(scenario, "mount") && strcmp(scenario, "suite") && strcmp(scenario, "folder")) { strcpy(prefBase, "PROGDIR:"); prefBuild[0] = 0; strcpy(prefPiScripts, "whdsync"); }
  v36 = TRUE; SetPaths(); LoadPrefs(); SetConfPaths(); LoadConf(); BuildUI(); NavList(); RefreshTaskPage(); UpdateButtons();
  if (!strcmp(scenario, "nochange")) {
    check("no change: SaveConf succeeds", SaveConf());
    check("...and says nothing changed", strstr(L(nLog - 2), "nothing has changed") || strstr(L(nLog - 1), "nothing has changed"));
  } else if (!strcmp(scenario, "edits")) {
    SetV(S("DOWNLOAD_TIMEOUT")->obj, 120);
    SetV(S("VARIANTS")->box[4], 0);                       /* drop ecs-laced */
    SetV(S("ART_ORDER")->obj, 2);                         /* Covers,Screens,Titles */
    put(S("NTFY_TOPIC")->obj, "my-topic_1");
    SetV(S("JOBS")->obj, 4);
    SetV(S("ARTWORK_TIMEOUT")->obj, 0);                   /* no limit */
    SetV(S("AMIGA_NAMES")->obj, 0);
    SetV(S("MIRROR_DIRS")->box[5], 1);                    /* add betas */
    put(S("DOWNLOAD_HOSTS")->obj, "ftp.grandis.nu");
    SetV(S("DOWNLOAD_PAUSE")->obj, 2);
    check("edits: SaveConf succeeds", SaveConf());
    check("...nothing left to save afterwards", !AnySettingChanged());
  } else if (!strcmp(scenario, "clear")) {
    put(S("OUTPUT_ROOT")->obj, "/mnt/ssd"); put(S("NTFY_TOPIC")->obj, "");
    put(S("DOWNLOAD_HOSTS")->obj, "x.example");
    check("a text setting can be changed and saved", SaveConf());
    put(S("OUTPUT_ROOT")->obj, ""); put(S("DOWNLOAD_HOSTS")->obj, "");
    check("clearing a text setting is saved, not ignored", SaveConf());
    check("...as the default, which the field then shows", !strcmp(S("OUTPUT_ROOT")->raw, ".") && !strcmp(T(S("OUTPUT_ROOT")->obj), "."));
    check("...and nothing then looks unsaved", !AnySettingChanged());
  } else if (!strcmp(scenario, "unsafe")) {
    put(S("NTFY_TOPIC")->obj, "a\"b;rm");
    check("unsafe text is refused", !SaveConf());
    check("...with a message naming the setting", ask("ntfy topic") != NULL);
  } else if (!strcmp(scenario, "emptylist")) {
    for (i = 0; i < 5; i++) SetV(S("VARIANTS")->box[i], 0);
    check("no collection ticked is refused", !SaveConf());
  } else if (!strcmp(scenario, "keep")) {
    check("a value the window doesn't offer shows as 'as it is'", S("ART_ORDER")->init == S("ART_ORDER")->nvalues);
    SetV(S("SPACE_FACTOR")->obj, 4);
    check("saving another setting succeeds", SaveConf());
  } else if (!strcmp(scenario, "tokens")) {
    SetV(S("VARIANTS")->box[2], 1);                       /* add rtg */
    check("unknown collection kept", SaveConf());
  } else if (!strcmp(scenario, "lines")) {
    /* the output reader: colour codes, a redrawn progress bar, UTF-8, and
       Latin-1 as the A314 pi command sends it */
    const char *in = "\033[1;32mGreen\033[0m text\n"
                     "Extracting: [#    ] 10%\rExtracting: [#####] 100%\n"
                     "  \xE2\x9C\x93 caf\xC3\xA9 \xE2\x80\x94 Zo\xC3\xAB \xE2\x86\x92 ok\n"
                     "tab\there\r\n" "Caf\xE9 Noir, Zo\xEB\n" RC_SENTINEL "5\n";
    const char *p; for (p = in; *p; p++) FeedByte((unsigned char)*p);
    check("colour codes removed", !strcmp(L(0), "Green text"));
    check("a redrawn progress bar keeps its final state", !strcmp(L(1), "Extracting: [#####] 100%"));
    check("UTF-8 becomes Latin-1, symbols become plain characters", !strcmp(L(2), "  + caf\xE9 - Zo\xEB > ok"));
    check("tabs expand, CR LF ends a line", !strcmp(L(3), "tab     here"));
    check("Latin-1 letters stay as they are", !strcmp(L(4), "Caf\xE9 Noir, Zo\xEB"));
    check("the exit code line is read, not shown", runRc == 5 && nLog == 5);
  } else if (!strcmp(scenario, "cmd")) {
#define RUN "pi python3 /home/pi/whdsync/a314_run.py "
    put(strPiCmd, "pi"); put(strPiScripts, "/home/pi/whdsync");
    SetV(rdSimple, 2);
    check("simple AGA", BuildSimple(cmd, sizeof cmd, why, sizeof why) && !strcmp(cmd, RUN "aga.sh"));
    SetV(rdSimple, 0);
    check("simple All", BuildSimple(cmd, sizeof cmd, why, sizeof why) && !strcmp(cmd, RUN "all.sh"));
    SetV(rdTask, T_SYNC); SetV(cyVariant, 4);
    SetV(chkOpt[O_SKIPUPDATE], 1); SetV(chkOpt[O_REFRESH], 1); SetV(chkOpt[O_ONLYMISSING], 1);
    SetV(chkOpt[O_SKIPCHK], 1);  /* sort-only: must be left out of a sync */
    SetV(cyArt, 3); SetV(slJobs, 2); SetV(cyFs, 2);
    check("advanced sync", BuildAdvanced(cmd, sizeof cmd, why, sizeof why) && (printf("    %s\n", cmd), 1) &&
      !strcmp(cmd, RUN "start.sh --sync --aga-laced --skip-update --refresh-artwork --ffs --art Covers,Screens,Titles --jobs 2"));
    SetV(rdTask, T_SORT);
    check("advanced sort only takes the sort options", BuildAdvanced(cmd, sizeof cmd, why, sizeof why) && (printf("    %s\n", cmd), 1) &&
      !strcmp(cmd, RUN "start.sh --sort --skipchk --ffs --jobs 2"));
    SetV(rdTask, T_MERGE); SetV(chkOpt[O_REFRESH], 0);
    check("merge with only-missing", BuildAdvanced(cmd, sizeof cmd, why, sizeof why) && strstr(cmd, " --merge --aga-laced --only-missing") != NULL);
    put(strPiScripts, "/home/pi/my whdsync");
    check("a folder with a space is quoted", BuildSimple(cmd, sizeof cmd, why, sizeof why) && !strcmp(cmd, "pi python3 \"/home/pi/my whdsync/a314_run.py\" all.sh"));
    put(strPiScripts, "/x;reboot");
    check("an unsafe scripts folder is refused", !BuildSimple(cmd, sizeof cmd, why, sizeof why));
    put(strPiScripts, "/home/pi/whdsync");
    check("check server", BuildInfo(cmd, sizeof cmd, "--check-server", why, sizeof why) && !strcmp(cmd, RUN "start.sh --check-server"));
  } else if (!strcmp(scenario, "tools")) {
    for (i = 0; tools[i].label; i++) printf("%s\n", tools[i].option);
    return 0;
  } else if (!strcmp(scenario, "server")) {
    /* "Check server", with the packets the A314 pi command sends */
    struct FileHandle *f = (struct FileHandle *)calloc(1, sizeof *f);
    char key = 0;
    DoAction(ID_SERVER);
    check("Check server starts a run and opens the Server page", started == 1 && runState == 1 && page == P_SERVER && serverState == 1);
    check("its input is a console, as the pi command insists; its output is not",
          ((struct FileHandle *)BADDR(cur->in))->fh_Port != NULL && ((struct FileHandle *)BADDR(cur->out))->fh_Port == NULL);
    check("a second channel to the console can be opened", send(ACTION_FINDOUTPUT, MKBADDR(f), 0, 0)->dp_Res1 == DOSTRUE && cur->open == 3);
    send(ACTION_END, 0, 0, 0);
    check("raw mode is granted", send(ACTION_SCREEN_MODE, DOSTRUE, 0, 0)->dp_Res1 == DOSTRUE);
    check("\"is a key waiting?\" is held back, not answered at once", send(ACTION_WAIT_CHAR, 100000, 0, 0) == NULL);
    AnswerWaits(); RunTick(); check("...and answered No at the next tick", answered && answered->dp_Res1 == DOSFALSE);
    check("a request it doesn't know is refused, not ignored", send(4711, 0, 0, 0)->dp_Res2 == ERROR_ACTION_NOT_KNOWN);
    out("Asking the Retroplay server for a listing (nothing is downloaded)...\r\n");
    out("ftp2.grandis.nu: every one of the anonymous account's places is taken\r\nNext: Wait a wh");
    out("ile.\r\n\r\n" RC_SENTINEL "3\r\n"); over();
    check("a problem is shown with its reason and what to do", serverState == 3 && serverLines == 2 && !strncmp(serverLine[0], "ftp2", 4) && !strcmp(serverLine[1], "Next: Wait a while."));
    check("...and the window is ready for the next run", runState == 0 && !(btStart->flags & WF_OFF) && (btStop->flags & WF_OFF));
    DoAction(ID_SERVER); out("ftp2.grandis.nu: working\r\nDownloads should work.\r\n" RC_SENTINEL "0\r\n"); over();
    check("a server that works is shown as working", serverState == 2 && serverLines == 2);
    DoAction(ID_SERVER); out("python3: can't open file '/home/pi/whdsync/a314_run.py': [Errno 2] No such file or directory\r\n"); over();
    check("scripts too old or in the wrong folder: it says so", said("The Pi has no " RUNNER " in the scripts folder"));
    check("...and looks in the other usual folder", runState == 1 && strstr(cur->cmd, "/home/pi/whdsync/scripts/a314_run.py start.sh --check-server"));
    out(RC_SENTINEL "0\r\n"); over(); check("...which it then keeps", !strcmp(T(strPiScripts), "whdsync/scripts")); put(strPiScripts, "whdsync");
    DoAction(ID_SERVER); out("pi: Unknown command\n"); over();
    check("no pi command: it says where to set it", serverState == 3 && strstr(serverLine[0], "Pi command") != NULL);
    /* Stop types Ctrl-C */
    DoAction(ID_STATUS); send(ACTION_WAIT_CHAR, 100000, 0, 0); DoAction(ID_STOP);
    check("Stop: a key is waiting", answered && answered->dp_Res1 == DOSTRUE);
    check("...and it is Ctrl-C", send(ACTION_READ, 0, (LONG)&key, 1)->dp_Res1 == 1 && key == 3);
    check("...once", send(ACTION_READ, 0, (LONG)&key, 1)->dp_Res1 == 0);
    out(RC_SENTINEL "130\r\n"); over();
    check("...and the run ends as stopped", runState == 0 && strstr(statusText, "stopped") != NULL);
  } else if (!strcmp(scenario, "stuck")) {
    /* A run that won't end: Stop and closing must work all the same */
    struct Con *old, *first; int before;
    char key = 0;
    put(strPiScripts, "/home/pi/whdsync");
    DoAction(ID_STATUS); first = old = cur;
    out("Checking\r\n");
    DoAction(ID_STOP); seconds = 30; RunTick();
    check("Stop waits for the Pi to tidy up, and says how to cut it off", runState == 1 && strstr(statusText, "Stop again") != NULL);
    DoAction(ID_STOP); check("Stop again: the input has ended", cur->key == 3 && send(ACTION_READ, 0, (LONG)&key, 1)->dp_Res1 == 0);
    check("...and a third time changes nothing", (DoAction(ID_STOP), runState == 1 && cur->key == 3));
    seconds = 33; RunTick(); check("...it gets a few seconds", runState == 1);
    before = started; seconds = 36; RunTick();
    check("then the window lets go: its buttons are back", runState == 0 && !(btStart->flags & WF_OFF) && (btStop->flags & WF_OFF) && cur == NULL);
    check("...and the Pi is told by another way", started == before + 1 && !strcmp(con[1].cmd, "pi python3 /home/pi/whdsync/a314_run.py --stop"));
    check("...it keeps off the Pi's disk until the Pi speaks again", piDeaf);
    to = old; before = nLog; out("late words\r\n");
    check("what the old run still says is taken, and not shown", answered && answered->dp_Res1 == 12 && nLog == before);
    check("...and its key question gets \"yes\", so that it reads the end", send(ACTION_WAIT_CHAR, 100000, 0, 0)->dp_Res1 == DOSTRUE && send(ACTION_READ, 0, (LONG)&key, 1)->dp_Res1 == 0);
    to = &con[1]; send(ACTION_WAIT_CHAR, 100000, 0, 0); AnswerWaits();
    check("the one that tells the Pi is looked after as well, with no run going", answered && answered->dp_Res1 == DOSFALSE);
    to = NULL; DoAction(ID_STATUS);
    check("another run can start beside it, on a console of its own", runState == 1 && cur != first && cur != &con[1] && cur->key == 0);
    out("hello\r\n"); check("...and is shown", !strcmp(L(nLog - 1), "hello") && !piDeaf);
    out(RC_SENTINEL "0\r\n"); check("its last line has come, but it does not go", !RunOver());
    before = started; seconds += 10; RunTick();
    check("that frees the buttons too, as a run that worked", runState == 0 && strstr(statusText, "done") != NULL && started == before);
    /* a Shell that never closes what it opened */
    first->busy = FALSE; DoAction(ID_STATUS); out(RC_SENTINEL "0\r\n"); cur->busy = FALSE;
    check("a handle never closed does not keep a run going", cur == first && cur->open == 2 && RunOver());
    FinishRun(); for (i = 0; i < CONS; i++) con[i].busy = TRUE;
    DoAction(ID_STATUS); check("no more than five at a time: the next is refused, with the reason", runState == 0 && nLog > 4 && (strstr(L(nLog - 2), "Could not start") || strstr(L(nLog - 3), "Could not start") || strstr(L(nLog - 4), "Could not start")));
  } else if (!strcmp(scenario, "folder")) {
    /* the preferences given by the test: old ones, or none */
    check("the folder on the Pi", BuildInfo(cmd, sizeof cmd, "--status", why, sizeof why));
    printf("%s|%s|%s\n", T(strPiHome), T(strPiScripts), cmd);
    put(strPiHome, "pi"); put(strPiScripts, "whdsync");
    check("a Pi folder that is not a full path is refused, with an example", !BuildInfo(cmd, sizeof cmd, "--status", why, sizeof why) && strstr(why, "full path") && strstr(why, "/home/pi"));
    put(strPiHome, "/media/usb/amiga");
    check("another Pi folder is used as it is given", BuildInfo(cmd, sizeof cmd, "--status", why, sizeof why) && !strcmp(cmd, "pi python3 /media/usb/amiga/whdsync/a314_run.py start.sh --status"));
    put(strPiScripts, ""); check("no scripts folder: the Pi folder itself", BuildInfo(cmd, sizeof cmd, "--status", why, sizeof why) && !strcmp(cmd, "pi python3 /media/usb/amiga/a314_run.py start.sh --status"));
    put(strPiScripts, "/opt/whd"); check("a scripts folder with a full path stands on its own", BuildInfo(cmd, sizeof cmd, "--status", why, sizeof why) && !strcmp(cmd, "pi python3 /opt/whd/a314_run.py start.sh --status"));
  } else if (!strcmp(scenario, "mount")) {
    /* PI0:whdsync, L: and DEVS: are files the test made in this folder */
    const char *own = "Mount PI0: FROM " OWN_LIST;
    FILE *f;
    DoAction(ID_START);
    check("not mounted: Start asks, and starts nothing", started == 0 && runState == 0 && ask("PI0: is not mounted"));
    check("a drive is known by its name, whatever the case; no colon means here", !NameThere("PI0:x") && NameThere("sys:") && NameThere("ram disk:x") && NameThere("PROGDIR:x") && NameThere("plain"));
    put(strDrive, "PI0:whdsync"); DoAction(ID_MOUNT); check("a path instead of a name is refused", started == 0 && ask("a drive's"));
    put(strDrive, "PI0"); DoAction(ID_MOUNT);
    check("the colon may be left out", !strcmp(T(strDrive), "PI0:"));
    check("first the Pi is asked, whether it answers", started == 1 && runState == 1 && !strcmp(cur->cmd, "pi cat /etc/opt/a314/a314fs.conf"));
    out("Unable to connect to picmd service\n"); over();
    check("the Pi is not up yet: nothing is mounted, and it says so", started == 1 && runState == 0 && said("does not answer yet"));
    DoAction(ID_MOUNT); seconds += 40; RunTick();
    check("...the same when nothing comes at all", runState == 0 && started == 2 && said("does not answer yet"));
    con[0].busy = FALSE;
    DoAction(ID_MOUNT); out("{\r\n \"devices\": {\r\n  \"PI0\": {\r\n   \"volume\": \"PiDisk\",\r\n   \"path\": \"/home/mick\"\r\n"); over();
    check("no entry on this Amiga: it uses one of its own", runState == 1 && !strcmp(cur->cmd, own));
    f = fopen(OWN_LIST, "r"); why[0] = 0; if (f) { why[fread(why, 1, sizeof why - 1, f)] = 0; fclose(f); }
    check("...the A314 software's, with this name", !strncmp(why, "PI0:  ", 6) && strstr(why, "l:a314fs") && strstr(why, "0x33313400") && strstr(why, "a314.device"));
    drive("PI0"); over();
    check("mounted: then it is looked at, without the Shell", runState == 1 && cur->cmd[0] == LOOK && !strcmp(cur->cmd + 1, "PI0:") && cur->in == 0);
    check("...and the list it wrote is gone", fopen(OWN_LIST, "r") == NULL);
    cur->found = TRUE; over();
    check("mounted, and answers", runState == 0 && strstr(statusText, "mounted, and answers") != NULL);
    check("the drive's folder on the Pi is compared with the Pi folder", !strcmp(mountPath, "/home/mick") && ask("/home/mick") && !strcmp(T(strPiHome), "/home/pi"));
    check("the whdsync folder is found on it, and its settings are read", !strcmp(T(strBase), "PI0:whdsync") && confFound && !strcmp(fConf, "PI0:whdsync/retroplay.conf") && V(S("JOBS")->obj) == 3);
    SetV(S("JOBS")->obj, 5); check("...and saved there", SaveConf() && !AnySettingChanged());
    started = 0; DoAction(ID_STATUS); check("now the buttons work without asking", started == 1 && runState == 1); over();
    StartMount(ID_STATUS); out("x\r\n"); over(); cur->found = TRUE; over();
    check("a button that had to wait for the drive goes on by itself", runState == 1 && strstr(cur->cmd, "start.sh --status") != NULL); over();
    StartMount(0); out("x\r\n"); over(); over();
    check("a drive that is there but dead is told apart", runState == 0 && said("gives up"));
  } else if (!strcmp(scenario, "copy")) {
    /* started from a copy of the whdsync folder on the Amiga's own disk */
    DoAction(ID_START); check("scripts beside the program are not the Pi's drive: Start asks all the same", started == 0 && ask("PI0: is not mounted"));
    askUnseen = 2; DoAction(ID_STATUS); check("\"Go on without\" goes on", started == 1); over();
    askText = NULL; DoAction(ID_STATUS); check("...and is not asked again for the small jobs", started == 2 && !askText); over();
    askUnseen = 0; DoAction(ID_START); check("...but Start asks every time", started == 2 && ask("PI0: is not mounted"));
    askUnseen = 1; DoAction(ID_START); check("mounting is the way on", started == 3 && strstr(cur->cmd, " cat ") != NULL);
    out("x\r\n"); over(); drive("PI0"); over(); cur->found = TRUE; over();
    check("the Pi's own folder is offered, and its settings shown", !strcmp(T(strBase), "PI0:whdsync") && V(S("JOBS")->obj) == 3);
    check("then the run starts by itself", runState == 1 && strstr(cur->cmd, "a314_run.py ") != NULL && strstr(cur->cmd, ".sh") != NULL);
    for (i = 0; i < 5; i++) S("VARIANTS")->box[i]->val = i == 2;
    SetV(cyCopyVariant, 0); SetV(cyVariant, 0);
    check("only RTG in the settings: that is what is copied, not what this Amiga usually takes", !strcmp(CopySuffixFor(FALSE), "rtg") && !strcmp(CopySuffixFor(TRUE), "rtg"));
    S("VARIANTS")->box[4]->val = 1;
    check("...with more of them, the one this Amiga uses; and one chosen for the run comes first", !strcmp(CopySuffixFor(FALSE), "aga") && (SetV(cyVariant, 5), !strcmp(CopySuffixFor(FALSE), "ecs_laced")));
  } else if (!strcmp(scenario, "progress")) {
    /* the scripts' lines, exactly as they come, and what is made of them */
    DoAction(ID_START); seconds = 12;
#define SEES(text, says, pct) (out(text), RunTick(), !strcmp(statusText, says) && barPct == (pct))
    check("it starts", runState == 1 && barPct == BAR_BUSY);
    check("a stage", SEES("\r\n[1/5] Preflight - settings, tools and the output drive (23:12:24)\r\n", "0:12  Getting ready", BAR_BUSY));
    check("...also behind a date", SEES("2026-12-22 23:12:24   Archives: checking the Retroplay server for new ones\r\n", "0:12  Looking for new games", BAR_BUSY));
    check("connecting", SEES("\rChecking for updates in: WHDLoad/Games     | connecting                        ", "0:12  Connecting to the server", BAR_BUSY));
    check("half a line changes nothing", SEES("\rChecking for updates in: WHDLo", "0:12  Connecting to the server", BAR_BUSY));
    check("reading", SEES("\rChecking for updates in: WHDLoad/Games     | reading A                         ", "0:12  Looking in WHDLoad/Games", 0));
    check("downloading", SEES("\rChecking for updates in: WHDLoad/Games     | 3 downloaded, downloading         ", "0:12  Getting WHDLoad/Games: 3 so far", 0));
    check("a slow server", SEES("\rChecking for updates in: WHDLoad/Games     | 3 downloaded, waiting 20s         ", "0:12  Waiting for the server", BAR_BUSY));
    out("\rChecking for updates in: WHDLoad/Games     | 12 new files                      \r\n"); check("...and its result in the log", !strcmp(L(nLog - 1), "  WHDLoad/Games: 12 new"));
    check("the next folder: the bar says how many have been looked through", SEES("\rChecking for updates in: WHDLoad/Demos     | reading A                         ", "0:12  Looking in WHDLoad/Demos", 20));
    check("reading the artwork packs", SEES("\r\nReading artwork (8 sources to index; this is the slow part on a Pi)\r\n", "0:12  Reading the artwork", BAR_BUSY));
    check("...one of them done", SEES("  [2/8] RTG: 2310 artwork folders\r\n", "0:12  Reading the artwork: pack 2 of 8", 25));
    check("a progress bar", SEES("\rExtracting  37% [##############                          ] 120/900", "0:12  Unpacking the games: folder 120 of 900", 37));
    check("...half of one changes nothing", SEES("\rExtracting  38% [######", "0:12  Unpacking the games: folder 120 of 900", 37));
    out("\rExtracting 100% [########################################] 900/900\r\n"); check("...finished: short in the log", !strcmp(L(nLog - 1), "  Unpacking the games: 900 folders done"));
    check("another", SEES("\rAmiga-safe names   0% [      ] 0/12", "0:12  Making the names fit the Amiga: 0 of 12", 0));
    check("one this window has no words for keeps its own", SEES("\rPolishing  50% [###   ] 1/2", "0:12  Polishing: 1 of 2", 50));
    i = nLog; check("curl's", SEES("\r##################                     45.2%", "0:12  Downloading", 45));
    check("wget's", SEES("\rIGameAGA.lha        72%[=============>      ]   1.20M  --.-KB/s", "0:12  Downloading", 72));
    out("\r\n"); check("...they are not in the log", nLog == i);
    check("a percentage in a sentence is no bar", (out("The drive is 45% full\r\n"), donePct == 72 && !strcmp(L(nLog - 1), "The drive is 45% full")));
    check("a message is shown in the log, not in the status line", SEES("WARNING: something odd\r\n", "0:12  Downloading", 72) && !strcmp(L(nLog - 1), "WARNING: something odd"));
    DoAction(ID_STOP); RunTick(); check("Stop", !strncmp(statusText, "Stopping", 8) && barPct == BAR_BUSY);
    over(); check("over: no bar", runState == 0 && barPct == BAR_NONE);
    /* which folders are copied */
    check("everything is, to begin with", !LeftOut("WHDLoad/Languages") && !LeftOut("WHDLoad/AGA") && !LeftOut("WHDLoad/Games"));
    chkDir[0]->val = 0; chkDir[1]->val = 0; chkDir[2]->val = 0;
    check("not ticked: left out, with its icon", LeftOut("WHDLoad/Languages") && LeftOut("whdload/languages.info") && LeftOut("WHDLoad/AGA") && LeftOut("WHDLoad/CD32"));
    check("...the others are not", !LeftOut("WHDLoad") && !LeftOut("WHDLoad/Games") && !LeftOut("WHDLoad/Games.info") && !LeftOut("HD_Loaders/AGA") && !LeftOut("WHDLoad/NTSC"));
    check("...nor a game of that name", !LeftOut("WHDLoad/Games/A/AGA") && !LeftOut("WHDLoad/Games/AGA"));
    chkDir[0]->val = 1; check("AGA among the languages goes the same way", LeftOut("WHDLoad/Languages/German/AGA") && !LeftOut("WHDLoad/Languages/German") && !LeftOut("WHDLoad/Languages/German/Games") && !LeftOut("WHDLoad/Languages/German/Games/A"));
    chkDir[8]->val = 0; check("the choice is remembered", SavePrefs() && (prefCopySkip[0] = 0, LoadPrefs(), !strcmp(prefCopySkip, "AGA,CD32,Magazines")) && Skipped("AGA") && Skipped("Magazines") && !Skipped("Games"));
  } else if (!strcmp(scenario, "own")) {
    /* PI0:whdsync/my art and Work:art are drawers the test made in this folder */
    char big[PATH_SIZE];
    check("your own artwork: on the Task page and the Artwork page, last unless chosen otherwise", strOther && OnPage(strOther) == (page == P_TASK || page == P_ART)
      && (strOther->pages & PB(P_TASK)) && (strOther->pages & PB(P_ART)) && (strOther->flags & WF_DRAWER) && V(S("ARTWORK_OTHER_USE")->obj) == 1);
    check("a drawer picked on the Pi's drive becomes the Pi's name for it", AmigaToPi("PI0:whdsync/my art", big, sizeof big) && !strcmp(big, "/home/pi/whdsync/my art"));
    check("...the drive itself too", AmigaToPi("PI0:", big, sizeof big) && !strcmp(big, "/home/pi"));
    strcpy(mountPath, "/srv/amiga"); check("...with the folder the Pi said the drive is", AmigaToPi("PI0:whdsync/my art", big, sizeof big) && !strcmp(big, "/srv/amiga/whdsync/my art"));
    strcpy(mountPath, "/"); check("...even if that is /", AmigaToPi("PI0:whdsync/my art", big, sizeof big) && !strcmp(big, "/whdsync/my art"));
    PiToAmiga("/whdsync/my art", big, sizeof big); check("...and back from it", !strcmp(big, "PI0:whdsync/my art")); mountPath[0] = 0;
    check("a drawer on the Amiga is refused: the Pi can't see it", !AmigaToPi("Work:art", big, sizeof big));
    check("...and so is one that is not there", !AmigaToPi("PI0:nothing", big, sizeof big));
    PiToAmiga("/home/pi/whdsync/my art", big, sizeof big); check("the file selector opens where the folder is", !strcmp(big, "PI0:whdsync/my art"));
    PiToAmiga("/mnt/usb/art", big, sizeof big); check("...or at the drive, when this Amiga can't see that", !strcmp(big, "PI0:"));
    PiToAmiga("", big, sizeof big); check("...as when there is none yet", !strcmp(big, "PI0:"));
    put(strOther, "Work:art"); check("typed with an Amiga drive: not saved, and it says why", !SaveConf() && ask("on the Pi's drive"));
    put(strOther, "PI0:whdsync/my art"); SetV(S("ARTWORK_OTHER_USE")->obj, 0);
    check("typed with the Pi's drive: saved as the Pi knows it", SaveConf() && !strcmp(T(strOther), "/home/pi/whdsync/my art") && !AnySettingChanged());
  } else if (!strcmp(scenario, "names")) {
    int n;
    v36 = TRUE; drive("Work"); drive("My Games");
    put(strCopyDest, ""); check("no drawer to copy to: nothing to ask", NamesReady(ID_COPY) && started == 0);
    put(strCopyDest, "Work:Games"); SetV(cyFsSetting, 1); check("FFS chosen: nothing to ask", NamesReady(ID_COPY) && started == 0);
    SetV(chkCopyAfter, 0); SetV(cyFsSetting, 0); check("a run without a copy: nothing to ask", NamesReady(ID_START) && started == 0);
    OnChange(cyFsSetting); check("PFS chosen: the drive is asked, by itself", started == 1 && runKind == RUN_NAMES && !strcmp(cur->cmd, "setfnsize Work:"));
    askText = NULL; out("maximum filename size is now 107\n"); over();
    check("107 already: it says so, and asks nothing", runState == 0 && !askText && strstr(statusText, "Work: takes long names, up to 106"));
    OnChange(cyFsSetting); check("...and not again", started == 1);
    namesDone[0] = 0; SetV(chkCopyAfter, 1); askUnseen = 1; put(strCopyDest, "My Games:"); DoAction(ID_START);
    check("Start with a copy: asked first, with the name in quotes", runKind == RUN_NAMES && !strcmp(cur->cmd, "setfnsize \"My Games:\""));
    out("maximum filename size is now 32\n"); over();
    check("32: it offers to change that, says what it does and what can't be undone", ask("after 31 characters") && ask("setfnsize \"My Games:\" 107") && ask("no way to make it"));
    check("...and on a yes, does it", runState == 1 && !strcmp(cur->cmd, "setfnsize \"My Games:\" 107"));
    out("maximum filename size is now 107\n"); over(); check("...then asks once more, to be sure", runState == 1 && !strcmp(cur->cmd, "setfnsize \"My Games:\""));
    out("maximum filename size is now 107\n"); over(); check("...and then Start goes on by itself", runState == 1 && runKind == RUN_TASK && said("now takes long names"));
    copyAfterRun = FALSE; over(); put(strCopyDest, "Work:"); n = started; namesDone[0] = 0;
    askUnseen = 2; put(strBuild, "PI0:nothing"); DoAction(ID_COPY); out("maximum filename size is now 32\n"); n = started; askText = NULL; over();
    check("\"Go on without\": nothing is set, and the copy goes on", started == n && !strcmp(namesDone, "Work:") && runState == 0 && strcmp(statusText, "Cancelled. Nothing was changed."));
    namesDone[0] = 0; askUnseen = 0; DoAction(ID_COPY); out("maximum filename size is now 32\n"); n = started; over();
    check("Cancel: nothing is set, nothing is copied", started == n && runState == 0 && strstr(statusText, "Cancelled") && !namesDone[0]);
    askUnseen = 1; CheckNames(); check("the button on the Tools page asks at any time", runState == 1 && runKind == RUN_NAMES); out("Command not supported by this device\n"); n = started; over();
    check("not a PFS3 drive: explained, nothing is set", started == n && runState == 0 && ask("not a PFS drive") && ask("long filenames: nothing to do"));
    CheckNames(); out("setfnsize: Unknown command\n"); over();
    check("no setfnsize on this Amiga: a warning, where to get it, and to take only that", runState == 0 && ask("could corrupt the drive") && ask("www.aminet.net") && ask("https://aminet.net/disk/misc/PFS3_53.lha") && ask("Copy ONLY setfnsize"));
    askUnseen = 0; namesDone[0] = 0; DoAction(ID_COPY); out("setfnsize: Unbekannter Befehl\n"); n = started; over();
    check("...also when the Workbench is not in English; Cancel: no copy", runState == 0 && started == n && ask("There is no setfnsize") && strstr(statusText, "not checked"));
    askText = NULL; DoAction(ID_COPY); out("setfnsize: Unknown command\n"); over(); check("...and it warns again the next time", ask("There is no setfnsize"));
    askUnseen = 1; DoAction(ID_COPY); out("setfnsize: Unknown command\n"); over(); check("...\"Go on anyway\": settled, the copy goes on", !strcmp(namesDone, "Work:"));
    askText = NULL; DoAction(ID_COPY); check("...and that is not asked again", !ask("setfnsize"));
    CheckNames(); out("maximum filename size is now 32\n"); over(); out("Filenamesize must be larger than current size\n"); over(); out("maximum filename size is now 32\n"); over();
    check("the change did not take: said, and no endless loop", runState == 0 && ask("still does not take"));
    CheckNames(); seconds += 12; RunTick(); check("no answer in 10 seconds: let go of, and it says so", runState == 0 && ask("did not answer") && strstr(statusText, "not known")); con[0].busy = FALSE;
    namesDone[0] = 0; DoAction(ID_COPY); StopRun(); n = started; over(); check("Stop: the copy does not start either", runState == 0 && started == n && !strcmp(statusText, "Stopped."));
    /* what the drive has decides */
    fsdrive("SF", 0x53465300); fsdrive("PF", 0x50465303); fsdrive("FF", 0x444F5303); fsdrive("LF", 0x444F5307); n = started;
    SetV(cyFsSetting, 0); put(strCopyDest, "SF:Games"); OnChange(strCopyDest); askText = NULL;
    check("SFS: shown under \"Copy into\" and beside the setting; nothing to do, setfnsize is not asked", NamesReady(ID_COPY) && started == n && !askText && strstr(destNote, "SF: is SFS. Long names are fine") && !strcmp(cyFsSetting->label, "Amiga filesystem (SFS)") && txDest->label == destNote);
    CheckNames(); check("...the button on the Tools page says so", ask("SFS drive") && ask("only for PFS") && started == n);
    /* FFS: DOS\\0 to DOS\\5 is the original one, DOS\\6 and DOS\\7 the one with long filenames */
    { ULONG t; for (t = bad = 0; t < 10; t++) if (KindOfType(0x444F5300 + t) != (t < 6 ? FS_FFS : t < 8 ? FS_LNFS : FS_UNKNOWN)) bad++; check("DOS\\0 to 5: original FFS; DOS\\6 and 7: long filenames; others: not known", bad == 0); bad = 0; }
    put(strCopyDest, "LF:"); OnChange(strCopyDest); askText = NULL; check("FFS with long filenames (DOS\\7): nothing to do either", NamesReady(ID_COPY) && started == n && !askText && !strcmp(destNote, "LF: is long-name FFS (DOS\\7): nothing to do.") && !strcmp(cyFsSetting->label, "Amiga filesystem (LNFS)"));
    CheckNames(); check("...the button says so", ask("FFS with long filenames (LNFS)") && started == n);
    fsdrive("M1", 0x444F5303); disk("Long", 0x444F5307); put(strCopyDest, "M1:"); OnChange(strCopyDest); check("mounted as DOS\\3, formatted with long filenames: the disk counts", destKind == FS_LNFS && strstr(destNote, "DOS\\7"));
    fsdrive("M2", 0x444F5307); disk("Short", 0x444F5301); put(strCopyDest, "M2:"); OnChange(strCopyDest); check("...and the other way round", destKind == FS_FFS && strstr(destNote, "is original FFS (DOS\\1)"));
    /* (this test's own disk keeps long names: cutNames makes it an original FFS) */
    SetV(cyFsSetting, 1); put(strCopyDest, "LF:"); OnChange(strCopyDest); askUnseen = 1; askText = NULL; check("long filenames, but names for the original FFS: offers the other", NamesReady(ID_COPY) && ask("LF: has FFS with long filenames (DOS\\7)") && ask("PFS/SFS/FFS - Long Filenames") && V(cyFsSetting) == 0 && started == n);
    mkdir("FF:Games", 0755); put(strCopyDest, "FF:Games"); OnChange(strCopyDest); askText = NULL; check("a disk that says DOS\\3, but keeps long names all the same: tried out, and no question", NamesReady(ID_COPY) && !askText && destKind == FS_LNFS && started == n && rmdir("FF:Games") == 0);
    keepsLong[0] = 0; cutNames = 30; mkdir("FF:Games", 0755);
    OnChange(strCopyDest); askUnseen = 2; check("original FFS, but long names: it says so, and asks", NamesReady(ID_COPY) && ask("FF: has the original FFS (DOS\\3)") && ask("Set it to Original FFS") && V(cyFsSetting) == 0 && started == n && strstr(destNote, "Set-up: Original FFS"));
    askText = NULL; check("...\"Go on\": not again for this drive", NamesReady(ID_COPY) && !askText);
    kindDone[0] = 0; askUnseen = 0; check("...Cancel: no copy", !NamesReady(ID_COPY) && !kindDone[0]);
    askUnseen = 1; check("...yes: the setting is changed, and the note fits", NamesReady(ID_COPY) && V(cyFsSetting) == 1 && AnySettingChanged() && strstr(destNote, "the setting fits") && started == n);
    CheckNames(); check("...the button then says it is right", ask("the names will fit")); cutNames = 0; check("trying it out leaves nothing behind", rmdir("FF:Games") == 0);
    put(strCopyDest, "PF:"); OnChange(strCopyDest); askUnseen = 1; askText = NULL;
    check("PFS, but names for the original FFS: offers long ones, and then looks at the length of names", !NamesReady(ID_COPY) && ask("PF: is a PFS drive") && V(cyFsSetting) == 0 && started == n + 1 && !strcmp(cur->cmd, "setfnsize PF:"));
    out("maximum filename size is now 107\n"); over(); if (runState == 1) over(); n = started;
    put(strCopyDest, "PF:New"); check("PFS: said under \"Copy into\"", (OnChange(strCopyDest), strstr(destNote, "PF: is PFS. A copy first checks")) && !strcmp(cyFsSetting->label, "Amiga filesystem (PFS)"));
    put(strCopyDest, "NN:"); OnChange(strCopyDest); check("a drive that is not there", strstr(destNote, "is not there") && !strcmp(cyFsSetting->label, "Amiga filesystem"));
    put(strCopyDest, "Work:"); OnChange(strCopyDest); check("one that doesn't say", strstr(destNote, "doesn't know"));
    namesDone[0] = 0; n = started;
    v36 = FALSE; check("on 1.3, where there is no setfnsize, nothing is asked", NamesReady(ID_COPY) && started == n);
  } else if (!strcmp(scenario, "files")) {
    /* PI0:build/retro_rtg was made by the test: a few games, one of them with a
       read-only icon, a read-only file and names longer than 31 characters */
#define RUN_COPY(to) (put(strCopyDest, to), askText = NULL, askUnseen = 1, ioErr = 0, DoCopy("rtg"))
#define SAME(to) (system("cd PI0:build/retro_rtg && find . -type f | while read f; do cmp -s \"$f\" \"../../" to "/$f\" || exit 1; done") == 0)
#define EXTRA(to) (system("cd " to " && find . -type f | sort > ../have; cd ../PI0:build/retro_rtg && find . -type f | sort > ../../want"), system("test \"$(comm -13 want have | tr '\\n' ' ')\" = './WHDLoad.info ./WHDLoad/Demos.info ./WHDLoad/Demos/L.info ./WHDLoad/Games.info ./WHDLoad/Games/A.info ./WHDLoad/Games/B.info ./WHDLoad/Games/L.info '") == 0)
#define THERE(f) (access(f, F_OK) == 0)
    drive("Work"); drive("Short"); put(strBuild, "PI0:build"); SetV(cyCopyMode, 1); for (i = 0; i < N_DIRS; i++) SetV(chkDir[i], 1);
    RUN_COPY("Work:G");
    check("files the Pi keeps write-protected: the Pi is asked to open them up", runState == 1 && cur && strstr(cur->cmd, "start.sh --make-copyable") && said("keeps 3 file(s) write-protected") && !askText);
    check("...all the others are there", access("Work:G/WHDLoad/Games/A/Alpha/game.slave", F_OK) == 0 && access("Work:G/WHDLoad/Games/A/Alpha.info", F_OK) != 0);
    system("chmod -R u+rwX PI0:build"); out("3 file(s) and folder(s) opened up.\r\n@@whdsync-exit=0\r\n"); over();
    check("...then they are copied, by themselves: nothing is missing, icons included", runState == 0 && cpCopied == 3 && !cpFailed && !askText && SAME("Work:G"));
    check("WHDLoad and the drawers in it have an icon, and nothing else is there that was not on the Pi", EXTRA("Work:G") && cpMade == 7 && said("7 icon(s) made"));
    check("...the icon this Workbench gives a new drawer", iconsPut == 7 && system("grep -q 'default drawer' Work:G/WHDLoad/Games/A.info") == 0);
    v36 = FALSE; { struct Library *was = IconBase; IconBase = NULL; MakeIcon("Work:Old"); IconBase = was; } v36 = TRUE;
    check("...and on 1.3, which has none to give, a built-in one", iconsPut == 7 && system("test $(wc -c < Work:Old.info) -eq 370 && rm Work:Old.info") == 0);
    RUN_COPY("Work:G"); check("again: nothing to do", cpCopied == 0 && cpChecked > 5 && UpToDate() == cpChecked && !askText);
    system("rm Work:G/WHDLoad/Games/A/Alpha.info; : > Work:G/WHDLoad/Games/B/Beta.info; touch Work:G/WHDLoad/Games/B/Beta.info");
    RUN_COPY("Work:G"); check("an icon that was deleted, and one that is empty: both come again", cpCopied == 2 && SAME("Work:G"));
    system("chmod a-w 'PI0:build/retro_rtg/WHDLoad/Games/A/Alpha.info'"); system("rm Work:G/WHDLoad/Games/A/Alpha.info");
    RUN_COPY("Work:G"); out("sudo chown\r\n@@whdsync-exit=4\r\n"); over();
    check("the Pi can't open it either: a window says so, and that it is an icon", runState == 0 && ask("1 file(s)") && ask("1 of them icons (.info)") && ask("would not open") && cpFailed == 1);
    check("...once, not for ever", started == 2);
    system("chmod -R u+rwX PI0:build");
    RUN_COPY("Short:G");
    check("a drive that keeps 31 characters: everything is copied, nothing is lost", runState == 0 && cpLimit == 31 && !cpSkipped && !cpFailed && !askText && cpShort == 6 && said("6 name(s) shortened"));
    check("...a long name is shortened before the dot: .info and .lha are still there", system("ls Short:G/WHDLoad/Demos/L | grep -q '^AVeryLongGameNameWithou_[0-9A-Z][0-9A-Z]\\.info$' && ls Short:G/HD_Loaders | grep -q '^ToolsForTheHardDiskAndMo_[0-9A-Z][0-9A-Z]\\.lha$'") == 0);
    check("...a game's drawer still has the name of its icon, also one that just fits by itself", system("for i in Short:G/WHDLoad/*/L/*.info; do test -d \"${i%.info}\" || exit 1; done; test $(ls -d Short:G/WHDLoad/*/L/*.info | wc -l) -eq 2") == 0);
    check("...two names that begin alike stay two", system("test $(ls Short:G/HD_Loaders | grep -c '^ToolsForTheHardDisk.*lha$') -eq 2 && cat Short:G/HD_Loaders/Tools*.lha | sort | uniq | wc -l | grep -q 2") == 0);
    check("...a drawer inside a game keeps a name that fits, and no test file is left", THERE("Short:G/WHDLoad/Games/A/Alpha/ADrawerWithTwentyEightChars_") && system("find Short: Short:G | grep -q whdsync_tries") != 0);
    RUN_COPY("Short:G"); check("...and the next copy finds it all there", cpCopied == 0 && cpShort == 0 && cpMade == 0 && UpToDate() == cpChecked);
    system("echo mine > Short:G/WHDLoad/Games.info"); RUN_COPY("Short:G"); check("an icon of your own is left alone", system("grep -q mine Short:G/WHDLoad/Games.info") == 0);
    strcpy(namesDrive, "Work:"); NamesLine("maximum filename size is now 32"); cpLimit = 0; put(strCopyDest, "Work:G");
    { char fit[108]; check("what setfnsize said is gone by: no long name is tried on a PFS3 drive", FitName("AVeryLongGameNameWithoutAnySpaces.info", FALSE, FALSE, fit, sizeof fit) && cpLimit == 31 && strlen(fit) == 31 && !strcmp(fit + 26, ".info"));
      NamesLine("maximum filename size is now 107"); cpLimit = 0; check("...and with 107 nothing is shortened", !FitName("AVeryLongGameNameWithoutAnySpaces.info", FALSE, FALSE, fit, sizeof fit) && cpLimit == 106); limitIs = 0; }
    system("echo own > PI0:build/retro_rtg/WHDLoad/Games.info; mkdir Work:I"); RUN_COPY("Work:I");
    check("an icon the Pi has for one of these drawers is used, and those in it still get theirs", cpMade == 6 && system("grep -q own Work:I/WHDLoad/Games.info") == 0 && THERE("Work:I/WHDLoad/Games/A.info") && !THERE("Work:I/WHDLoad/Games/A/Alpha/data.info"));
    system("rm PI0:build/retro_rtg/WHDLoad/Games.info");
    system("mkdir -p Work:F"); room = 40; RUN_COPY("Work:F"); check("a full drive: it stops there and says so", cpFull && ask("The drive is full") && cpFailed == 1 && runState == 0); room = -1;
    RUN_COPY("Work:F"); check("...with room made, it goes on where it was", !askText && SAME("Work:F") && EXTRA("Work:F") && cpFull == FALSE);
    system("mkdir -p Work:H"); breakIn = "Games/A/Alpha"; RUN_COPY("Work:H"); check("a drawer that can't be read to its end is reported", cpFailed == 1 && ask("could not be copied") && said("COULD NOT READ ALL OF")); breakIn = NULL;
  } else if (!strcmp(scenario, "update")) {
    /* PI0:build/retro_rtg is what the Pi has now, Work:G what this Amiga got of
       an older build and has played with: see run_tests.sh */
#define G "Work:G/WHDLoad/Games/"
#define UPDATE() (askText = NULL, askUnseen = 1, ioErr = 0, DoCopy("rtg"))
#define IS(f, what) (system("grep -qx '" what "' '" f "'") == 0)
#define OLD "Work:G/whdsync_removed/WHDLoad/Games/"
    drive("Work"); put(strBuild, "PI0:build"); put(strCopyDest, "Work:G"); SetV(cyCopyMode, 2); for (i = 0; i < N_DIRS; i++) SetV(chkDir[i], 1);
    system("cp -a Work:G Work:Before");
    breakIn = "Games/A/Alpha"; UPDATE();
    check("a game the Pi can't show all of: nothing is removed from it", THERE(G "A/Alpha/oldfile") && cpRemoved == 0 && THERE(G "A/Alpha/highs")); breakIn = NULL;
    system("rm -rf Work:G && cp -a Work:Before Work:G"); UPDATE(); system("cp -a Work:G Work:Good");
    { int bad = 0, marks = 0, k; for (k = 0; k < 50; k++) { system("rm -rf Work:G && cp -a Work:Before Work:G"); room = k; UPDATE(); room = -1;
        marks += THERE(G "A/Alpha/A314GUI.updating"); UPDATE(); if (system("diff -r Work:Good Work:G >/dev/null") != 0) bad++; }
      check("broken off by a full drive after 0, 1, 2 ... 49 bytes, then done again: always the same as in one go", bad == 0 && marks > 5); }
    check("a newer version: its changed and new files are copied", runState == 0 && !askText && IS(G "A/Alpha/Alpha.slave", "slave v2") && IS(G "A/Alpha/newfile", "new"));
    check("...what is not in it any more is removed, drawers too", !THERE(G "A/Alpha/oldfile") && !THERE(G "A/Alpha/olddir/x") && !THERE(G "A/Alpha/gone") && !THERE(G "A/Alpha/AlphaOld.slave"));
    check("...to a drawer of its own, but never a slave", IS(OLD "A/Alpha/oldfile", "old") && IS(OLD "A/Alpha/gone/deep/y", "y") && system("find Work:G/whdsync_removed -name '*.slave' | grep -q .") != 0);
    check("...saved games and scores stay, also after the stop", IS(G "A/Alpha/highs", "my score") && IS(G "A/Alpha/olddir/save1", "my save") && IS(G "A/Alpha/disk.1", "played disk") && cpKept == 2);
    check("...so do iGame's own files", THERE(G "A/Alpha/igame.data"));
    check("...a file that the new version has an older one of is replaced", IS(G "A/Alpha/level1", "level v2"));
    check("...and no mark is left behind", system("find Work:G | grep -q A314GUI") != 0);
    check("a game that is the same: nothing is touched, not even a file that is not the archive's", IS(G "B/Beta/mynotes", "notes") && IS(G "B/Beta/b.slave", "b"));
    check("new artwork alone: copied, and nothing is removed", IS(G "A/Delta/iGame.iff", "art v2") && THERE(G "A/Delta/extra"));
    check("games this Amiga does not have are not copied, nor their icons and drawers", !THERE(G "C") && !THERE(G "C.info") && !THERE(G "A/Gamma") && !THERE(G "A/Gamma.info") && !THERE("Work:G/WHDLoad/Demos") && !THERE("Work:G/HD_Loaders"));
    check("a game that is only on this Amiga stays", IS(G "A/Mine/m.slave", "mine"));
    check("it says what it did", said("games looked") || said("of the 3 game(s) and demo(s) on this Amiga updated") );
    UPDATE(); check("again: nothing to do", cpCopied == 0 && cpRemoved == 0 && cpUpdated == 0 && cpGames == 3 && IS(G "A/Alpha/highs", "my score"));
    system("rm -rf Work:G && cp -a Work:Before Work:G; chmod a-w PI0:build/retro_rtg/WHDLoad/Games/A/Alpha/Alpha.slave"); UPDATE();
    check("a file the Pi keeps shut: the Pi is asked first", runState == 1 && copyAgain && IS(G "A/Alpha/Alpha.slave", "slave v1"));
    system("chmod u+w PI0:build/retro_rtg/WHDLoad/Games/A/Alpha/Alpha.slave"); out("@@whdsync-exit=0\r\n"); over();
    check("...then it is finished, with the saves still there", IS(G "A/Alpha/Alpha.slave", "slave v2") && IS(G "A/Alpha/highs", "my score") && IS(G "A/Alpha/olddir/save1", "my save") && cpUpdated == 2 && cpGames == 3 && system("find Work:G | grep -q A314GUI") != 0);
    system("rm -rf Work:G && cp -a Work:Before Work:G"); SetV(cyRemoved, 1); UPDATE();
    check("\"Delete them\": deleted, and no drawer is made", !THERE(G "A/Alpha/oldfile") && !THERE("Work:G/whdsync_removed") && IS(G "A/Alpha/highs", "my score"));
    system("rm -rf Work:G && cp -a Work:Before Work:G"); SetV(cyCopyMode, 1); UPDATE();
    check("a full copy brings everything, and removes nothing", THERE(G "C/Zeta/z.slave") && THERE(G "A/Gamma.info") && THERE(G "A/Alpha/oldfile") && IS(G "A/Alpha/Alpha.slave", "slave v2") && cpRemoved == 0);
    SetV(cyCopyMode, 2); system("mkdir -p Work:Empty"); put(strCopyDest, "Work:Empty"); UPDATE(); check("nothing there yet: it says to make a full copy first", cpCopied == 0 && said("Full copy"));
    { FILE *f = fopen("PI0:whdsync/.all.lock.info", "w"); fclose(f); } CopyStr(prefBase, "PI0:whdsync", sizeof prefBase); askUnseen = 0; put(strCopyDest, "Work:G"); askText = NULL; DoCopy("rtg");
    check("while the Pi is building, it asks first", ask("building at this moment") && runState == 0);
  } else if (!strcmp(scenario, "entries")) {
    /* the ways to mount, in order */
    info.di_DevInfo = 0; drive("SYS"); drive("DEVS"); drive("L"); drive("RAM");
    while (TryMount("PI1:")) { printf("%s\n", cur->cmd); cur->busy = FALSE; runState = 0; cur = NULL; }
    return 0;
  } else if (!strcmp(scenario, "text")) {
    /* 26 characters of label, 36 of control, 62 of page: on every screen */
    struct Setting *s; int j, l; const char *p;
    for (i = 0; i < nwid; i++) {
      struct Widget *w = &wid[i];
      if (w->type == W_CHOICE || w->type == W_NUM || w->type == W_STR || (w->type == W_CHECK && !(w->flags & (WF_GROUP | WF_WIDE)))) fits("label", w->label, 25, &bad);
      if (w->type == W_CHECK && (w->flags & WF_WIDE)) fits("option", w->label, 27, &bad);
      if (w->type == W_CHECK && (w->flags & WF_GROUP)) fits("tick box", w->label, w->cols == 2 ? 13 : 8, &bad);
      if (w->type == W_CHOICE) for (j = 0; w->items[j]; j++) fits("choice", w->items[j], 31, &bad);
      if (w->type == W_BUTTON && !(w->pages & PB_BAR)) fits("button", w->label, 26, &bad);
      if (w->type != W_NOTE && w->type != W_VIEW && !w->help) { printf("    no tooltip: %s\n", w->label); bad++; }
      if (w->type == W_NUM) { NumText(w, why, sizeof why); fits("number", why, NUMCH, &bad); w->val = w->max; NumText(w, why, sizeof why); fits("number", why, NUMCH, &bad); }
      for (p = w->help ? w->help : ""; *p; p += l + (p[l] == '\n')) { l = (int)strcspn(p, "\n"); if (l > 60) { printf("    tooltip line too long: %.70s\n", p); bad++; } }
    }
    for (i = 0; helpText[i]; i++) fits("help line", helpText[i][0] == '\1' ? helpText[i] + 1 : helpText[i], 58, &bad);
    for (s = settings; s->key; s++) if (s->page != PG_NONE && !strstr(s->help, s->key)) { printf("    tooltip doesn't name %s\n", s->key); bad++; }
    check("there is room for every control, with some to spare", nwid < MAX_WIDGETS - 10);
    check("every label, choice, button, tooltip and help line fits, and everything has a tooltip", bad == 0);
    bad = 0;
    for (i = 0; i < P_COUNT; i++) {
      int rows = 0, last = 0, col = 0, k;
      for (k = 0; k < nwid; k++) { struct Widget *w = &wid[k]; if ((w->pages & PB_BAR) || !(w->pages & PB(i))) continue;
        if (w->cols > 1 && w->type != W_BIG) { if (w->cols != last || col >= w->cols || (w->flags & WF_LEAD)) { rows++; col = 0; last = w->cols; } col++; }
        else { last = 0; rows += w->rows; } }
      if (rows > 12) { printf("    page %s: %d rows\n", pageName[i], rows); bad++; }
    }
    check("every page fits a 640 x 200 screen (12 rows)", bad == 0);
  } else if (!strcmp(scenario, "suite")) {
    /* PI0: is a folder the test made; the Pi's answers are made up here */
    const char *no = "python3: can't open file '/x/a314_run.py': [Errno 2] No such file or directory\r\n"; int n;
#define DONE(rc) (out(RC_SENTINEL rc "\r\n"), over())
    drive("Work"); strcpy(prefDrive, "PI0:");
    check("the usual folders", !strcmp(T(strPiHome), "/home/pi") && !strcmp(T(strPiScripts), "whdsync/scripts") && !strcmp(T(strBase), "PI0:whdsync") && !strcmp(T(strBuild), "PI0:whdsync/build"));
    check("the filesystem and new versions are on the Set-up page, also without Advanced", (cyFsSetting->pages & PB(P_SETUP)) && (cyFsSetting->pages & PB(P_COLL)) && (cyUpdates->pages & PB(P_SETUP)) && (cyUpdates->pages & PB(P_SYS)) && (PAGES_SIMPLE & PB(P_SETUP)));
    check("newer or not", Newer("0.9.10", "0.9.9") && !Newer("0.9.9", "0.9.10") && !Newer("1.0", "1.0") && Newer("1.0.1", "1.0") && Newer("2", "1.9.9"));
    FirstLook(); check("at the start it looks, and says so only in the status line", runState == 1 && runKind == RUN_SUITE && strstr(cur->cmd, "/home/pi/whdsync/scripts/a314_run.py start.sh --check-update") && nLog == 0 && !lookDue);
    out(no); over(); check("no whdsync there: the folder above is tried, as it was before 0.9.10", runState == 1 && strstr(cur->cmd, " /home/pi/whdsync/a314_run.py start.sh --check-update"));
    out(no); over(); check("not there either: which folder is the drive on the Pi?", runState == 1 && strstr(cur->cmd, " cat /etc/opt/a314/a314fs.conf") && !strcmp(T(strPiScripts), "whdsync/scripts"));
    out("{\"devs\": {\"PI0\": {\"volume\": \"PiDisk\", \"path\": \"/home/mick\"}}}\r\n"); over(); cur->found = TRUE; over();
    check("another user on the Pi: his folder", !strcmp(mountPath, "/home/mick") && runState == 1);
    for (n = 0; n < 4 && runState == 1 && !strstr(cur->cmd, "curl"); n++) { out(no); over(); }
    check("...is where it is put, without a question", runState == 1 && !askText && !strcmp(T(strPiHome), "/home/mick") && strstr(cur->cmd, "pi bash -c \"mkdir -p /home/mick/whdsync/scripts/.n&&cd /home/mick/whdsync/scripts&&curl -fsSL https://codeload.github.com/craziazkowboi/whdsync/tar.gz/main|tar xzC .n --strip=1&&cp -a .n/. .&&rm -r .n&&echo @@ok&&chown -R --ref=../.. ..\""));
    check("...in one piece the pi command can hand on, and nothing in it the Amiga's Shell would change", strlen(cur->cmd) < 255 && !strchr(cur->cmd, '$') && !strchr(cur->cmd, '*'));
    out("bash: line 1: curl: command not found\r\n"); over(); check("no curl: with wget", runState == 1 && strstr(cur->cmd, "wget -qO- https://"));
    out("@@ok\r\n"); over(); check("then everything that is not a script goes one folder up", runState == 1 && strstr(cur->cmd, "--tidy-install") && strcmp(L(nLog - 2), "@@ok"));
    system("mkdir -p PI0:whdsync/scripts; touch PI0:whdsync/scripts/start.sh"); DONE("0");
    check("done: the Set-up page, to choose the filesystem", runState == 0 && page == P_SETUP && strstr(statusText, "Choose the filesystem") && said("whdsync is on the Pi now, in /home/mick/whdsync/scripts"));
    SetV(cyFsSetting, 1); check("...which can be saved there", SaveConf() && access("PI0:whdsync/retroplay.conf", F_OK) == 0);
    /* a newer version */
    DoAction(ID_TOOL + 9); askUnseen = 0; check("the button on the Tools page", runState == 1 && strstr(cur->cmd, "--check-update"));
    out("@@whdsync-release=" APP_RELEASE "," APP_RELEASE "\r\n"); askText = NULL; DONE("0"); check("nothing newer: it says so", strstr(statusText, APP_RELEASE " is the newest version") && !askText && !said("@@whdsync"));
    DoAction(ID_TOOL + 9); out("@@whdsync-release=" APP_RELEASE ",9.9.1\r\n"); DONE("0"); check("a newer one: both versions, and a question", ask("9.9.1") && ask("The Pi has " APP_RELEASE) && runState == 0);
    askUnseen = 1; DoAction(ID_TOOL + 9); out("@@whdsync-release=" APP_RELEASE ",9.9.1\r\n"); DONE("0"); check("...yes: the Pi installs it", runState == 1 && strstr(cur->cmd, "start.sh --update-suite"));
    askText = NULL; DONE("3"); check("that fails: said, and this program stays", strstr(statusText, "not installed") && !wantQuit && !askText);
    /* the new program, on the Pi's drive; ours is a file in this drawer */
    system("echo 9.9.1 > PI0:whdsync/VERSION; { printf '\\000\\000\\003\\363'; head -c 60000 /dev/zero; printf '$VER: A314RetroplayGUI 9.9.1 (1.1.2030)'; } > PI0:whdsync/A314RetroplayGUI; echo old > A314RetroplayGUI");
    DoAction(ID_TOOL + 9); out("@@whdsync-release=" APP_RELEASE ",9.9.1\r\n"); DONE("0"); DONE("0");
    check("it works: this program is replaced as well, and started again on a yes", ask("start the new one") && wantQuit && restartNow && system("cmp -s PI0:whdsync/A314RetroplayGUI A314RetroplayGUI") == 0 && access("A314RetroplayGUI.new", F_OK) != 0);
    wantQuit = restartNow = FALSE; system("echo old > A314RetroplayGUI"); askUnseen = 0; askText = NULL;
    DoAction(ID_TOOL + 9); out("@@whdsync-release=9.9.1,9.9.1\r\n"); DONE("0"); check("only the scripts are newer: asks first", ask("Replace it") && !wantQuit && system("grep -q old A314RetroplayGUI") == 0);
    system("echo rubbish > PI0:whdsync/A314RetroplayGUI"); askUnseen = 1; DoAction(ID_TOOL + 9); out("@@whdsync-release=9.9.1,9.9.1\r\n"); DONE("0");
    check("...a file that is no such program is never taken", !wantQuit && system("grep -q old A314RetroplayGUI") == 0 && said("no usable"));
    SetV(cyUpdates, 1); askText = NULL; LookForNew(TRUE); out("@@whdsync-release=" APP_RELEASE ",9.9.2\r\n"); DONE("0"); check("\"by themselves\": no question", !askText && runState == 1 && strstr(cur->cmd, "--update-suite")); StopRun(); over();
    /* looking by itself: once a day */
    SetV(cyUpdates, 0); n = started; lookDue = TRUE; FirstLook(); check("the same day: not again", started == n);
    prefLooked = -1; SetV(cyUpdates, 2); FirstLook(); check("\"Don't look\": never", started == n);
    system("echo " APP_RELEASE " > PI0:whdsync/VERSION"); SetV(cyUpdates, 0); FirstLook(); check("the next day it does", started == n + 1); n = nLog; CopyStr(before, "What it said", sizeof before); out("ftp trouble\r\n@@whdsync-release=" APP_RELEASE ",-\r\n"); DONE("3"); check("...GitHub does not answer: nothing is said about it", !strcmp(statusText, "What it said") && nLog == n);
    LookForNew(TRUE); askUnseen = 0; askText = NULL; out("Unknown option\r\n"); DONE("0"); check("scripts from before they could say their version: offered too", ask("older than this program"));
    LookForNew(TRUE); seconds += 61; RunTick(); check("no answer in a minute: let go of", runState == 0); con[0].busy = con[1].busy = FALSE;
    /* scripts in some other drawer of the drive */
    system("rm -r PI0:whdsync; mkdir -p PI0:tools/scripts PI0:/tools; touch PI0:tools/scripts/start.sh"); suiteMade = FALSE; otherDone[0] = 0; askText = NULL; askUnseen = 1; seconds = 0; SetV(cyUpdates, S("UPDATE_CHECK")->init);
    DoAction(ID_START); out(no); over(); out(no); over();
    check("another drawer of the Pi's drive has them: that one is offered, and Start goes on", askText && !strcmp(T(strPiScripts), "tools/scripts") && runState == 1 && runKind == RUN_TASK && strstr(cur->cmd, "/home/mick/tools/scripts/a314_run.py")); over();
    put(strPiScripts, "a folder/scripts"); system("rm -r PI0:tools PI0:/tools"); otherDone[0] = 0; DoAction(ID_STATUS); out(no); over(); out(no); over(); check("a folder with a space: said", runState == 0 && ask("has a space in it"));
  } else if (!strcmp(scenario, "show")) {
    /* a window, all of the screen, a screen of its own, a small window, in the
       background: before, during and after a run, on screens of three sizes */
    static struct IntuitionBase ib; static struct GfxBase gb; static const int size[3][2] = { { 640, 200 }, { 640, 256 }, { 1024, 768 } };
    int k, w, h; long l;
    ib.LibNode.lib_Version = 40; IntuitionBase = &ib; gb.DefaultFont = &topaz8; gb.NormalDisplayRows = 256; GfxBase = &gb; timerPort = MakePort();
#define FITS (outside == 0 && drew == 0)
    for (k = 0; k < 3; k++) {
      char what[160]; screen(&wbScreen, size[k][0], size[k][1]); prefShow = -1; prefWinPos[2] = prefSmallPos[2] = 0; smallWanted = FALSE;
      sprintf(what, "%d x %d: ", size[k][0], size[k][1]); bad = !Show(); if (small || showAs != (k == 2 ? SH_WINDOW : SH_FULL)) bad++;
      for (i = 0; i < P_COUNT; i++) { GoPage(i); FlushViews(); } if (!FITS) { printf("    %son opening\n", what); bad++; }
      picks(M_WINDOW); if (!win || small || !sizable || showAs != SH_WINDOW || !FITS) { printf("    %sthe window to resize\n", what); bad++; }
      for (h = minH; h <= size[k][1] - win->TopEdge; h += 7) for (w = minW; w <= size[k][0] - win->LeftEdge; w += 61) { resize(w, h); if (small != (w < fullW || h < fullH)) bad++; }
      if (!FITS) { printf("    %sat some size\n", what); bad++; }
      picks(M_WINDOW); picks(M_SMALL); if (!small || !FITS) { printf("    %sthe small one\n", what); bad++; }
      picks(M_SMALL); if (small || !FITS) { printf("    %sback from the small one\n", what); bad++; }
      picks(M_FULL); if (small || sizable || win->Width != size[k][0] || !FITS) { printf("    %sall of the screen\n", what); bad++; }
      strcat(what, "every page, the window at any size, the small one, all of the screen"); check(what, bad == 0); bad = 0; CloseWin();
    }
    screen(&wbScreen, 640, 256); prefShow = SH_WINDOW; showAs = SH_WINDOW; smallWanted = FALSE; Show();
    check("the menu: no Stop without a run, a tick at how it is shown", !(menuItem[0].Flags & ITEMENABLED) && (menuItem[6].Flags & CHECKED) && !(menuItem[7].Flags & CHECKED));
    /* a screen of its own: the list comes first, with the modes that will do */
    choice = 1; picks(M_OWN);
    check("its own screen: the resolution is chosen first, from those big enough", seen[0] == 2 && !strncmp(seenRow, "RTG:1024x768 ", 13) && strstr(seenRow, "1024 x 768"));
    check("...and it opens with that", ownOne.open && ownOne.id == 0x50001000 && win && win->WScreen == &ownOne.s && win->Width == 1024 && FITS && V(cyShow) == SH_OWN);
    ShowTip("a tooltip", 100, 100); check("...tooltips too", tip && tip->WScreen == &ownOne.s); HideTip();
    picks(M_WINDOW); check("back to a window: the screen is closed", !ownOne.open && win && win->WScreen == &wbScreen.s && windows() == 1);
    seen[0] = 0; picks(M_OWN); check("the next time without asking", ownOne.open && !seen[0]);
    choice = 0; picks(M_MODE); check("another resolution", seen[0] == 2 && ownOne.open && ownOne.id == 0x29000 && win->Height > 200 && FITS);
    choice = -1; picks(M_MODE); check("...or not after all", ownOne.open && ownOne.id == 0x29000 && overlay == OV_NONE);
    { static struct Library asl; asl.lib_Version = 39; AslBase = &asl; aslMode.sm_DisplayID = 0x50001000; aslMode.sm_DisplayDepth = 4; aslSays = 1; seen[0] = 0; picks(M_MODE);
      check("2.1 and later: the system's own requester", !seen[0] && ownOne.id == 0x50001000 && ownOne.s.Width == 1024 && ownOne.s.Height == 768 && prefScreen[3] == 4 && FITS); aslSays = 0; picks(M_MODE); check("...and its Cancel", ownOne.open && ownOne.id == 0x50001000); AslBase = NULL; }
    noOwn = 1; picks(M_WINDOW); picks(M_OWN); check("a mode that is not there any more: on the Workbench, and it says so", win && win->WScreen == &wbScreen.s && showAs == SH_FULL && strstr(statusText, "another resolution") && FITS); noOwn = 0;
    /* a run, in the background */
    picks(M_WINDOW); DoAction(ID_START); check("a run: Stop can be chosen in the menu", runState == 1 && (menuItem[0].Flags & ITEMENABLED));
    DoAction(ID_HIDE); HandleEvents(FALSE);
    check("in the background: no window, an icon that says so", !win && hidden && appIcons == 1 && !strcmp(appIcon, "whdsync: working") && windows() == 0);
    drew = 0; out("[2/5] Downloading - x\r\n"); RunTick(); HandleEvents(FALSE); check("...the run goes on, and nothing is drawn", runState == 1 && drew == 0 && said("[2/5]"));
    does(0, 0, 0, 0); HandleEvents(FALSE); check("a double click on the icon: the window is back, the icon gone", win && !hidden && appIcons == 0 && FITS);
    noIcons = 1; DoAction(ID_HIDE); HandleEvents(FALSE); check("where there are no icons: a very small window", !win && hidden && tiny && windows() == 1 && FITS);
    does(IDCMP_MOUSEBUTTONS, SELECTDOWN, 100, 20); HandleEvents(FALSE); check("...a click in it brings the other back", win && !hidden && !tiny && windows() == 1); noIcons = 0;
    choice = 0; picks(M_OWN); DoAction(ID_HIDE); HandleEvents(FALSE); check("from its own screen: that is closed meanwhile", hidden && !ownOne.open);
    out(RC_SENTINEL "0\r\n"); over(); HandleEvents(FALSE); check("the run is over: the icon says so", hidden && appIcons == 1 && !strcmp(appIcon, "whdsync: finished"));
    choice = 0; seen[1] = 0; l = Ask("_Yes|_No", "A question"); check("a question brings it back, on the screen it was on", l == 1 && seen[1] == 1 && win && !hidden && appIcons == 0 && ownOne.open && FITS);
    /* questions in windows that are too small, or made so */
    picks(M_WINDOW); picks(M_SMALL); seen[1] = 0; l = Ask("_Yes|_No", "A question of\ntwo lines"); check("a question in the small window: it grows for it, and is small again", l == 1 && seen[1] == 1 && small && FITS);
    picks(M_SMALL); shrink = 1; l = Ask("_Yes|_No", "A question"); check("...or is made small meanwhile", l == 1 && !shrink && FITS && windows() == 1);
    choice = 1; hideIt = 1; l = Ask("_Yes|_No", "A question"); check("...or put in the background: the icon says there is one", l == 0 && !hideIt && win && !hidden && !strcmp(appIcon, "whdsync: a question") && FITS);
    /* remembered */
    resize(fullW + 0, fullH + 9); win->LeftEdge = 1; win->TopEdge = 20; choice = 0;
    check("the choice, places and resolution are kept", SavePrefs() && (memset(prefWinPos, 0, sizeof prefWinPos), memset(prefScreen, 0, sizeof prefScreen), prefShow = -1, LoadPrefs(), prefShow == SH_WINDOW && prefWinPos[1] == 20 && prefWinPos[2] == fullW && prefSmallPos[2] > 0 && prefScreen[0] == 0x50001000 && prefScreen[3] == 4));
    picks(M_WINDOW); check("...and used", win->TopEdge == 20 && win->Height == fullH + 9 && !small);
    /* emptying the Output page */
    for (i = 0; i < 40; i++) AddLog("from the run before"); GoPage(P_OUT);
    DoAction(ID_START); check("Start empties the Output page first", runState == 1 && !said("from the run before") && nLog < 10); over();
    AddLog("from the run before"); SetV(chkClear, 0); DoAction(ID_START); for (i = bad = 0; i < nLog; i++) if (strstr(L(i), "from the run before")) bad = 1; check("...unless that is switched off", bad); over();
    picks(M_CLEAR); check("...and the menu does it at any time", nLog == 0);
    /* a narrower page breaks the lines made on a wide one again */
    CloseWin(); screen(&wbScreen, 1024, 768); picks(M_NONE); prefWinPos[2] = 0; Show(); picks(M_FULL); ClearLog(); AddLog("one two three four five six seven eight nine ten eleven twelve thirteen fourteen fifteen sixteen"); i = nLog;
    picks(M_WINDOW); check("lines too long for a narrower page are broken again", i == 1 && nLog == 2 && (int)strlen(L(0)) <= LogCols() && FITS);
    does(IDCMP_CLOSEWINDOW, 0, 0, 0); HandleEvents(FALSE); check("the close gadget", wantQuit); picks(M_HIDE); CloseWin(); EndHide(); check("everything is closed at the end", windows() == 0 && !ownOne.open && appIcons == 0);
  } else { printf("  FAIL no such scenario: %s\n", scenario); fails++; }
  check("nothing is drawn while there is no window", drew == 0);
  return fails ? 1 : 0;
}
