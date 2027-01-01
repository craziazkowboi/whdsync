#ifndef AMIGA_STUB_H
#define AMIGA_STUB_H
/* Stand-in Amiga declarations, so tests/run_tests.sh can compile
   a314_retroplay_gui.c with the build machine's own C compiler.

   NOT the real headers. The types and function signatures follow the NDK
   3.x, so a syntax slip, a C99-ism or a wrong argument type shows up here.
   The numbers are the real ones where the program's behaviour depends on
   them (packet types, key codes) and placeholders elsewhere: nothing
   compiled against this file can run on an Amiga. The real program is built
   by amiga/build.sh with the NDK. */
#include <stddef.h>
typedef unsigned long ULONG; typedef long LONG; typedef unsigned short UWORD; typedef short WORD;
typedef unsigned char UBYTE; typedef signed char BYTE; typedef short BOOL; typedef void *APTR;
typedef unsigned char *STRPTR; typedef long BPTR; typedef ULONG Tag;
#define TRUE 1
#define FALSE 0
#define BADDR(b) ((APTR)((ULONG)(b) << 2))
#define MKBADDR(p) ((LONG)((ULONG)(p) >> 2))
struct TagItem { Tag ti_Tag; ULONG ti_Data; };
#define TAG_DONE 0UL
#define TAG_IGNORE 1UL
#define TAG_USER 0x80000000UL
/* exec */
struct Node { struct Node *ln_Succ, *ln_Pred; UBYTE ln_Type; BYTE ln_Pri; char *ln_Name; };
struct List { struct Node *lh_Head, *lh_Tail, *lh_TailPred; UBYTE lh_Type, l_pad; };
struct Task { struct Node tc_Node; };
struct MsgPort { struct Node mp_Node; UBYTE mp_Flags; UBYTE mp_SigBit; void *mp_SigTask; struct List mp_MsgList; };
struct Message { struct Node mn_Node; struct MsgPort *mn_ReplyPort; UWORD mn_Length; };
struct Library { struct Node lib_Node; UWORD lib_Version; };
struct Device { struct Library dd_Library; };
struct IORequest { struct Message io_Message; struct Device *io_Device; void *io_Unit; UWORD io_Command; UBYTE io_Flags; BYTE io_Error; };
struct IOStdReq { struct Message io_Message; struct Device *io_Device; void *io_Unit; UWORD io_Command; UBYTE io_Flags; BYTE io_Error; ULONG io_Actual, io_Length; APTR io_Data; ULONG io_Offset; };
struct timeval { ULONG tv_secs; ULONG tv_micro; };
struct timerequest { struct IORequest tr_node; struct timeval tr_time; };
#define NT_MSGPORT 4
#define NT_MESSAGE 5
#define PA_SIGNAL 0
#define PA_IGNORE 2
#define TR_ADDREQUEST 9
#define UNIT_VBLANK 1
#define TIMERNAME "timer.device"
#define MEMF_PUBLIC 1L
#define MEMF_CLEAR (1L<<16)
#define SIGBREAKF_CTRL_C (1L<<12)
/* dos */
struct DateStamp { LONG ds_Days; LONG ds_Minute; LONG ds_Tick; };
#define TICKS_PER_SECOND 50
struct FileLock { BPTR fl_Link; LONG fl_Key, fl_Access; APTR fl_Task; BPTR fl_Volume; };
struct FileInfoBlock { LONG fib_DiskKey; LONG fib_DirEntryType; char fib_FileName[108]; LONG fib_Protection;
  LONG fib_EntryType; LONG fib_Size; LONG fib_NumBlocks; struct DateStamp fib_Date; char fib_Comment[80]; };
