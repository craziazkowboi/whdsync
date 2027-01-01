# Changelog

## 0.9.11 - 2027-01-01

### Added
- **FFS with long filenames** (the Long Name File System, `DOS\7`, and `DOS\6`).
  "Amiga filesystem" now offers "PFS/SFS/FFS - Long Filenames", for names of up
  to 106 characters, and "Original FFS - 30 characters", for `DOS\0` to `DOS\5`
  (International and Directory Cache too).
- The Amiga program tells the two kinds of FFS apart, and shows which one the
  drive in "Copy into" has, with its DOS type. It goes by how the disk was
  formatted, as well as by how the drive is mounted. Before it says that a drive
  only keeps 30 characters, it tries that out with an empty file, which it
  removes again.
- In retroplay.conf, `FILESYSTEM="lnfs"`, and `--lnfs` for `start.sh`, `all.sh`
  and `sort.sh`: the same names as `pfs`, without the reminder about
  `setfnsize`. Your present setting goes on working, and changing between `pfs`,
  `sfs` and `lnfs` builds nothing again.

### Fixed
- `sort.sh --color always` (and `--color never`) stopped with an error, and a
  mistyped option of `sort.sh` was answered with a line number instead of its
  name.

## 0.9.10 - 2026-12-31

### Added
- **Filesystem on the Set-up page**, also without Advanced: PFS/SFS or FFS.
- **SFS.** It is chosen together with PFS and has the same long names, but needs
  no `setfnsize`: that is now only asked for a PFS drive. In retroplay.conf,
  `FILESYSTEM="sfs"` does the same as `pfs` without the reminder at the end of a
  run; `--sfs` is there too. Changing between the two builds nothing again.
- **The drive's filesystem is recognised.** The window sees whether the drive in
  "Copy into" is PFS, SFS or FFS, shows it there and beside the setting, and
  offers to change the setting when the two don't go together.
- **whdsync is put on the Pi by the Amiga program** when it isn't there, from this
  repository. All you need to begin with is `A314RetroplayGUI`.
- **New versions are installed for you.** Once a day the Amiga program looks on
  GitHub, and offers to install a newer version on the Pi and on the Amiga; it
  then starts itself again. "New versions" on the Set-up page: ask first, by
  themselves, or don't look.
- `./start.sh --update-suite` installs the newest version anywhere, and
  `--previous-version` goes back. `UPDATE_CHECK="auto"` does it after a run.
- A file `VERSION`.

### Changed
- The usual folders are now `/home/pi/whdsync`, with the scripts in
  `/home/pi/whdsync/scripts` and the collections in `PI0:whdsync/build`. A
  whdsync in the earlier place is found and used as it is.
- `--check-update` looks at the repository itself instead of its releases, and
  offers to install what it finds when you are at a terminal.

## 0.9.9 - 2026-12-26

### Added
- **Hide**: the Amiga program becomes an icon on the Workbench while a run or a
  copy goes on. Double-click the icon to have the window back; it also comes
  back by itself when there is something to ask. On Workbench 1.3 it is a very
  small window with the progress instead.
- **A menu** (right mouse button): Stop, run in the background, clear the
  output, Help and Quit; and how whdsync shows itself:
  - a window that can be resized. Dragged smaller than the pages, it shows the
    output, the progress and Stop;
  - the whole Workbench screen, as before on 640 x 200 and 640 x 256;
  - a screen of its own, in a resolution you choose.
  It can be changed during a run, and is remembered, with the window's place.
- **Clear at each start**, on the Output page: Start and Copy now empty the page
  first, so that nothing of an earlier run is mixed up with the new one. It is
  on to begin with. **Clear it now** does it at any time.

### Fixed
- Output lines were cut off when the window was made narrower. They are broken
  again to fit.

## 0.9.8 - 2026-12-26

### Added
- **Update only what I already have**, a third choice at **Copy** in the Amiga
  program: only the games and demos that are on the Amiga get their new and
  changed files, and nothing else is added. When the Pi has a newer version of a
  game, files that are not in it any more are removed. Saved games and scores
  stay: they are told by their date.
