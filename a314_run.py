#!/usr/bin/env python3
# retroplay-helper: runs one of the scripts for the A314 window on the Amiga
"""Runs one of the whdsync scripts for the A314 window on the Amiga.

    pi python3 /home/pi/whdsync/a314_run.py start.sh --check-server

The A314 "pi" command needs help with three things, which is why the window
does not start the scripts directly:

  * It always reports success. This prints the script's real exit code as the
    last line, "@@whdsync-exit=N", which the window reads and does not show.
  * It ends the run if a letter that takes more than one byte (an accent, a
    tick, a line) arrives in two halves. So everything is passed on as plain
    ASCII: accents are taken off, symbols become + x > - and so on.
  * It gives the script a keyboard nobody is sitting at. Here the script's
    input is empty, so a question is answered with its safe default instead
    of waiting for ever.

Ctrl-C (Stop in the window) goes on to the script, which ends tidily.
Usable from a terminal too. Needs nothing but Python 3.

    python3 a314_run.py --stop

ends whatever this program is running, from anywhere: another window on the
Amiga, or the Pi itself.
"""
import codecs
import errno
import os
import pty
import re
import select
import signal
import struct
import sys
import termios
import time
import unicodedata

MARK = "@@whdsync-exit="
SYMBOLS = {
    "\u2713": "+", "\u2714": "+", "\u2705": "+", "\u2717": "x", "\u2718": "x", "\u274c": "x",
    "\u26a0": "!", "\u2192": ">", "\u2794": ">", "\u2190": "<", "\u2022": "*", "\u00b7": "*",
    "\u2013": "-", "\u2014": "-", "\u2500": "-", "\u2026": "...", "\u2018": "'", "\u2019": "'",
    "\u201c": '"', "\u201d": '"', "\u2591": ".", "\u2592": "#", "\u2593": "#", "\u00a0": " ",
    "\u00df": "ss", "\u00e6": "ae", "\u00c6": "AE", "\u00f8": "o", "\u00d8": "O", "\u0153": "oe",
    "\u00a9": "(c)", "\u00d7": "x", "\ufe0f": "", "\u200b": "",
}
SYMBOLS.update({chr(c): "#" for c in range(0x2580, 0x2590)})        # progress bars
COLOUR = re.compile(r"\x1b\[[0-9;?]*[A-Za-z]")


def plain(text):
    """The text in ASCII, as close as it gets."""
    out = []
    for ch in COLOUR.sub("", text):
        if ord(ch) < 128:
            out.append(ch)
        elif ch in SYMBOLS:
            out.append(SYMBOLS[ch])
        else:
            base = unicodedata.normalize("NFKD", ch).encode("ascii", "ignore").decode()
            # a mark that belongs to the letter before it adds nothing
            out.append(base if base or unicodedata.combining(ch) else "?")
    return "".join(out)


def say(text):
    data = plain(text).encode("ascii")
    while data:
        data = data[os.write(1, data):]


def finish(code):
    try:
        say("\n%s%d\n" % (MARK, code))
    except OSError:
        pass
    sys.exit(code if 0 <= code < 256 else 1)


# ------------------------------------------------------------- stopping ---
# Stopping has to work under conditions a terminal never has. The A314 service
# starts everything with the "terminate" signal blocked, so an ordinary kill
# does nothing at all. And the scripts give downloads a time limit with
# "timeout", which puts them in a process group of their own, where Ctrl-C does
# not reach them: the script would wait for the full limit before it stopped.
TIDY_TERM = 60          # seconds after Stop: tell everything to end
TIDY_KILL = 90          # ... and then end it


def processes():
    """(pid, parent, group, session) of everything running; Linux only."""
    found = []
    try:
        names = os.listdir("/proc")
    except OSError:
        return found
    for name in names:
        if not name.isdigit():
            continue
        try:
            with open("/proc/%s/stat" % name) as f:
                fields = f.read().rsplit(")", 1)[1].split()
        except (OSError, IndexError):
            continue                                # it has just ended
        if fields[0] not in "ZX":
            found.append((int(name), int(fields[1]), int(fields[2]), int(fields[3])))
    return found


def send(pids, sig):
    for pid in pids:
        try:
            os.kill(pid, sig)
        except OSError:
            pass


def end_all(leader, patience=5.0):
    """Ends the script and everything it started; first asks, then insists."""
    def left():
        try:
            os.waitpid(leader, os.WNOHANG)
        except OSError:
            pass
        return [p[0] for p in processes() if p[3] == leader]

    try:
        os.killpg(leader, signal.SIGHUP)
    except OSError:
        pass
    send(left(), signal.SIGTERM)
    until = time.time() + patience
    while left() and time.time() < until:
        time.sleep(0.1)
    for _ in range(5):                              # one may start another meanwhile
        now = left()
        if not now:
            break
        send(now, signal.SIGKILL)
        time.sleep(0.1)
    try:
        os.killpg(leader, signal.SIGKILL)           # where there is no /proc
    except OSError:
        pass


def other_runs():
    """The process numbers of other copies of this program that run a script."""
    me = os.path.realpath(__file__)
    found = []
    for pid, _, _, _ in processes():
        if pid == os.getpid():
            continue
        try:
            with open("/proc/%d/cmdline" % pid, "rb") as f:
                words = f.read().decode("utf-8", "replace").split("\0")
            if len(words) < 3 or words[2] == "--stop" or os.path.basename(words[1]) != os.path.basename(me):
                continue
            if os.path.realpath(os.path.join(os.readlink("/proc/%d/cwd" % pid), words[1])) == me:
                found.append(pid)
        except OSError:
            continue
    return found