struct FileHandle { struct Message *fh_Link; struct MsgPort *fh_Port, *fh_Type; LONG fh_Buf, fh_Pos, fh_End, fh_Funcs, fh_Func2, fh_Func3, fh_Arg1, fh_Arg2; };
struct DosPacket { struct Message *dp_Link; struct MsgPort *dp_Port; LONG dp_Type, dp_Res1, dp_Res2, dp_Arg1, dp_Arg2, dp_Arg3, dp_Arg4, dp_Arg5, dp_Arg6, dp_Arg7; };
struct StandardPacket { struct Message sp_Msg; struct DosPacket sp_Pkt; };
struct Process { struct Task pr_Task; struct MsgPort pr_MsgPort; BPTR pr_CLI; APTR pr_WindowPtr; };
struct DosLibrary { struct Library dl_lib; APTR dl_Root; };
struct RootNode { BPTR rn_TaskArray; BPTR rn_Info; };
struct DosInfo { BPTR di_McName; BPTR di_DevInfo; };
struct DeviceList { BPTR dl_Next; LONG dl_Type; struct MsgPort *dl_Task; BPTR dl_Name; LONG dl_DiskType; };
#define DLT_DEVICE 0
#define DLT_DIRECTORY 1
struct DeviceNode { BPTR dn_Next; LONG dn_Type; struct MsgPort *dn_Task; BPTR dn_Name; BPTR dn_Startup; };
struct FileSysStartupMsg { ULONG fssm_Unit; BPTR fssm_Device, fssm_Environ; ULONG fssm_Flags; };
#define DE_DOSTYPE 16
#define DLT_VOLUME 2
#define DOSTRUE (-1L)
#define DOSFALSE 0L
#define MODE_OLDFILE 1005
#define MODE_NEWFILE 1006
#define ACCESS_READ -2
#define ERROR_ACTION_NOT_KNOWN 209
#define ERROR_DISK_FULL 221
#define ERROR_NO_MORE_ENTRIES 232
#define ACTION_WAIT_CHAR 20
#define ACTION_SET_DATE 34
#define ACTION_READ 'R'
#define ACTION_WRITE 'W'
#define ACTION_SCREEN_MODE 994
#define ACTION_CHANGE_SIGNAL 995
#define ACTION_FINDUPDATE 1004
#define ACTION_FINDINPUT 1005
#define ACTION_FINDOUTPUT 1006
#define ACTION_END 1007
#define ACTION_SEEK 1008
#define SYS_Input (TAG_USER + 33)
#define SYS_Output (TAG_USER + 34)
#define NP_Entry (TAG_USER + 1003)
#define NP_StackSize (TAG_USER + 1011)
#define NP_Name (TAG_USER + 1012)
#define NP_Cli (TAG_USER + 1018)
/* graphics and intuition */
struct TextAttr { STRPTR ta_Name; UWORD ta_YSize; UBYTE ta_Style, ta_Flags; };
struct TextFont { UWORD tf_YSize; UBYTE tf_Style, tf_Flags; UWORD tf_XSize, tf_Baseline; };
struct RastPort { UWORD *AreaPtrn; BYTE AreaPtSz; struct TextFont *Font; };
#define SetAfPt(w,p,n) {(w)->AreaPtrn = p;(w)->AreaPtSz = n;}
#define JAM1 0
#define JAM2 1
#define FPF_ROMFONT 1
#define FPF_PROPORTIONAL 0x20
struct GfxBase { struct Library LibNode; struct TextFont *DefaultFont; UWORD NormalDisplayRows; };
struct IntuitionBase { struct Library LibNode; };
struct BitMap { UBYTE Depth; };
struct ViewPort { struct ViewPort *Next; };
struct Screen { WORD Width, Height; UWORD Flags; BYTE BarHeight, WBorTop, WBorLeft, WBorRight, WBorBottom; struct TextAttr *Font; struct ViewPort ViewPort; struct BitMap BitMap; };
struct NewScreen { WORD LeftEdge, TopEdge, Width, Height, Depth; UBYTE DetailPen, BlockPen; UWORD ViewModes, Type; struct TextAttr *Font; UBYTE *DefaultTitle; APTR Gadgets; struct BitMap *CustomBitMap; };
#define HIRES 0x8000
#define LACE 4
#define SA_Width (TAG_USER + 35)
#define SA_Height (TAG_USER + 36)
#define SA_Depth (TAG_USER + 37)
#define SA_Title (TAG_USER + 40)
#define SA_Type (TAG_USER + 45)
#define SA_DisplayID (TAG_USER + 50)
#define SA_Pens (TAG_USER + 58)
#define SA_AutoScroll (TAG_USER + 57)
#define SA_SharePens (TAG_USER + 64)
#define SA_FullPalette (TAG_USER + 59)
#define INVALID_ID ~0
#define MONITOR_ID_MASK 0xFFFF1000
#define DEFAULT_MONITOR_ID 0
#define DTAG_DISP 0x80000000UL
#define DTAG_DIMS 0x80001000UL
#define DTAG_NAME 0x80003000UL
#define DIPF_IS_DUALPF 2
#define DIPF_IS_PF2PRI 4
#define DIPF_IS_HAM 8
#define DIPF_IS_EXTRAHALFBRITE 0x1000
struct Rectangle { WORD MinX, MinY, MaxX, MaxY; };
struct DisplayInfo { UWORD NotAvailable; ULONG PropertyFlags; };
struct DimensionInfo { UWORD MaxDepth; struct Rectangle Nominal, TxtOScan; };
struct NameInfo { UBYTE Name[32]; };
struct DrawInfo { UWORD dri_NumPens; UWORD *dri_Pens; };
struct Window { WORD LeftEdge, TopEdge, Width, Height, MouseY, MouseX; struct RastPort *RPort; BYTE BorderLeft, BorderTop, BorderRight, BorderBottom; struct MsgPort *UserPort; struct Screen *WScreen; };
struct NewWindow { WORD LeftEdge, TopEdge, Width, Height; UBYTE DetailPen, BlockPen; ULONG IDCMPFlags, Flags; APTR FirstGadget, CheckMark; UBYTE *Title; struct Screen *Screen; APTR BitMap; WORD MinWidth, MinHeight; UWORD MaxWidth, MaxHeight, Type; };
struct IntuiMessage { struct Message ExecMessage; ULONG Class; UWORD Code, Qualifier; APTR IAddress; WORD MouseX, MouseY; };
struct IntuiText { UBYTE FrontPen, BackPen, DrawMode; WORD LeftEdge, TopEdge; struct TextAttr *ITextFont; UBYTE *IText; struct IntuiText *NextText; };
struct Image { WORD LeftEdge, TopEdge, Width, Height, Depth; UWORD *ImageData; UBYTE PlanePick, PlaneOnOff; struct Image *NextImage; };
struct MenuItem { struct MenuItem *NextItem; WORD LeftEdge, TopEdge, Width, Height; UWORD Flags; LONG MutualExclude; APTR ItemFill, SelectFill; BYTE Command; struct MenuItem *SubItem; UWORD NextSelect; };
struct Menu { struct Menu *NextMenu; WORD LeftEdge, TopEdge, Width, Height; UWORD Flags; BYTE *MenuName; struct MenuItem *FirstItem; WORD JazzX, JazzY, BeatX, BeatY; };
enum { CHECKIT = 1, ITEMTEXT = 2, COMMSEQ = 4, ITEMENABLED = 0x10, HIGHCOMP = 0x40, HIGHNONE = 0xC0, CHECKED = 0x100, MENUENABLED = 1 };
#define MENUNULL 0xFFFF
#define CHECKWIDTH 19
#define COMMWIDTH 27
struct InputEvent { struct InputEvent *ie_NextEvent; UBYTE ie_Class, ie_SubClass; UWORD ie_Code, ie_Qualifier; APTR ie_EventAddress; };
enum { DETAILPEN, BLOCKPEN, TEXTPEN, SHINEPEN, SHADOWPEN, FILLPEN, FILLTEXTPEN, BACKGROUNDPEN, HIGHLIGHTTEXTPEN, BARDETAILPEN };
#define WBENCHSCREEN 1
#define PUBLICSCREEN 2
#define CUSTOMSCREEN 15
#define SCREENTYPE 15
#define WA_PubScreen (TAG_USER + 121)
#define WA_Zoom (TAG_USER + 125)
#define WA_NewLookMenus (TAG_USER + 147)
enum { IDCMP_NEWSIZE = 2, IDCMP_REFRESHWINDOW = 4, IDCMP_MOUSEBUTTONS = 8, IDCMP_CLOSEWINDOW = 512, IDCMP_RAWKEY = 1024,
 IDCMP_MENUPICK = 0x100, IDCMP_INACTIVEWINDOW = 0x80000, IDCMP_INTUITICKS = 0x400000 };