- **Files no longer used**, on the Copy page: move those files to the drawer
  `whdsync_removed` (the default), or delete them.

### Changed
- "Everything new or changed" is now called **Full copy: the whole collection**.
  It works as before and removes nothing.
- Dates that differ by two seconds or less count as the same, so a drive that
  keeps them less exactly doesn't get the same files again and again.

## 0.9.7 - 2026-12-26

### Added
- **Icons for `WHDLoad` and the drawers in it** (`Games`, `Demos`, `A` to `Z`
  and so on), made during the copy to the Amiga: the archives only have icons
  for the games. It is the Workbench's own icon for a new drawer, or a built-in
  one on 1.3. Icons that are there already are left alone.

### Changed
- **A name that is too long for the Amiga's drive keeps its ending.** The part
  before the last dot is shortened, and `.info`, `.lha` and the like stay, where
  0.9.6 skipped such a file. A game's drawer is shortened the same way as its
  icon, and names that begin alike stay different. Drawers that an older version
  copied with the end cut off are not renamed; they can be deleted.

## 0.9.6 - 2026-12-26

### Fixed
- **Files missing on the Amiga after a copy, `.info` icons among them.** The
  A314's file system opens a file for writing even when the Amiga only reads it,
  so a file that is read-only on the Pi could not be copied. Some archives hold
  such files, and unpacking kept them read-only. Now unpacking makes them
  writable, a run that builds does the same for the collections it finds, and a
  copy that still meets some asks the Pi to change them and then copies them.
  Files that belong to another user (after a run with `sudo`) are handled too.
- An icon was passed over in silence when the Amiga's drive cuts long names off
  and the shortened name was that of its drawer. That is reported now.
- A drawer whose list breaks off half-way is reported, not taken as complete.
- An empty file on the Amiga, left by a copy that went wrong, is copied again.

### Added
- When something could not be copied, a window at the end says how many files,
  how many of them are icons, and why.
- A copy stops when the Amiga's drive is full, says so, and goes on from there
  the next time.
- `./start.sh --make-copyable` opens up the files in `build/` by hand.

### Changed
- README: the Amiga part comes first, and says who does what; the set-up for Mac
  and Linux is optional with an A314.

## 0.9.5 - 2026-12-23

### Fixed
- **Scripts that lost their executable mark**, as when they are unpacked from
  the Amiga, stopped the RTG, AGA and ECS buttons of the window and some options
  of `start.sh` with "Permission denied". The scripts now start each other
  without needing the mark, put it back where they may, and otherwise say what
  to type: `sudo chmod +x *` in the folder with the scripts.

### Changed
- README: what to do about "Permission denied", and more people to thank.

## 0.9.4 - 2026-12-23

### Added
- **Long names on PFS3 drives are checked.** With PFS as the filesystem, the
  window asks `setfnsize` about the drive the games are copied to, before the
  first copy and when PFS or another drawer is chosen. If it isn't set to 107,
  it offers to run `setfnsize <drive:> 107` and checks that it worked. **Check
  name length** on the Tools page asks at any time.
- If the Amiga has no `setfnsize`, a warning says what can go wrong, where to
  get it (Aminet, disk/misc/PFS3_53.lha) and to copy only that one command.
  The reminder after a run and `doctor.sh` say so too.
- **Artwork of your own**, in any folder: `ARTWORK_OTHER_DIR`, tried before all
  the `iGame_*` packs or after everything else (`ARTWORK_OTHER_USE`:
  `primary`, `fallback` or `no`). For one run: `--other-artwork` and
  `--other-artwork-use`. A change in the settings or in the folder is picked up
  by the next run, without building again. In the window it is **Other artwork
  folder**, with a file selector.

### Changed
- **The progress bar is behind the text** of the status line, over its whole
  width, for runs, copies and everything else that takes a while. It now also
  fills while the server's folders are looked through and while the artwork
  packs are read.