def stop_others():
    runs = other_runs()
    if not runs:
        say("Nothing is running.\n")
        return 0
    scripts = [p[0] for p in processes() if p[1] in runs]
    send(runs, signal.SIGTERM)
    until = time.time() + 8
    while time.time() < until and set(runs) & {p[0] for p in processes()}:
        time.sleep(0.1)
    for leader in scripts:
        end_all(leader, 0)
    send(runs, signal.SIGKILL)
    time.sleep(0.2)
    if set(runs) & {p[0] for p in processes()}:
        say("The run could not be stopped. Is it another user's?\n")
        return 1
    say("Stopped.\n")
    return 0


def main():
    args = sys.argv[1:]
    for sig in (signal.SIGTERM, signal.SIGHUP, signal.SIGINT):
        signal.pthread_sigmask(signal.SIG_UNBLOCK, [sig])
    if args == ["--stop"]:
        finish(stop_others())
    if not args or args[0] in ("-h", "--help"):
        print("Usage: a314_run.py <script> [its options]")
        print("Runs one of the whdsync scripts for the A314 window on the Amiga.")
        print(__doc__.split("\n\n", 2)[2].strip())
        sys.exit(0 if args else 4)

    name = args[0]
    here = os.path.dirname(os.path.realpath(__file__))
    # Only a script beside this one: the name comes from another machine.
    if not re.fullmatch(r"[a-z_]+\.sh", name):
        say("a314_run.py: '%s' is not the name of a whdsync script.\n" % name)
        finish(4)
    # setup.sh can move the scripts into scripts/
    for folder in (here, os.path.join(here, "scripts")):
        path = os.path.join(folder, name)
        if os.path.isfile(path):
            break
    else:
        say("%s is not in %s - copy the complete set of scripts to the Pi.\n" % (name, here))
        finish(4)

    env = dict(os.environ, NO_COLOR="1", TERM="dumb", RP_A314="1")
    pid, fd = pty.fork()
    if pid == 0:                                    # the script
        null = os.open(os.devnull, os.O_RDONLY)
        os.dup2(null, 0)
        for sig in (signal.SIGPIPE, signal.SIGINT, signal.SIGTERM, signal.SIGHUP):
            signal.signal(sig, signal.SIG_DFL)      # Python ignores the first one
        try:
            os.execvpe("bash", ["bash", path] + args[1:], env)
        except OSError as e:
            os.write(2, ("could not start bash: %s\n" % e).encode())
            os._exit(4)
    try:                                            # lines as wide as the window's page
        import fcntl
        fcntl.ioctl(fd, termios.TIOCSWINSZ, struct.pack("HHHH", 25, 78, 0, 0))
    except OSError:
        pass

    asked = [0.0]                                   # when Stop was pressed

    def stop(_sig, _frame):                         # Ctrl-C: type it to the script too
        asked[0] = asked[0] or time.time()
        try:
            os.write(fd, b"\x03")
        except OSError:
            pass

    def hang_up(_sig, _frame):                      # the Amiga has gone
        for sig in (signal.SIGTERM, signal.SIGHUP, signal.SIGINT):
            signal.signal(sig, signal.SIG_IGN)
        end_all(pid)
        os._exit(1)

    out_of_reach = []                               # what Ctrl-C can't get to
    step = [0]

    def insist():
        """Called now and then after Stop, until the script has ended."""
        gone = time.time() - asked[0]
        if step[0] == 0 and gone > 0.3:
            step[0] = 1
            out_of_reach.extend(p[0] for p in processes() if p[3] == pid and p[2] != pid)
            send(out_of_reach, signal.SIGTERM)
        elif step[0] == 1 and gone > 3:
            step[0] = 2
            alive = {p[0] for p in processes() if p[3] == pid and p[2] != pid}
            send(alive & set(out_of_reach), signal.SIGKILL)
        elif step[0] == 2 and gone > TIDY_TERM:
            step[0] = 3
            send([p[0] for p in processes() if p[3] == pid], signal.SIGTERM)
        elif step[0] == 3 and gone > TIDY_KILL:
            step[0] = 4
            end_all(pid, 0)

    signal.signal(signal.SIGINT, stop)
    signal.signal(signal.SIGTERM, hang_up)
    signal.signal(signal.SIGHUP, hang_up)

    decode = codecs.getincrementaldecoder("utf-8")("replace").decode
    held = ""                                       # a colour code cut in two
    while True:
        try:
            ready = select.select([fd], [], [], 0.2 if asked[0] else None)[0]
            if asked[0]:
                insist()
            if not ready:
                if step[0] == 4:
                    break
                continue
            data = os.read(fd, 4096)
        except OSError as e:
            if e.errno == errno.EINTR:
                continue
            break                                   # EIO: the script has finished
        if not data:
            break
        text = held + decode(data)
        cut = re.search(r"\x1b(\[[0-9;?]*)?$", text)
        held = text[cut.start():] if cut else ""
        try:
            say(text[:cut.start()] if cut else text)
        except OSError:
            hang_up(None, None)
    try:
        _, status = os.waitpid(pid, 0)
    except OSError:
        finish(130)                                 # ended by us
    if os.WIFEXITED(status):
        finish(os.WEXITSTATUS(status))
    finish(130 if os.WTERMSIG(status) == signal.SIGINT else 128 + os.WTERMSIG(status))


if __name__ == "__main__":
    main()
