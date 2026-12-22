/* Start-up code for the A314RetroplayGUI supplied in the main folder: what an
   Amiga compiler's own library would do. It opens dos.library, takes the
   message Workbench sends a program it starts, or splits up the Shell's
   command line, and calls main(). Nothing here needs more than Kickstart
   1.2. The few C library functions the program uses are here too, and
   32-bit multiply and divide, which the 68000 has no instructions for. */
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/execbase.h>
#include <dos/dos.h>
#include <dos/dosextens.h>
#include <workbench/startup.h>
#include <proto/exec.h>
#include <proto/dos.h>

struct ExecBase *SysBase;
struct DosLibrary *DOSBase;
extern int main(int argc, char **argv);

int run_program(void);
int with_stack(void);

/* A Shell gives a program 4 KB of stack. That is too little for the newer
   systems' windows and requesters, so the program runs on one of its own. */
#define STACK 16384
extern int on_stack(void *top);

/* The very first instruction of the program */
__asm__(".section .text.unlikely,\"ax\"\n"
        "\t.globl _start\n"
        "_start:\n"
        "\tmovem.l %d2-%d7/%a2-%a6,-(%sp)\n"
        "\tjsr with_stack\n"
        "\tmovem.l (%sp)+,%d2-%d7/%a2-%a6\n"
        "\trts\n"
        "\t.text\n"
        "on_stack:\n"                       /* run_program() on the stack given */
        "\tmove.l 4(%sp),%d0\n"
        "\tmove.l %sp,%a0\n"
        "\tmove.l %d0,%sp\n"
        "\tmove.l %a0,-(%sp)\n"
        "\tjsr run_program\n"
        "\tmove.l (%sp),%sp\n"
        "\trts\n");

static struct WBStartup *wbMsg = NULL;

int with_stack(void)
{
    struct Task *me;
    APTR low, high;
    char *mem;
    int rc = 20;
    SysBase = *(struct ExecBase **)4UL;
    me = FindTask(NULL);
    mem = (char *)AllocMem(STACK, MEMF_PUBLIC);
    if (!mem) return rc;
    Forbid();                                /* (the two bounds and sp change together) */
    low = me->tc_SPLower;
    high = me->tc_SPUpper;
    me->tc_SPLower = mem;
    me->tc_SPUpper = mem + STACK;
    rc = on_stack(mem + STACK);
    me->tc_SPLower = low;
    me->tc_SPUpper = high;
    Permit();
    FreeMem(mem, STACK);
    if (wbMsg) { Forbid(); ReplyMsg((struct Message *)wbMsg); }   /* Workbench may now unload us */
    return rc;
}

int run_program(void)
{
    struct Process *me;
    struct WBStartup *wb = NULL;
    static char name[256];
    static char *argv[2];
    int rc = 20;

    Permit();                                /* on the new stack now */
    me = (struct Process *)FindTask(NULL);
    if (!me->pr_CLI) {
        WaitPort(&me->pr_MsgPort);
        wb = (struct WBStartup *)GetMsg(&me->pr_MsgPort);
    }
    DOSBase = (struct DosLibrary *)OpenLibrary((STRPTR)"dos.library", 33);
    if (DOSBase) {
        if (wb) rc = main(0, (char **)wb);
        else {
            /* only the program's own name is wanted */
            struct CommandLineInterface *cli = (struct CommandLineInterface *)BADDR(me->pr_CLI);
            const UBYTE *b = (const UBYTE *)BADDR(cli->cli_CommandName);
            int i, n = b ? b[0] : 0;
            for (i = 0; i < n && i < 255; i++) name[i] = (char)b[i + 1];
            name[i] = 0;
            argv[0] = name;
            rc = main(1, argv);
        }
        CloseLibrary((struct Library *)DOSBase);
    }
    Forbid();                                /* until back on the old one */
    if (wb) wbMsg = wb;
    return rc;
}

unsigned long strlen(const char *s) { const char *p = s; while (*p) p++; return (unsigned long)(p - s); }
int strcmp(const char *a, const char *b)
{
    while (*a && *a == *b) { a++; b++; }
    return (int)(unsigned char)*a - (int)(unsigned char)*b;
}
int strncmp(const char *a, const char *b, unsigned long n)
{
    while (n && *a && *a == *b) { a++; b++; n--; }
    return n ? (int)(unsigned char)*a - (int)(unsigned char)*b : 0;
}
char *strchr(const char *s, int c)
{
    for (;; s++) { if (*s == (char)c) return (char *)s; if (!*s) return NULL; }
}
char *strstr(const char *s, const char *t)
{
    unsigned long n = strlen(t);
    for (; *s; s++) if (!strncmp(s, t, n)) return (char *)s;
    return n ? NULL : (char *)s;
}
void *memcpy(void *d, const void *s, unsigned long n)
{
    char *a = (char *)d; const char *b = (const char *)s;
    while (n--) *a++ = *b++;
    return d;
}
void *memmove(void *d, const void *s, unsigned long n)
{
    char *a = (char *)d; const char *b = (const char *)s;
    if (a <= b) while (n--) *a++ = *b++;
    else while (n--) a[n] = b[n];
    return d;
}
void *memset(void *d, int c, unsigned long n)
{
    char *a = (char *)d;
    while (n--) *a++ = (char)c;
    return d;
}

/* (In assembly, because the compiler would turn a 32-bit multiply in C into
   a call to this very function.) */
__asm__("\t.globl __mulsi3\n"
        "__mulsi3:\n"
        "\tmove.w 4(%sp),%d0\n"
        "\tmulu.w 10(%sp),%d0\n"
        "\tmove.w 6(%sp),%d1\n"
        "\tmulu.w 8(%sp),%d1\n"
        "\tadd.w %d1,%d0\n"
        "\tswap %d0\n"
        "\tclr.w %d0\n"
        "\tmove.w 6(%sp),%d1\n"
        "\tmulu.w 10(%sp),%d1\n"
        "\tadd.l %d1,%d0\n"
        "\trts\n");
static unsigned long divide(unsigned long n, unsigned long d, unsigned long *rest)
{
    unsigned long q = 0, r = 0;
    int i;
    for (i = 0; i < 32; i++) {
        r = (r << 1) | (n >> 31);
        n <<= 1;
        q <<= 1;
        if (r >= d) { r -= d; q |= 1; }
    }
    *rest = r;
    return q;
}
unsigned long __udivsi3(unsigned long n, unsigned long d) { unsigned long r; return divide(n, d, &r); }
unsigned long __umodsi3(unsigned long n, unsigned long d) { unsigned long r; divide(n, d, &r); return r; }
long __divsi3(long n, long d)
{
    unsigned long r, q = divide(n < 0 ? 0UL - (unsigned long)n : (unsigned long)n,
                                d < 0 ? 0UL - (unsigned long)d : (unsigned long)d, &r);
    return (n < 0) != (d < 0) ? -(long)q : (long)q;
}
long __modsi3(long n, long d)
{
    unsigned long r;
    divide(n < 0 ? 0UL - (unsigned long)n : (unsigned long)n, d < 0 ? 0UL - (unsigned long)d : (unsigned long)d, &r);
    return n < 0 ? -(long)r : (long)r;
}