- In the window, "Other artwork set" (the name of an `iGame_*` pack) has made
  way for the folder. `--set NAME` is still there on the command line.
- "If an update fails" and "Previous packs kept" are on the Downloads page.

### Fixed
- Names of exactly 107 characters are now reported by the filename check for
  PFS: `setfnsize 107` allows 106, because it counts one more.

## 0.9.3 - 2026-12-22

### Added
- **Folders to copy** in the window: leave out Languages, AGA, CD32 or any other
  folder inside `WHDLoad/`. The first four are on the Build page, all of them on
  the Copy page, which now is there without **Advanced** too.
- **A progress bar** at the bottom of the window, drawn by the Amiga, for runs
  and for copying. The text beside it is the window's own ("Unpacking the
  games: folder 9 of 20") instead of the last line of the script, and the
  Output page no longer shows the bars the scripts draw with characters.

### Fixed
- **A build with no collection named went into `build/retro`**, whatever the
  settings said: `./start.sh --sync`, `--rebuild` and `--preview-new`, options
  1, 6 and 7 of the menu, and "As in settings" in the window. With only RTG in
  the settings there was then no `build/retro_rtg`, and nothing to copy. Such a
  run now makes the collections in `VARIANTS`, each under its own name.
- That folder also had the ECS artwork, not the artwork of the collection. The
  next run with one collection in the settings gives `build/retro` its right
  name, keeps its games, and gives every game the right artwork. It does the
  same for a folder you renamed yourself. ECS is built anew instead, because it
  leaves out the AGA and CD32 releases.
- `--merge` with no collection named does all of them, each with its own
  artwork; it put ECS artwork into whatever was there. `merge.sh -d
  build/retro_rtg` takes the RTG artwork.
- "Copy" in the window takes the only collection there is in the settings, also
  when "This Amiga uses" says another.

### Changed
- `./start.sh --sync` without a name can take longer than before, as it builds
  every collection in `VARIANTS`. Name one to build only that.

## 0.9.2 - 2026-12-22

### Changed
- When the window on the Amiga opens and the Pi's drive is not mounted, it asks
  to mount it and then shows the status.
- A run says at the start what it builds and where, with each thing on a line of
  its own: Build, Archives, Collection, Artwork.
- The status line at the bottom of the window has the colour of the title bar.

### Fixed
- **Start** did not ask for the Pi's drive when there was a copy of the whdsync
  folder on the Amiga's own disk, beside the program. It now always asks when
  the drive is missing.
- With such a copy, the window showed and saved the copy's settings, which the
  Pi never reads. After mounting it offers the ones on the Pi's drive.

## 0.9.1 - 2026-12-22

The window on the Amiga; the scripts themselves work as before. Replace the
complete set all the same.

### Added
- **Mount Pi**, a button on the window's Set-up and Tools pages, mounts the
  Pi's drive on the Amiga. It first sees whether the Pi answers, uses the mount
  entry it finds, and makes one if there is none. Workbench 1.3 to 3.2.
- **Start** and the other buttons offer to mount the drive when it is missing,
  and go on by themselves afterwards.
- **Pi drive** on the Set-up page: the drive's name, `PI0:` unless you change
  it.
- **Pi folder** on the Set-up page: `/home/pi` unless you change it, as a full
  path. "Scripts folder" is now a name inside it, `whdsync`, or a full path. A
  folder set in an earlier version is taken over.
- The window notices when the drive shows another folder than "Pi folder" says,
  and offers to correct it.
- `doctor.sh` prints what belongs on the Set-up page, and the drive's folder.

### Fixed
- With the program somewhere else than in the whdsync folder, the settings
  pages showed and saved a `retroplay.conf` beside the program, which the Pi
  never reads. They now use the one in "whdsync folder, from here".
- Starting with that folder on a drive not mounted yet no longer brings up
  "Please insert volume".

## 0.9 - 2026-12-22

Replace the complete set of scripts, and the window on the Amiga if you use it.