enum { WFLG_SIZEGADGET = 1, WFLG_DRAGBAR = 2, WFLG_DEPTHGADGET = 4, WFLG_CLOSEGADGET = 8, WFLG_SIZEBBOTTOM = 32,
 WFLG_SMART_REFRESH = 0, WFLG_BORDERLESS = 0x800, WFLG_ACTIVATE = 0x1000, WFLG_NOCAREREFRESH = 0x20000 };
#define SELECTDOWN 0x68
#define SELECTUP 0xE8
#define CURSORUP 0x4C
#define CURSORDOWN 0x4D
#define CURSORRIGHT 0x4E
#define CURSORLEFT 0x4F
#define IECLASS_RAWKEY 1
#define IEQUALIFIER_LSHIFT 1
#define IEQUALIFIER_RSHIFT 2
#define IEQUALIFIER_LCOMMAND 0x40
#define IEQUALIFIER_RCOMMAND 0x80
/* asl */
struct FileRequester { STRPTR fr_File, fr_Drawer; };
struct ScreenModeRequester { ULONG sm_DisplayID, sm_DisplayWidth, sm_DisplayHeight; UWORD sm_DisplayDepth; };
#define ASL_FileRequest 0
#define ASL_ScreenModeRequest 2
#define ASLSM_TitleText (TAG_USER + 0x80001)
#define ASLSM_Window (TAG_USER + 0x80002)
#define ASLSM_InitialDisplayID (TAG_USER + 0x80064)
#define ASLSM_InitialDisplayWidth (TAG_USER + 0x80065)
#define ASLSM_InitialDisplayHeight (TAG_USER + 0x80066)
#define ASLSM_InitialDisplayDepth (TAG_USER + 0x80067)
#define ASLSM_DoWidth (TAG_USER + 0x8006D)
#define ASLSM_DoDepth (TAG_USER + 0x8006F)
#define ASLSM_MinWidth (TAG_USER + 0x80074)
#define ASLSM_MinHeight (TAG_USER + 0x80076)
#define ASLSM_MinDepth (TAG_USER + 0x80078)
#define ASLFR_TitleText (TAG_USER + 0x80001)
#define ASLFR_Window (TAG_USER + 0x80002)
#define ASLFR_InitialDrawer (TAG_USER + 0x80009)
#define ASLFR_DrawersOnly (TAG_USER + 0x8002F)
/* workbench */
#define WBDRAWER 2
#define WBTOOL 3
#define NO_ICON_POSITION ((LONG)0x80000000)
struct DiskObject { UBYTE do_Type; LONG do_CurrentX, do_CurrentY; };
struct AppIcon;
struct WBArg { BPTR wa_Lock; BYTE *wa_Name; };
struct WBStartup { struct Message sm_Message; struct MsgPort *sm_Process; BPTR sm_Segment; LONG sm_NumArgs; char *sm_ToolWindow; struct WBArg *sm_ArgList; };

