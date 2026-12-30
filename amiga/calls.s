| System calls for A314RetroplayGUI, made by gencalls.py. Arguments come on
| the stack, as C passes them; the library's base goes in a6. The result is
| in d0, and in a0 as well, where this compiler looks for a pointer.
	.section .note.GNU-stack,"",@progbits
	.text

	.globl AbortIO
AbortIO:			| exec.library, -480
	movem.l %a6,-(%sp)
	move.l 8(%sp),%a1
	move.l SysBase,%a6
	jsr -480(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6
	rts

	.globl AddAppIconA
AddAppIconA:			| wb.library, -60
	movem.l %a2/%a3/%a6/%d7,-(%sp)
	move.l 20(%sp),%d0
	move.l 24(%sp),%d1
	move.l 28(%sp),%a0
	move.l 32(%sp),%a1
	move.l 36(%sp),%a2
	move.l 40(%sp),%a3
	move.l 44(%sp),%d7
	move.l WorkbenchBase,%a6
	jsr -60(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a2/%a3/%a6/%d7
	rts

	.globl AllocAslRequest
AllocAslRequest:			| asl.library, -48
	movem.l %a6,-(%sp)
	move.l 8(%sp),%d0
	move.l 12(%sp),%a0
	move.l AslBase,%a6
	jsr -48(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6
	rts

	.globl AllocMem
AllocMem:			| exec.library, -198
	movem.l %a6,-(%sp)
	move.l 8(%sp),%d0
	move.l 12(%sp),%d1
	move.l SysBase,%a6
	jsr -198(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6
	rts

	.globl AllocSignal
AllocSignal:			| exec.library, -330
	movem.l %a6,-(%sp)
	move.l 8(%sp),%d0
	move.l SysBase,%a6
	jsr -330(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6
	rts

	.globl AslRequest
AslRequest:			| asl.library, -60
	movem.l %a6,-(%sp)
	move.l 8(%sp),%a0
	move.l 12(%sp),%a1
	move.l AslBase,%a6
	jsr -60(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6
	rts

	.globl AutoRequest
AutoRequest:			| intuition.library, -348
	movem.l %a2/%a3/%a6/%d2/%d3,-(%sp)
	move.l 24(%sp),%a0
	move.l 28(%sp),%a1
	move.l 32(%sp),%a2
	move.l 36(%sp),%a3
	move.l 40(%sp),%d0
	move.l 44(%sp),%d1
	move.l 48(%sp),%d2
	move.l 52(%sp),%d3
	move.l IntuitionBase,%a6
	jsr -348(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a2/%a3/%a6/%d2/%d3
	rts

	.globl BeginRefresh
BeginRefresh:			| intuition.library, -354
	movem.l %a6,-(%sp)
	move.l 8(%sp),%a0
	move.l IntuitionBase,%a6
	jsr -354(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6
	rts

	.globl CheckIO
CheckIO:			| exec.library, -468
	movem.l %a6,-(%sp)
	move.l 8(%sp),%a1
	move.l SysBase,%a6
	jsr -468(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6
	rts

	.globl ClearMenuStrip
ClearMenuStrip:			| intuition.library, -54
	movem.l %a6,-(%sp)
	move.l 8(%sp),%a0
	move.l IntuitionBase,%a6
	jsr -54(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6
	rts

	.globl Close
Close:			| dos.library, -36
	movem.l %a6,-(%sp)
	move.l 8(%sp),%d1
	move.l DOSBase,%a6
	jsr -36(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6
	rts

	.globl CloseDevice
CloseDevice:			| exec.library, -450
	movem.l %a6,-(%sp)
	move.l 8(%sp),%a1
	move.l SysBase,%a6
	jsr -450(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6
	rts

	.globl CloseFont
CloseFont:			| graphics.library, -78
	movem.l %a6,-(%sp)
	move.l 8(%sp),%a1
	move.l GfxBase,%a6
	jsr -78(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6
	rts

	.globl CloseLibrary
CloseLibrary:			| exec.library, -414
	movem.l %a6,-(%sp)
	move.l 8(%sp),%a1
	move.l SysBase,%a6
	jsr -414(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6
	rts

	.globl CloseScreen
CloseScreen:			| intuition.library, -66
	movem.l %a6,-(%sp)
	move.l 8(%sp),%a0
	move.l IntuitionBase,%a6
	jsr -66(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6
	rts

	.globl CloseWindow
CloseWindow:			| intuition.library, -72
	movem.l %a6,-(%sp)
	move.l 8(%sp),%a0
	move.l IntuitionBase,%a6
	jsr -72(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6
	rts

	.globl CreateDir
CreateDir:			| dos.library, -120
	movem.l %a6,-(%sp)
	move.l 8(%sp),%d1
	move.l DOSBase,%a6
	jsr -120(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6
	rts

	.globl CreateNewProc
CreateNewProc:			| dos.library, -498
	movem.l %a6,-(%sp)
	move.l 8(%sp),%d1
	move.l DOSBase,%a6
	jsr -498(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6
	rts

	.globl CreateProc
CreateProc:			| dos.library, -138
	movem.l %a6/%d2/%d3/%d4,-(%sp)
	move.l 20(%sp),%d1
	move.l 24(%sp),%d2
	move.l 28(%sp),%d3
	move.l 32(%sp),%d4
	move.l DOSBase,%a6
	jsr -138(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6/%d2/%d3/%d4
	rts

	.globl CurrentDir
CurrentDir:			| dos.library, -126
	movem.l %a6,-(%sp)
	move.l 8(%sp),%d1
	move.l DOSBase,%a6
	jsr -126(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6
	rts

	.globl DateStamp
DateStamp:			| dos.library, -192
	movem.l %a6,-(%sp)
	move.l 8(%sp),%d1
	move.l DOSBase,%a6
	jsr -192(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6
	rts

	.globl Delay
Delay:			| dos.library, -198
	movem.l %a6,-(%sp)
	move.l 8(%sp),%d1
	move.l DOSBase,%a6
	jsr -198(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6
	rts

	.globl DeleteFile
DeleteFile:			| dos.library, -72
	movem.l %a6,-(%sp)
	move.l 8(%sp),%d1
	move.l DOSBase,%a6
	jsr -72(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6
	rts

	.globl DeviceProc
DeviceProc:			| dos.library, -174
	movem.l %a6,-(%sp)
	move.l 8(%sp),%d1
	move.l DOSBase,%a6
	jsr -174(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6
	rts

	.globl DupLock
DupLock:			| dos.library, -96
	movem.l %a6,-(%sp)
	move.l 8(%sp),%d1
	move.l DOSBase,%a6
	jsr -96(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6
	rts

	.globl EndRefresh
EndRefresh:			| intuition.library, -366
	movem.l %a6,-(%sp)
	move.l 8(%sp),%a0
	move.l 12(%sp),%d0
	move.l IntuitionBase,%a6
	jsr -366(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6
	rts

	.globl ExNext
ExNext:			| dos.library, -108
	movem.l %a6/%d2,-(%sp)
	move.l 12(%sp),%d1
	move.l 16(%sp),%d2
	move.l DOSBase,%a6
	jsr -108(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6/%d2
	rts

	.globl Examine
Examine:			| dos.library, -102
	movem.l %a6/%d2,-(%sp)
	move.l 12(%sp),%d1
	move.l 16(%sp),%d2
	move.l DOSBase,%a6
	jsr -102(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6/%d2
	rts

	.globl Execute
Execute:			| dos.library, -222
	movem.l %a6/%d2/%d3,-(%sp)
	move.l 16(%sp),%d1
	move.l 20(%sp),%d2
	move.l 24(%sp),%d3
	move.l DOSBase,%a6
	jsr -222(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6/%d2/%d3
	rts

	.globl FindTask
FindTask:			| exec.library, -294
	movem.l %a6,-(%sp)
	move.l 8(%sp),%a1
	move.l SysBase,%a6
	jsr -294(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6
	rts

	.globl Forbid
Forbid:			| exec.library, -132
	movem.l %a6,-(%sp)
	move.l SysBase,%a6
	jsr -132(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6
	rts

	.globl FreeAslRequest
FreeAslRequest:			| asl.library, -54
	movem.l %a6,-(%sp)
	move.l 8(%sp),%a0
	move.l AslBase,%a6
	jsr -54(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6
	rts

	.globl FreeDiskObject
FreeDiskObject:			| icon.library, -90
	movem.l %a6,-(%sp)
	move.l 8(%sp),%a0
	move.l IconBase,%a6
	jsr -90(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6
	rts

	.globl FreeMem
FreeMem:			| exec.library, -210
	movem.l %a6,-(%sp)
	move.l 8(%sp),%a1
	move.l 12(%sp),%d0
	move.l SysBase,%a6
	jsr -210(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6
	rts

	.globl FreeScreenDrawInfo
FreeScreenDrawInfo:			| intuition.library, -696
	movem.l %a6,-(%sp)
	move.l 8(%sp),%a0
	move.l 12(%sp),%a1
	move.l IntuitionBase,%a6
	jsr -696(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6
	rts

	.globl FreeSignal
FreeSignal:			| exec.library, -336
	movem.l %a6,-(%sp)
	move.l 8(%sp),%d0
	move.l SysBase,%a6
	jsr -336(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6
	rts

	.globl GetDefDiskObject
GetDefDiskObject:			| icon.library, -120
	movem.l %a6,-(%sp)
	move.l 8(%sp),%d0
	move.l IconBase,%a6
	jsr -120(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6
	rts

	.globl GetDiskObject
GetDiskObject:			| icon.library, -78
	movem.l %a6,-(%sp)
	move.l 8(%sp),%a0
	move.l IconBase,%a6
	jsr -78(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6
	rts

	.globl GetDisplayInfoData
GetDisplayInfoData:			| graphics.library, -756
	movem.l %a6/%d2,-(%sp)
	move.l 12(%sp),%a0
	move.l 16(%sp),%a1
	move.l 20(%sp),%d0
	move.l 24(%sp),%d1
	move.l 28(%sp),%d2
	move.l GfxBase,%a6
	jsr -756(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6/%d2
	rts

	.globl GetMsg
GetMsg:			| exec.library, -372
	movem.l %a6,-(%sp)
	move.l 8(%sp),%a0
	move.l SysBase,%a6
	jsr -372(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6
	rts

	.globl GetScreenData
GetScreenData:			| intuition.library, -426
	movem.l %a6,-(%sp)
	move.l 8(%sp),%a0
	move.l 12(%sp),%d0
	move.l 16(%sp),%d1
	move.l 20(%sp),%a1
	move.l IntuitionBase,%a6
	jsr -426(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6
	rts

	.globl GetScreenDrawInfo
GetScreenDrawInfo:			| intuition.library, -690
	movem.l %a6,-(%sp)
	move.l 8(%sp),%a0
	move.l IntuitionBase,%a6
	jsr -690(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6
	rts

	.globl GetVPModeID
GetVPModeID:			| graphics.library, -792
	movem.l %a6,-(%sp)
	move.l 8(%sp),%a0
	move.l GfxBase,%a6
	jsr -792(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6
	rts

	.globl IntuiTextLength
IntuiTextLength:			| intuition.library, -330
	movem.l %a6,-(%sp)
	move.l 8(%sp),%a0
	move.l IntuitionBase,%a6
	jsr -330(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6
	rts

	.globl IoErr
IoErr:			| dos.library, -132
	movem.l %a6,-(%sp)
	move.l DOSBase,%a6
	jsr -132(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6
	rts

	.globl ItemAddress
ItemAddress:			| intuition.library, -144
	movem.l %a6,-(%sp)
	move.l 8(%sp),%a0
	move.l 12(%sp),%d0
	move.l IntuitionBase,%a6
	jsr -144(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6
	rts

	.globl Lock
Lock:			| dos.library, -84
	movem.l %a6/%d2,-(%sp)
	move.l 12(%sp),%d1
	move.l 16(%sp),%d2
	move.l DOSBase,%a6
	jsr -84(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6/%d2
	rts

	.globl LockPubScreen
LockPubScreen:			| intuition.library, -510
	movem.l %a6,-(%sp)
	move.l 8(%sp),%a0
	move.l IntuitionBase,%a6
	jsr -510(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6
	rts

	.globl Move
Move:			| graphics.library, -240
	movem.l %a6,-(%sp)
	move.l 8(%sp),%a1
	move.l 12(%sp),%d0
	move.l 16(%sp),%d1
	move.l GfxBase,%a6
	jsr -240(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6
	rts

	.globl NextDisplayInfo
NextDisplayInfo:			| graphics.library, -732
	movem.l %a6,-(%sp)
	move.l 8(%sp),%d0
	move.l GfxBase,%a6
	jsr -732(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6
	rts

	.globl Open
Open:			| dos.library, -30
	movem.l %a6/%d2,-(%sp)
	move.l 12(%sp),%d1
	move.l 16(%sp),%d2
	move.l DOSBase,%a6
	jsr -30(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6/%d2
	rts

	.globl OpenDevice
OpenDevice:			| exec.library, -444
	movem.l %a6,-(%sp)
	move.l 8(%sp),%a0
	move.l 12(%sp),%d0
	move.l 16(%sp),%a1
	move.l 20(%sp),%d1
	move.l SysBase,%a6
	jsr -444(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6
	rts

	.globl OpenFont
OpenFont:			| graphics.library, -72
	movem.l %a6,-(%sp)
	move.l 8(%sp),%a0
	move.l GfxBase,%a6
	jsr -72(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6
	rts

	.globl OpenLibrary
OpenLibrary:			| exec.library, -552
	movem.l %a6,-(%sp)
	move.l 8(%sp),%a1
	move.l 12(%sp),%d0
	move.l SysBase,%a6
	jsr -552(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6
	rts

	.globl OpenScreen
OpenScreen:			| intuition.library, -198
	movem.l %a6,-(%sp)
	move.l 8(%sp),%a0
	move.l IntuitionBase,%a6
	jsr -198(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6
	rts

	.globl OpenScreenTagList
OpenScreenTagList:			| intuition.library, -612
	movem.l %a6,-(%sp)
	move.l 8(%sp),%a0
	move.l 12(%sp),%a1
	move.l IntuitionBase,%a6
	jsr -612(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6
	rts

	.globl OpenWindow
OpenWindow:			| intuition.library, -204
	movem.l %a6,-(%sp)
	move.l 8(%sp),%a0
	move.l IntuitionBase,%a6
	jsr -204(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6
	rts

	.globl OpenWindowTagList
OpenWindowTagList:			| intuition.library, -606
	movem.l %a6,-(%sp)
	move.l 8(%sp),%a0
	move.l 12(%sp),%a1
	move.l IntuitionBase,%a6
	jsr -606(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6
	rts

	.globl ParentDir
ParentDir:			| dos.library, -210
	movem.l %a6,-(%sp)
	move.l 8(%sp),%d1
	move.l DOSBase,%a6
	jsr -210(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6
	rts

	.globl Permit
Permit:			| exec.library, -138
	movem.l %a6,-(%sp)
	move.l SysBase,%a6
	jsr -138(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6
	rts

	.globl PutDiskObject
PutDiskObject:			| icon.library, -84
	movem.l %a6,-(%sp)
	move.l 8(%sp),%a0
	move.l 12(%sp),%a1
	move.l IconBase,%a6
	jsr -84(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6
	rts

	.globl PutMsg
PutMsg:			| exec.library, -366
	movem.l %a6,-(%sp)
	move.l 8(%sp),%a0
	move.l 12(%sp),%a1
	move.l SysBase,%a6
	jsr -366(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6
	rts

	.globl RawKeyConvert
RawKeyConvert:			| console.library, -48
	movem.l %a2/%a6,-(%sp)
	move.l 12(%sp),%a0
	move.l 16(%sp),%a1
	move.l 20(%sp),%d1
	move.l 24(%sp),%a2
	move.l ConsoleDevice,%a6
	jsr -48(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a2/%a6
	rts

	.globl Read
Read:			| dos.library, -42
	movem.l %a6/%d2/%d3,-(%sp)
	move.l 16(%sp),%d1
	move.l 20(%sp),%d2
	move.l 24(%sp),%d3
	move.l DOSBase,%a6
	jsr -42(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6/%d2/%d3
	rts

	.globl RectFill
RectFill:			| graphics.library, -306
	movem.l %a6/%d2/%d3,-(%sp)
	move.l 16(%sp),%a1
	move.l 20(%sp),%d0
	move.l 24(%sp),%d1
	move.l 28(%sp),%d2
	move.l 32(%sp),%d3
	move.l GfxBase,%a6
	jsr -306(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6/%d2/%d3
	rts

	.globl RemoveAppIcon
RemoveAppIcon:			| wb.library, -66
	movem.l %a6,-(%sp)
	move.l 8(%sp),%a0
	move.l WorkbenchBase,%a6
	jsr -66(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6
	rts

	.globl Rename
Rename:			| dos.library, -78
	movem.l %a6/%d2,-(%sp)
	move.l 12(%sp),%d1
	move.l 16(%sp),%d2
	move.l DOSBase,%a6
	jsr -78(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6/%d2
	rts

	.globl ReplyMsg
ReplyMsg:			| exec.library, -378
	movem.l %a6,-(%sp)
	move.l 8(%sp),%a1
	move.l SysBase,%a6
	jsr -378(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6
	rts

	.globl SendIO
SendIO:			| exec.library, -462
	movem.l %a6,-(%sp)
	move.l 8(%sp),%a1
	move.l SysBase,%a6
	jsr -462(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6
	rts

	.globl SetAPen
SetAPen:			| graphics.library, -342
	movem.l %a6,-(%sp)
	move.l 8(%sp),%a1
	move.l 12(%sp),%d0
	move.l GfxBase,%a6
	jsr -342(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6
	rts

	.globl SetBPen
SetBPen:			| graphics.library, -348
	movem.l %a6,-(%sp)
	move.l 8(%sp),%a1
	move.l 12(%sp),%d0
	move.l GfxBase,%a6
	jsr -348(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6
	rts

	.globl SetComment
SetComment:			| dos.library, -180
	movem.l %a6/%d2,-(%sp)
	move.l 12(%sp),%d1
	move.l 16(%sp),%d2
	move.l DOSBase,%a6
	jsr -180(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6/%d2
	rts

	.globl SetDrMd
SetDrMd:			| graphics.library, -354
	movem.l %a6,-(%sp)
	move.l 8(%sp),%a1
	move.l 12(%sp),%d0
	move.l GfxBase,%a6
	jsr -354(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6
	rts

	.globl SetFileDate
SetFileDate:			| dos.library, -396
	movem.l %a6/%d2,-(%sp)
	move.l 12(%sp),%d1
	move.l 16(%sp),%d2
	move.l DOSBase,%a6
	jsr -396(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6/%d2
	rts

	.globl SetFont
SetFont:			| graphics.library, -66
	movem.l %a6,-(%sp)
	move.l 8(%sp),%a1
	move.l 12(%sp),%a0
	move.l GfxBase,%a6
	jsr -66(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6
	rts

	.globl SetMenuStrip
SetMenuStrip:			| intuition.library, -264
	movem.l %a6,-(%sp)
	move.l 8(%sp),%a0
	move.l 12(%sp),%a1
	move.l IntuitionBase,%a6
	jsr -264(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6
	rts

	.globl SetProtection
SetProtection:			| dos.library, -186
	movem.l %a6/%d2,-(%sp)
	move.l 12(%sp),%d1
	move.l 16(%sp),%d2
	move.l DOSBase,%a6
	jsr -186(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6/%d2
	rts

	.globl SetWindowTitles
SetWindowTitles:			| intuition.library, -276
	movem.l %a2/%a6,-(%sp)
	move.l 12(%sp),%a0
	move.l 16(%sp),%a1
	move.l 20(%sp),%a2
	move.l IntuitionBase,%a6
	jsr -276(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a2/%a6
	rts

	.globl Signal
Signal:			| exec.library, -324
	movem.l %a6,-(%sp)
	move.l 8(%sp),%a1
	move.l 12(%sp),%d0
	move.l SysBase,%a6
	jsr -324(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6
	rts

	.globl SystemTagList
SystemTagList:			| dos.library, -606
	movem.l %a6/%d2,-(%sp)
	move.l 12(%sp),%d1
	move.l 16(%sp),%d2
	move.l DOSBase,%a6
	jsr -606(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6/%d2
	rts

	.globl Text
Text:			| graphics.library, -60
	movem.l %a6,-(%sp)
	move.l 8(%sp),%a1
	move.l 12(%sp),%a0
	move.l 16(%sp),%d0
	move.l GfxBase,%a6
	jsr -60(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6
	rts

	.globl TypeOfMem
TypeOfMem:			| exec.library, -534
	movem.l %a6,-(%sp)
	move.l 8(%sp),%a1
	move.l SysBase,%a6
	jsr -534(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6
	rts

	.globl UnLock
UnLock:			| dos.library, -90
	movem.l %a6,-(%sp)
	move.l 8(%sp),%d1
	move.l DOSBase,%a6
	jsr -90(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6
	rts

	.globl UnlockPubScreen
UnlockPubScreen:			| intuition.library, -516
	movem.l %a6,-(%sp)
	move.l 8(%sp),%a0
	move.l 12(%sp),%a1
	move.l IntuitionBase,%a6
	jsr -516(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6
	rts

	.globl Wait
Wait:			| exec.library, -318
	movem.l %a6,-(%sp)
	move.l 8(%sp),%d0
	move.l SysBase,%a6
	jsr -318(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6
	rts

	.globl WaitIO
WaitIO:			| exec.library, -474
	movem.l %a6,-(%sp)
	move.l 8(%sp),%a1
	move.l SysBase,%a6
	jsr -474(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6
	rts

	.globl WaitPort
WaitPort:			| exec.library, -384
	movem.l %a6,-(%sp)
	move.l 8(%sp),%a0
	move.l SysBase,%a6
	jsr -384(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6
	rts

	.globl WindowLimits
WindowLimits:			| intuition.library, -318
	movem.l %a6/%d2/%d3,-(%sp)
	move.l 16(%sp),%a0
	move.l 20(%sp),%d0
	move.l 24(%sp),%d1
	move.l 28(%sp),%d2
	move.l 32(%sp),%d3
	move.l IntuitionBase,%a6
	jsr -318(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6/%d2/%d3
	rts

	.globl Write
Write:			| dos.library, -48
	movem.l %a6/%d2/%d3,-(%sp)
	move.l 16(%sp),%d1
	move.l 20(%sp),%d2
	move.l 24(%sp),%d3
	move.l DOSBase,%a6
	jsr -48(%a6)
	move.l %d0,%a0
	movem.l (%sp)+,%a6/%d2/%d3
	rts