### Added
- **Missing tools are installed by themselves.** Before a run needs them,
  `wget`, `lha`, `7z`, `unar`, `curl`, `unzip`, `python3`, `flock`, `unlzx` and
  the two locales are installed where they are missing; `detox` and Pillow too
  when a setting asks for them. This goes for `start.sh`, `all.sh`,
  `update.sh`, `extract.sh`, the nightly run and the window on the Amiga.
- **It never waits for a password nobody can type.** Where `sudo` asks for one
  and nobody is there, the run says once what to type, and goes on if it can.
- **`AUTO_INSTALL`** in `retroplay.conf`: `auto` (on a Pi yes, on a Mac no),
  `yes` or `no`. It is on the window's System page as well.
- **Install what's missing**, a button on the window's Tools page.
- `./setup.sh --tools` installs what is missing and does nothing else.
- `doctor.sh` says beforehand whether a run could install things by itself.

### Changed
- `./start.sh --install-missing-tools` on its own installs everything that is
  missing, without asking for each, and ends. It used to do three tools and
  open the menu.
- What is installed is still recorded, so that `uninstall_deps.sh` removes that
  and nothing else.

### Fixed
- **Stop in the A314 window could fail to end a run**, with the buttons greyed
  out for good and the window refusing to close. Now:
  - On the Pi, Stop also reaches a download or an unpacking that has a time
    limit. Ctrl-C did not, so the run went on until that limit, which can be
    an hour. A script that takes no notice is ended after a minute and a half.
  - Cutting a run off ends everything it started. The A314 service starts
    programs with "terminate" blocked, so that a kill did nothing.
  - The window no longer waits for the Amiga's `pi` command and Shell to agree
    that they have finished. Five seconds after the second press it lets go of
    the run, tells the Pi separately to stop, and gives the buttons back.
  - Closing the window works in every case.
- `a314_run.py --stop` ends a run from any Shell, or on the Pi.
- Help and README say how to restart the Pi without freezing the Amiga.
- A package with another name on a newer system (`7zip` for `p7zip-full`) kept
  all the others from being installed.
- Package lists that can't be refreshed no longer stop an installation.

## 0.8 - 2026-12-22

Replace the complete set of scripts, and copy `a314_run.py` to the Pi with
them. Your `retroplay.conf` and the window's own choices are kept.

### Added
- **The A314 window runs on Workbench 1.3 to 3.2**, and no longer needs MUI or
  anything else. It fits a 640 x 200 screen and uses the room of a bigger one,
  and takes the colours of your Workbench.
- **Check server**, a button in the window: can the download server be reached,
  does it let us in, and if not, why not and what to do. The answer is on a
  page of its own, with the server's settings.
- **Tooltips** on every button and setting, and a Help page.
- **A Tools page**: check set-up, status, artwork status, fetch newer artwork,
  what failed, try those again, where the space went, new release, test
  notification, clear a stale lock, save the output.
- `DOWNLOAD_HOSTS`, `DOWNLOAD_PATH` and `DOWNLOAD_PAUSE` can be set in the
  window.
- **The program comes ready-made**, `A314RetroplayGUI`, with an icon.
  `amiga/build.sh` rebuilds it on Linux.
- `a314_run.py`, which the window uses to run the scripts on the Pi.
- `./start.sh --doctor --offline`; `doctor.sh` also checks what the window
  needs, and prints the scripts folder to give it.

### Changed
- **Stop** stops the run on the Pi. It used to stop only the waiting.
- What the Pi prints is shown the moment it is printed.
- Closing the window during a run stops the run, after asking.
- "Simple" and "Advanced" are one window with a list of pages at the left.
  Every option and setting it had is still there.
- `--help` of `start.sh` and `doctor.sh` says more about the server check.

### Fixed
- **The A314 window could not start a run.** The A314 `pi` command only works
  on a console, and answered "Unable to handle redirected input"; because it
  always reports success, the window then said "done".
- The window shows how a run really ended, which the `pi` command does not say.
- A run started from the Amiga could be cut off by an accented letter or a
  symbol in the output.