extern struct DosLibrary *DOSBase;
struct Library *OpenLibrary(STRPTR, ULONG); void CloseLibrary(struct Library *);
APTR AllocMem(ULONG, ULONG); ULONG TypeOfMem(APTR); void FreeMem(APTR, ULONG); BYTE AllocSignal(LONG); void FreeSignal(LONG);
struct Task *FindTask(STRPTR); void Forbid(void); void Permit(void); void Signal(struct Task *, ULONG); ULONG Wait(ULONG);
void PutMsg(struct MsgPort *, struct Message *); struct Message *GetMsg(struct MsgPort *); void ReplyMsg(struct Message *); struct Message *WaitPort(struct MsgPort *);
BYTE OpenDevice(STRPTR, ULONG, struct IORequest *, ULONG); void CloseDevice(struct IORequest *);
void SendIO(struct IORequest *); struct IORequest *CheckIO(struct IORequest *); BYTE WaitIO(struct IORequest *); void AbortIO(struct IORequest *);
BPTR Open(STRPTR, LONG); LONG Close(BPTR); LONG Read(BPTR, APTR, LONG); LONG Write(BPTR, APTR, LONG);
BPTR Lock(STRPTR, LONG); void UnLock(BPTR); BPTR DupLock(BPTR); BPTR ParentDir(BPTR); BPTR CurrentDir(BPTR);
LONG Examine(BPTR, struct FileInfoBlock *); LONG ExNext(BPTR, struct FileInfoBlock *);
BPTR CreateDir(STRPTR); LONG DeleteFile(STRPTR); LONG Rename(STRPTR, STRPTR); LONG IoErr(void);
LONG SetProtection(STRPTR, LONG); LONG SetFileDate(STRPTR, struct DateStamp *); LONG SetComment(STRPTR, STRPTR);
struct MsgPort *DeviceProc(STRPTR); struct DateStamp *DateStamp(struct DateStamp *);
LONG Execute(STRPTR, BPTR, BPTR); LONG SystemTagList(STRPTR, struct TagItem *);
struct MsgPort *CreateProc(STRPTR, LONG, BPTR, LONG); struct Process *CreateNewProc(struct TagItem *);
void SetAPen(struct RastPort *, ULONG); void SetBPen(struct RastPort *, ULONG); void SetDrMd(struct RastPort *, ULONG);
void Move(struct RastPort *, LONG, LONG); LONG Text(struct RastPort *, STRPTR, ULONG); void RectFill(struct RastPort *, LONG, LONG, LONG, LONG);
struct TextFont *OpenFont(struct TextAttr *); void CloseFont(struct TextFont *); LONG SetFont(struct RastPort *, struct TextFont *);
struct Window *OpenWindow(struct NewWindow *); struct Window *OpenWindowTagList(struct NewWindow *, struct TagItem *); void CloseWindow(struct Window *);
void SetWindowTitles(struct Window *, UBYTE *, UBYTE *); void BeginRefresh(struct Window *); void EndRefresh(struct Window *, LONG);
BOOL AutoRequest(struct Window *, struct IntuiText *, struct IntuiText *, struct IntuiText *, ULONG, ULONG, ULONG, ULONG);
LONG GetScreenData(APTR, ULONG, ULONG, struct Screen *); struct Screen *LockPubScreen(STRPTR); void UnlockPubScreen(STRPTR, struct Screen *);
struct DrawInfo *GetScreenDrawInfo(struct Screen *); void FreeScreenDrawInfo(struct Screen *, struct DrawInfo *);
APTR AllocAslRequest(ULONG, struct TagItem *); void FreeAslRequest(APTR); BOOL AslRequest(APTR, struct TagItem *);
struct Screen *OpenScreen(struct NewScreen *); struct Screen *OpenScreenTagList(struct NewScreen *, struct TagItem *); BOOL CloseScreen(struct Screen *);
ULONG NextDisplayInfo(ULONG); ULONG GetDisplayInfoData(APTR, UBYTE *, ULONG, ULONG, ULONG); LONG GetVPModeID(struct ViewPort *);
BOOL SetMenuStrip(struct Window *, struct Menu *); void ClearMenuStrip(struct Window *); struct MenuItem *ItemAddress(struct Menu *, ULONG);
LONG IntuiTextLength(struct IntuiText *); BOOL WindowLimits(struct Window *, LONG, LONG, ULONG, ULONG); void Delay(LONG);
struct AppIcon *AddAppIconA(ULONG, ULONG, UBYTE *, struct MsgPort *, BPTR, struct DiskObject *, struct TagItem *); BOOL RemoveAppIcon(struct AppIcon *);
LONG RawKeyConvert(struct InputEvent *, STRPTR, LONG, APTR);
#endif