- A question asked by a script during such a run waited for ever.
- Accented letters could show as `?` in the window.
- Tests: sections 134 and 135; sections 102, 113 and 125 follow the new window.

## 0.7 - 2026-12-22

Replace the complete set of scripts: `all.sh` refuses a mix of versions. Your
`retroplay.conf` keeps working as it is; the new settings are optional.

### Added
- **`./start.sh --check-server`** (also `./update.sh --check`): can the
  download server be reached, does it let us in, and if not, why not.
  `doctor.sh` does the same check; `doctor.sh --offline` leaves it out.
- **`DOWNLOAD_HOSTS`**, **`DOWNLOAD_PATH`** and **`DOWNLOAD_PAUSE`** in
  `retroplay.conf`: the server's addresses in the order to try them, the folder
  on it, and a pause between files. The address used to be written into
  `update.sh`.
- **A mirror.** If `ftp2.grandis.nu` does not answer, `ftp.grandis.nu` is used.
  Changing server never downloads again what has not changed.
- **Failures say why** - banned, one connection per address, the shared
  anonymous account full, login refused, no answer, blocked by a firewall,
  folder moved - and what to do, on screen, in the report, in the notification
  and in `--status`.
- **The update line shows what it is doing**: connecting, logging in, which
  folder it is reading, how many files have arrived, how long it has waited.
- The run report and the notification name the games that were added.
- `--plan` shows how many MB would be downloaded, and notices changed files as
  well as new ones.
- `doctor.sh` names scripts damaged in copying (changed line endings, files cut
  short). A lost "executable" mark is put back by itself.
- Tests for all of it: sections 127 to 133 of `tests/run_tests.sh`.

### Changed
- A ban stops the run at once. It used to be retried up to 15 times, and this
  server makes a ban longer each time.
- When the shared anonymous account is full, the run waits and tries again, up
  to six times.
- 15 seconds to find and reach the server (it was 60, for every address it
  has); `DOWNLOAD_TIMEOUT` is for a server that has gone quiet. IPv4 is tried
  first.
- A missing `unlzx` no longer stops a build: `.lzx` archives are tried with
  `unar` instead.
- Ctrl-C stops a download straight away.

### Fixed
- **Downloads failed**: `grandis.nu` is not one of the server's FTP addresses.
- **Archives that arrived before an interruption** (Ctrl-C, a reboot, a power
  cut) never reached a collection that was already built. If a download of
  yours was ever cut short, `./all.sh --rebuild` picks up what was missed.
- **Starting a script with `sh`** (`sh all.sh`) stopped with "Syntax error" on
  Linux, where `sh` is a smaller shell than bash. It now carries on in bash.
- A file that is not an archive - an error page saved as `.lha` - passed both
  the download test and the extraction, so the game was silently missing.
- A full build with failed archives reported "No errors logged".
- `wget`'s `.listing` files were counted, logged and queued as new games.
- `--plan` opened a new connection for every letter folder, well over a
  hundred in all; it is now one per pack.
- Files re-published in `WHDLoad/Games/Beta & Unreleased` were missed: the `&`
  was taken for something else.
- Wget2 and BusyBox `wget`, which cannot do this job, are recognised and
  explained; so is a `wget` left over from a run that was killed.
- `merge.sh` run by hand ignored `DEMO_ART_ORDER`.
- Unchanged artwork packs could be downloaded again on Raspberry Pi OS and
  macOS when the server answered over HTTP/1.1.
- A second `--artwork-rollback` could not find the backup the first one made,
  and `--artwork-plan` showed the wrong target folder.
- A run started by hand is recorded in `logs/last_run.log` whatever your login
  shell is.
- The update notice's commands match the folder inside `whdsync.zip`.

## 0.6 - 2026-11-15

### Added
- **Amiga-safe names.** The last job of every run that changed something runs
  `amiga_names.py` over each collection and each dated batch: accented letters
  lose their accents and `#`, `?` and `\` become `_`. `-` and `+` are legal on
  the Amiga and are left alone. `AMIGA_NAMES="no"` or `--no-amiga-names` turns
  it off; `--plan` shows what it would change; every rename is listed in
  `logs/amiga_names.log` and counted in the run report.
- **`logs/last_run.log`** - a plain-text copy of a run started by hand at a
  terminal (`RUN_LOG="no"` turns it off).
- **`MIRROR_DIRS`** in `retroplay.conf`: the server folders `update.sh`
  mirrors, which used to be a list written into the script.
- **`DOWNLOAD_TIMEOUT`** (60 s stalled) and **`ARTWORK_TIMEOUT`** (one hour
  per pack, doubled from 30 minutes; 0 = no limit) in `retroplay.conf`. Both
  used to be fixed values in the scripts.
- `setup.sh` measures the drive you choose and suggests how many collections
  fit; it also installs `python3` and checks `amiga_names.py` is there.
- `doctor.sh` checks the names step, shows the mirror list and the run log.
- `all.sh --plan` (the name `start.sh` and the README already used).

- **The A314 window is new**, rebuilt in MUI 3.8 for Workbench 2.04 and later.
  Simple mode runs `all.sh`, `rtg.sh`, `aga.sh` or `ecs.sh` with your
  settings. Advanced mode offers every `start.sh` task and option, plus the
  everyday `retroplay.conf` settings, almost all without typing; "Save
  settings" writes them into `retroplay.conf` in the program's folder,
  changing only the lines you changed. The window stays usable while the Pi
  works. After a build it can copy just the latest new games, or everything
  new or changed, into a drawer on the Amiga.

### Changed
- **Logs and reports share `logs/`, and only the latest of each is kept.**
  `logs/` is cleared at the start of every run, `all_cron.log` holds the last
  nightly run only, and a new report replaces the previous one. An existing
  `reports/` folder is folded in on the next run. `LOG_RETENTION_DAYS`,
  `LOG_MAX_MB` and `LOG_KEEP` are still accepted but no longer used.
- `ARTWORK_SYNC` now defaults to `auto`; `retroplay.conf.example` and the
  built-in defaults are the same file's worth of settings.
- `start.sh` no longer stops for a missing locale: it accepts whatever
  `extract.sh` accepts (`en_GB`, `en_AU`, `en_US`, `C`) and otherwise warns.
- Help: `start.sh` has one help text (the second, older copy is gone);
  `all.sh --help` lists every exit code and the options it never mentioned
  (`--preview-new`, `--jobs`, `--variant`, `--version`).

### Fixed
- `uninstall_deps.sh` looked for its list of installed tools beside the
  scripts, while `lib.sh` writes it in the main folder. After `setup.sh` had
  tidied the scripts into `scripts/` it reported "nothing to uninstall". It
  now uses the same folder rule as `lib.sh`, and folds in a list left beside
  the scripts.
- `rp_pick_locale` took an unset `LANG` for a match, so a machine with no
  UTF-8 locale was told it had one.
- Without `curl`, an artwork download waited 30 minutes for a host that did
  not answer: `wget -T` overrode the 15-second connect timeout given just
  before it. Each `wget` timeout is now set by name, the overall limit comes
  from `timeout`/`gtimeout`, and with `curl` a stalled transfer is dropped
  after `DOWNLOAD_TIMEOUT` instead of waiting out the whole limit.
- `./aga.sh --refresh-artwork` (and `start.sh --sync --refresh-artwork`)
  built the collection but left every existing picture as it was:
  `start.sh` never passed the option on to `all.sh`.
- The A314 window, compared with the previous version: it sent options
  `start.sh` doesn't have (`--ecs-lo`, `--aga-lo`); it copied from `retro/`,
  which no longer exists; it froze while a run was going and could not tell
  whether the run had worked; it copied every file through a separate shell
  command. It also used `strcpy`/`strcat` into fixed-size buffers, and
  `snprintf` and a C99 compound literal, which stopped it compiling with
  SAS/C.
