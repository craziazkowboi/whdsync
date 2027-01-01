# whdsync — an Amiga WHDLoad collection that keeps itself up to date

Downloads the Retroplay WHDLoad archives, extracts them, adds iGame artwork, sorts everything the way an Amiga expects, and builds a ready-to-copy collection for each machine you own — AGA, ECS and RTG.

Then it does the same again every night, by itself, and tells you only when something needs you.

```
downloads/            →  extract  →  artwork  →  sort  →  build/retro_aga/
(Retroplay archives)                                      build/retro_ecs/
                                                          build/retro_rtg/
                                                          build/retro_aga_laced/
                                                          build/retro_ecs_laced/
```

- **On an Amiga with an A314**, you run it from the Workbench, in a window of its own. The Pi does the work; [you don't need to know Linux](#you-dont-need-to-know-linux).
- **On a Mac or a Linux computer** (a Raspberry Pi, a Pi Zero 2 W included), you run it from a terminal, and copy the finished collection to your Amiga.
- **Safe by design.** It never deletes a collection until its replacement is ready, never overwrites artwork you changed yourself, and stops rather than guessing.
- **Looks after itself.** A tool that is missing is installed before a run needs it, and a run nobody is watching never stops to wait for an answer.
- **Tested.** 1054 automated tests plus 261 option checks, run offline on every change. GitHub Actions runs them on Ubuntu and on macOS (bash 3.2), with ShellCheck.

---

## Contents

- [What you need](#what-you-need)
- [Install it](#install-it)
  - [1. Get the files](#1-get-the-files)
  - [2. Choose where it lives](#2-choose-where-it-lives)
- [Running it from the Amiga (A314)](#running-it-from-the-amiga-a314)
- [Mac OSX / Linux Setup](#mac-osx--linux-setup) — optional with an A314
  - [Your first run](#your-first-run)
- [Everyday use](#everyday-use)
- [Where everything lives](#where-everything-lives)
- [The download server](#the-download-server)
- [Artwork](#artwork)
- [Amiga-safe names](#amiga-safe-names)
- [Staying up to date](#staying-up-to-date)
- [The nightly run](#the-nightly-run)
- [Settings](#settings)
- [When something goes wrong](#when-something-goes-wrong)
- [Uninstalling](#uninstalling)
- [How it keeps your collection safe](#how-it-keeps-your-collection-safe)
- [Command reference](#command-reference)
- [For developers](#for-developers)

---

## What you need

| | |
|---|---|
| **A computer to do the work** | The Raspberry Pi of an A314 (Raspberry Pi OS), a Linux computer (Debian, Ubuntu, Raspberry Pi OS), or a Mac |
| **On the Amiga** | With an A314: the A314 software, and Workbench 1.3 or later ([details](#what-you-need-on-the-amiga)). Without one: nothing, you copy the finished games across |
| **Disk space** | Each variant is a complete collection, and a build keeps a working copy beside the old one, so allow for one more collection than you build, plus the archives. `./setup.sh` measures your drive and tells you what fits — start with one variant if you're unsure |
| **Time** | The first run downloads a lot. Leave it overnight |
| **Tools** | `wget`, `lha`, `7z`, `unar`, `unlzx` — **all of these are installed for you**, by the setup script and, on a Raspberry Pi, by any run that finds one missing. `python3` for the names clean-up and the A314 window (already on Raspberry Pi OS; on a Mac it comes with the Xcode command line tools) |

On a Raspberry Pi, putting the collection on a **USB SSD** rather than the SD card makes an enormous difference to speed, and saves the card a lot of wear. `./setup.sh` asks where you want it.

---

## Install it

Which parts apply to you?

| You have | Do this |
|---|---|
| **An Amiga with an [A314](https://github.com/niklasekstrom/a314)** | Steps 1 and 2, then [Running it from the Amiga](#running-it-from-the-amiga-a314). **That is all, and you do it from the Amiga.** You can skip the Mac OSX / Linux part |
| **A Mac, or a Linux computer** (a Raspberry Pi without an A314 too) | Steps 1 and 2, then [Mac OSX / Linux Setup](#mac-osx--linux-setup). You can skip the Amiga part |

### 1. Get the files

**With an A314, from the Amiga.** You only need the Amiga program; it puts everything else on the Pi by itself. Open a Shell on the Amiga and type these three lines, which download the program and its icon to the Pi's drive:

```
cd PI0:
pi wget -nv -O A314RetroplayGUI https://raw.githubusercontent.com/craziazkowboi/whdsync/main/A314RetroplayGUI
pi wget -nv -O A314RetroplayGUI.info https://raw.githubusercontent.com/craziazkowboi/whdsync/main/A314RetroplayGUI.info
```

(`PI0:` is the Pi's drive on the Amiga; if yours has another name, use that. If the Amiga says it doesn't know `PI0:`, type `mount PI0: from DEVS:a314fs-mountlist` first.) Or take both files out of [`whdsync.zip`](https://github.com/craziazkowboi/whdsync/raw/main/whdsync.zip) and copy them to the Amiga any way you like.

When the program starts and finds no whdsync on the Pi, it [downloads it from here and puts it there](#on-the-pi): the main folder is `/home/pi/whdsync`, the scripts are in `/home/pi/whdsync/scripts`, and the finished games will be in `PI0:whdsync/build`.

**On a Mac or a Linux computer**, in a terminal:

```bash
git clone https://github.com/craziazkowboi/whdsync.git
cd whdsync
```

Or download [`whdsync.zip`](https://github.com/craziazkowboi/whdsync/raw/main/whdsync.zip), save it where you want the tool to live, and unpack it:

```bash
unzip whdsync.zip          # creates a whdsync/ folder
cd whdsync
```

### 2. Choose where it lives

whdsync has two parts, and they live on two different computers:

| Part | Where it is installed | What it does there |
|---|---|---|
| **The scripts**: the `whdsync` folder with all the `.sh` and `.py` files | On the **A314's Raspberry Pi, the Linux computer or the Mac**. Never on the Amiga's own drives: the Amiga can't run them | Downloads the archives, unpacks them, adds the artwork and builds the collections |
| **The Amiga program**: `A314RetroplayGUI` and its icon, `A314RetroplayGUI.info`. Only for an Amiga with an A314 | **On the Amiga, anywhere you like**: `Work:Tools`, `SYS:Utilities`, a drawer of its own. It does not run on Mac OSX or Linux | The window on the Workbench that tells the Pi what to do, shows how far it is, and copies the finished games to the Amiga |

**The scripts (A314 Pi / Linux / Mac OSX).** Everything they make (downloads, artwork, finished collections, logs) goes **inside the `whdsync` folder**, unless you point the collection at another drive, so put it where there is space:

- **A314:** `/home/pi/whdsync`, with the scripts in `/home/pi/whdsync/scripts`. The program puts them there. On the Amiga this folder is `PI0:whdsync`, and the finished collections are in `PI0:whdsync/build`. The Amiga has to see it, because the settings and the finished games are in it.
- **Linux, or a Pi without an A314:** for example `/home/pi/whdsync`.
- **Mac OSX:** for example `~/Amiga/whdsync`. Avoid folders that iCloud keeps in step, such as Desktop and Documents.

**The Amiga program (A314 only).** Drag `A314RetroplayGUI` from the Pi's drive to wherever you want it on the Amiga; the icon comes along. You can also leave it where it is and start it from there. It keeps its own few settings in a small file beside itself, so the drawer must not be write-protected.

---

## Running it from the Amiga (A314)

With an [A314](https://github.com/niklasekstrom/a314) bridge, the Pi inside your Amiga does the downloading and building while you drive it from Workbench, in a window of its own: **A314RetroplayGUI**.

| Workbench 2.0 and later | Workbench 1.3 | The small window |
|---|---|---|
| ![A run, on Workbench 2 and later](docs/amiga-window-20.png) | ![The first page, in Workbench 1.3 colours](docs/amiga-window-13.png) | ![A run in the small window, with the Workbench free](docs/amiga-window-small.png) |

### You don't need to know Linux

Once you have the program (the three lines in [step 1](#1-get-the-files)), everything is done from this window on the Workbench. You never have to log in to the Pi.

### What the program does for you

| | Who does it |
|---|---|
| Get the Amiga program | **You**, once: [step 1](#1-get-the-files) |
| Put whdsync on the Pi | The program, from GitHub, when it isn't there |
| Keep both up to date | The program looks once a day, and offers it |
| Mount the Pi's drive on the Workbench | The program: **Mount Pi** |
| Find the folders on the Pi | The program. It asks before it changes anything |
| Install the tools the Pi needs (`wget`, `lha`, `7z`, `unar`, `unlzx` and so on) | The program has the Pi do it, by itself, before the first run. See the note below |
| Settings: which collections, which artwork, where to build | **You choose**, in the window. No files to edit |
| Download the archives and the artwork, unpack, sort, build | The program has the Pi do it: **Start** |
| Copy the finished games to your Amiga's drive | The program: **Copy after a build** or **Copy now** |
| Update every night, by itself | Optional, and not in the window. **You** switch it on, once, in a Shell on the Amiga: `cd PI0:whdsync/scripts`, then `pi bash install_cron.sh`. Without it, press **Start** whenever you like |

**The one exception: a Pi that asks for a password.** On many a Raspberry Pi, software can be installed without one, and then there is nothing to do. If yours wants a password, the program can't type it for you. It says so on its Output page. Then type this, once, in a Shell on the Amiga, and the Pi's password when it asks:

```
cd PI0:whdsync/scripts
pi bash setup.sh --tools
```

### What you need on the Amiga

- An A314 that works: the Pi switched on and connected to the internet, and the A314 software installed on both sides, as its [own instructions](https://github.com/niklasekstrom/a314) say. whdsync does not install the A314 software. A quick test, in a Shell on the Amiga: `pi uname` should answer `Linux`.
- The A314's `pi` command in `C:`, and for the Pi's drive `L:a314fs` and `DEVS:a314.device`.
- Workbench 1.3 or later, up to 3.2.x, and a 640 × 200 screen. MUI is not needed. On 1.3 the standard `Run` command has to be in `C:` too.
- Room for the games: a drive or a drawer to copy them to. PFS, SFS and both kinds of FFS drives will do. For a PFS drive, `setfnsize` in `C:` as well ([why](#long-names)); the others need nothing.
- Space on the Pi for the downloads and the collections. If the card is small, build one collection instead of all five. (If you know your way around the Pi: **Build on (Pi folder)**, on the **Collections** page of **Advanced**, puts them on a USB drive. The Amiga has to be able to see that folder too, or it can't copy the games.)

### Setting it up

1. Start `A314RetroplayGUI`. The first time, it opens on its **Set-up** page. (Workbench 1.3 only shows drawers and files that have icons: start it from a Shell, or copy it off the Pi's drive with a file manager.)
2. If whdsync is not on the Pi yet, the program says so and fetches it. Check these lines; there is usually nothing to change:

   | Line | Usually | What it is |
   |---|---|---|
   | Pi drive | `PI0:` | The Pi's drive on the Amiga. Any name will do, such as `PI1:` or `PIDRIVE:` |
   | Pi folder | `/home/pi` | The folder on the Pi that `whdsync` is in. If it is another one, **Mount Pi** finds out and offers to change it: say yes |
   | Scripts folder | `whdsync/scripts` | Where `start.sh` is, inside the Pi folder. If it is somewhere else: the full path, starting with `/`. Scripts from an earlier version, in `whdsync` itself, are found as well |
   | Pi command | `pi` | What runs a Pi program from an Amiga Shell |
   | whdsync folder, from here | `PI0:whdsync` | The same folder as the Amiga sees it |
   | Build folder, from here | `PI0:whdsync/build` | Where the finished collections are, as the Amiga sees it |
   | **Amiga filesystem** | PFS/SFS/FFS - Long Filenames | **Choose this one:** what the drive for your games uses. *PFS/SFS/FFS - Long Filenames* keeps long names; *Original FFS* cuts them to 30 characters. Once you have chosen **Copy into**, the window shows what that drive has ([more](#the-filesystem)) |
   | New versions | Ask me first | What to do when there is a newer whdsync on GitHub |

   Then press **Save settings**.

3. Press **Mount Pi**, even if the Pi's drive is on the Workbench already: it also makes sure that the Amiga and the Pi mean the same folder.
4. Press **Check set-up**, then **Check server**. If tools are missing on the Pi, the first run installs them by itself; **Install what's missing** on the Tools page does it now.
5. On the **Build** page choose **RTG**, **AGA**, **ECS** or **All of them**. To have the games copied when they are ready, tick **Copy after a build** and pick a drawer at **Copy into**.
6. Press **Start**. The first run downloads everything and takes many hours, so leave the Amiga and the Pi on overnight. After that, a run takes minutes.

### Using the window

**Mounting the Pi's drive.** The settings and the finished games are on the Pi's drive, so it has to be mounted. **Mount Pi**, on the Set-up and Tools pages, does that; when the window opens and the drive isn't there, it offers to mount it and then shows the **Status**. **Start** always asks when the drive is missing, and goes on by itself once it is mounted; the other buttons ask too, until you choose "Go on without". It first sees whether the Pi answers, because the A314's file system gives up for good when it is mounted while the Pi is still starting. Then it uses the first of these that has an entry for the drive: `DEVS:DOSDrivers`, `SYS:Storage/DOSDrivers`, `DEVS:Mountlist`, `DEVS:a314fs-mountlist`. If none has, it makes the entry the A314 software comes with; for that, `L:a314fs` and `DEVS:a314.device` have to be there. Nothing is changed in your `DEVS:`, so the drive is mounted until the next restart.

The A314 software shows the folder `/home/pi/a314shared` as the drive unless you changed `"path"` in `/etc/opt/a314/a314fs.conf` on the Pi. If the drive's folder and "Pi folder" don't match while the scripts are on the drive, the window says so and offers to put it right.

Whdsync has to be in that folder or below it, or the Amiga could not see the finished games. So when the program puts whdsync on the Pi, and the Pi folder on the Set-up page is not on the drive, it uses the drive's own folder instead, for example `/home/pi/a314shared/whdsync`, and changes the Set-up page to match.

<a id="on-the-pi"></a>**When whdsync is not on the Pi.** The program notices this when it starts, or when you press a button that needs it. It first looks in the places where an earlier version may have put it, and through the drawers of the Pi's drive; if it finds one, it asks whether to use that. Otherwise it has the Pi download the latest version from this repository, and puts it into the scripts folder of the Set-up page. The scripts go into `whdsync/scripts`, everything else into `whdsync`. Then it goes on with what you pressed. The Pi needs an internet connection for this, and `curl` or `wget`.

<a id="new-versions"></a>**New versions.** Once a day, when it starts, the program asks GitHub whether there is a newer version. If there is, it offers to install it, and on your yes does everything: the Pi downloads it, looks it over and replaces the scripts, and the program on the Amiga is replaced too and started again. Your settings, downloads, artwork and collections are not touched. **New versions** on the Set-up page has two other choices: *Install them by themselves* does the same without asking, and *Don't look*. **Look for a new version** on the Tools page looks now. [Staying up to date](#staying-up-to-date) says what is checked, and how to go back.

**Everyday use.** On the **Build** page choose **All of them**, **RTG**, **AGA** or **ECS** and press **Start**. Rest the pointer on anything for a moment and a note says what it does and which option or setting it stands for; the **Help** page has the rest. Everything works from the keyboard as well.

| Page | What is on it |
|---|---|
| Build | What to build, and whether and where to copy the games afterwards. The command it will give the Pi is shown underneath |
| Copy | The same choices about copying, with every folder that can be left out, and which filesystem the drive in **Copy into** has |
| Server | The answer of **Check server** — can the download server be reached, does it let you in, and if not, why not and what to do — and the settings for it: addresses, folder, attempts, how long to wait, pause between files |
| Tools | Mount Pi, check set-up, check server, install what's missing, status, artwork status, fetch newer artwork, what failed, try those again, where the space went, look for a new version, test notification, clear a stale lock, check name length, save the output to a file |
| Set-up | How this Amiga reaches the Pi: its drive, your folder on it, and **Mount Pi**; the filesystem of your games drive; what to do about new versions; and where whdsync shows itself |
| Output | What the Pi says, as it happens. **Clear at each start** empties the page when you press Start or Copy now |
| Help | A short guide |

Tick **Advanced** at the bottom left for the rest. The Build page then makes way for **Task** (every task `start.sh` has, and every option for it; what a task doesn't use is greyed out) and **This run** (filesystem, artwork order, jobs and so on, for one run only), and there are pages for the settings: **Collections**, **Artwork**, **Downloads**, **Server**, **System** and **Copy**.

**Check server** is one of the buttons at the bottom of the window, so it is always at hand. It runs `start.sh --check-server`, downloads nothing, and shows the answer on the Server page. **Check set-up** (`doctor.sh`) asks the same question as part of its round.

**Stop** stops the run on the Pi itself, the way Ctrl-C does: it finishes tidily first, and the next run carries on from there. Press it again to cut the run off; five seconds later the buttons are back, whatever the Pi or its `pi` command is doing. Closing the window during a run asks first, and then stops the run too; that always works as well.

<a id="in-the-background"></a>**Using the Amiga while it works.** Press **Hide**, and whdsync becomes an icon on the Workbench while the run or the copy goes on. The icon says what is going on: *working*, *copying*, *finished*. Double-click it and the window is back. If there is something to ask, the window comes back by itself, without taking the keyboard from what you are typing. On Workbench 1.3, which has no such icons, or without a Workbench, it is a very small window with the progress in it: click inside it. Closing the window is something else: that ends whdsync, and stops the run.

**The menu.** Hold the right mouse button, and look at the top of the screen:

| Menu | | |
|---|---|---|
| whdsync | **Stop** | As the button |
| | **Run in the background** | As **Hide** |
| | **Clear the output**, **Help**, **Quit** | |
| Window | **Window you can resize** | On the Workbench, with a size gadget, so that you can see and use what is around it |
| | **Whole Workbench screen** | As large as the screen |
| | **Screen of its own** | On a screen of its own, next to the Workbench. The first time you choose the resolution |
| | **Resolution of own screen...** | Another one. At least 640 × 200 |
| | **Small window: output only** | The end of the output, the progress, and Stop, in a corner of the Workbench. **Bigger** brings the rest back |

You can also just drag the window smaller: when the pages don't fit any more, it shows the output instead. You can change all this during a run. The choice, the places of the windows and the resolution are remembered; the choice is on the Set-up page too, at **Show whdsync in**.

**A clean Output page.** Start and Copy now first empty the Output page, so that nothing of an earlier run, one that was stopped for instance, is mixed up with the new one. To keep what earlier runs said, untick **Clear at each start** at the top of that page. A copy that follows a build by itself doesn't empty it. The Pi's own logs in `logs/` are not touched.

If a run ever seems to go on without the window, end it from any Shell on the Amiga, or on the Pi itself:

```
cd PI0:whdsync
pi python3 a314_run.py --stop
```

**Restarting the Pi.** Don't use `sudo shutdown` or `sudo reboot` through `pi` while the Amiga is using the Pi. Everything that reads the Pi's disk (`PI0:`) at that moment, Workbench included, waits for an answer that never comes, and the Amiga can freeze. Close this window and every drawer and program on the Pi's disk first, and restart the Amiga once the Pi is back.

**Save settings** writes your changes to `retroplay.conf` in the `whdsync` folder on the Pi's drive. Only the settings you changed are touched, each on its own line where it already is; comments and everything else stay exactly as they were, and the previous file is kept as `retroplay.conf.bak`. Choosing which collections to build also updates `ARTWORK_PACKS` to match, as `./setup.sh` does. If you press Start with changes not yet saved, it asks first.

**Copying to the Amiga.** Tick **Copy after a build** and pick the drawer once at **Copy into** — your games drive or drawer; `WHDLoad/`, `HD_Loaders/` and `JST/` are made inside it. After a build that worked, the window copies what you chose at **Copy**:

| Copy | What it does |
|---|---|
| **The latest new games only** | Just the dated folder the last run made. Quick |
| **Full copy: the whole collection** | Every game and demo: all files this Amiga has no copy of, or an older one. Removes nothing |
| **Update only what I already have** | Only the games and demos that are on this Amiga already. Copies their new and changed files, and removes what their new version no longer has. Adds no other games |

A file is only copied when the Amiga has no copy or an older one, it is written under a temporary name and renamed once complete, and its date, protection bits and comment are carried across. **Copy now** does the same without a run; **Stop** ends a copy part-way.

**Updating only what you have.** Delete the games you don't want from the Amiga, and this keeps the rest up to date without bringing the others back. A game counts as yours when its drawer is in the same place as in the collection, such as `WHDLoad/Games/A/Alpha` in your **Copy into** drawer.

- *What is removed:* when the Pi has a newer version of a game, the files of the old version that are not in the new one. A game that has no newer version is left exactly as it is, and so is one that is only on your Amiga.
- *Saved games and high scores stay.* They aren't in the archive either, so the window goes by the date: the copy gives every file the date it has in the archive, and a file written later than all of those was made on your Amiga. This needs an Amiga with a clock that is right. `iGame`'s own files are never removed.
- *Removed files are not gone at once.* They go to the drawer `whdsync_removed` in your **Copy into** drawer, which you can delete when all is well. Only old `.slave` files are deleted right away, because iGame would list them as games. If you would rather have everything deleted, choose that at **Files no longer used** on the Copy page.
- You can stop an update at any time; the next one goes on correctly from there. Everything removed or kept is listed in `A314RetroplayGUI_copylog.txt`.

**Everything comes along, icons included.** The A314 can't open a file that is write-protected on the Pi, not even to read it, and some archives hold such files, `.info` icons among them. Every run that builds now takes that protection off, and when a copy still meets some, the window has the Pi do it and then copies them as well. If a file can't be copied for any other reason (a full drive, a name that is too long for it), a window at the end says how many, how many of them are icons, and why; each one is listed on the Output page and in `A314RetroplayGUI_copylog.txt`.

**Icons for the drawers.** The archives have an icon for each game, but not for `WHDLoad` and the drawers whdsync sorts the games into (`Games`, `Demos`, `A` to `Z` and so on), so the Workbench would not show those. The copy gives each of them the icon your Workbench gives a new drawer (on 1.3, a simple built-in one). An icon that is there already, one of your own for instance, is left alone. **Copy now** adds them to a collection you copied before, too.

**Names that are too long for the drive.** An original FFS drive keeps 30 characters of a name, an SFS drive or FFS with long filenames about 100, and a PFS3 drive 31 until [`setfnsize`](#long-names) allows more. The copy finds out how many it is, and shortens a longer name *before* its last dot, so that the ending stays: `AVeryLongGameNameWithoutAnySpaces.info` becomes `AVeryLongGameNameWithou_W6.info`. The two characters at the end keep names that begin alike apart. A game's drawer gets the same short name as its icon, because the Workbench needs the two to match. Shortened names are listed in the same file.

**Folders to copy** says which folders inside `WHDLoad/` come along. Untick **Languages**, **AGA**, **CD32** or **CDTV** on the Build page; the Copy page has **NTSC**, **MT32**, **Games**, **Demos** and **Magazines** as well. AGA games among the languages go the same way as the others. The choice is only about copying: the collection on the Pi stays complete, and what was copied before is not deleted. `HD_Loaders/` and `JST/` are always copied.

<a id="the-filesystem"></a>**The filesystem of your games drive.** **Amiga filesystem**, on the Set-up page, says how long names may be when a collection is built:

| Your drive | Choose | What it means |
|---|---|---|
| **SFS** | PFS/SFS/FFS - Long Filenames | Names of up to 106 characters. Nothing else to do |
| **PFS** (PFS3) | PFS/SFS/FFS - Long Filenames | The same, but the drive has to be told once to allow long names. The window [does that for you](#long-names) |
| **FFS with long filenames**, also called LNFS (`DOS\7`, and `DOS\6`) | PFS/SFS/FFS - Long Filenames | Names of up to 106 characters. Nothing else to do |
| **Original FFS** (`DOS\1`), also International (`DOS\3`) and Directory Cache (`DOS\5`); and OFS (`DOS\0`, `DOS\2`, `DOS\4`) | Original FFS | Names are cut to 30 characters, so that the games still work |

An FFS partition gets long filenames when it is formatted with *Long filenames* ticked, or `DOS\7` (`0x444F5307`) in HDToolBox, on AmigaOS 3.1.4 or newer. Formatting erases what is on it, so whdsync never does this: it only looks.

The window finds out what the drive in **Copy into** has, from the way the drive is mounted and the disk in it was formatted, and shows it with the DOS type: under **Copy into** on the Copy page, and in brackets behind **Amiga filesystem**. If the two don't go together, it says so when you choose the drawer and again before a copy, and offers to change the setting. Before it calls a drive original FFS, it tries a long name there with an empty file, which it removes again. The names are made during a build, so press **Start** after changing it. A drive whose filesystem it doesn't know is treated like PFS: `setfnsize` is asked.

<a id="long-names"></a>**Long names on a PFS drive.** This is only about PFS. SFS and FFS with long filenames take long names as they are, and are never touched. A PFS3 drive allows names of 31 characters until it is told otherwise, and copying longer ones could corrupt it. So the window runs `setfnsize` for the drive in **Copy into** before the first copy, and when you choose long filenames or another drawer. If the drive isn't set to 107 yet, it offers to run `setfnsize <drive:> 107` for you, and checks afterwards that it worked. Nothing is changed without your yes: it touches none of your files, but PFS3 has no way to make the number smaller again. **Check name length** on the Tools page asks at any time. (107 means names of up to 106 characters: PFS3 counts one more.)

If `setfnsize` is not on your Amiga, the window warns you before the copy. It is on [Aminet](https://www.aminet.net), in [disk/misc/PFS3_53.lha](https://aminet.net/disk/misc/PFS3_53.lha). Copy **only** `setfnsize` from it to `C:`; the other tools in there may be out of date and cause problems of their own. It needs Kickstart 2.04 or newer.

**The line at the bottom** says in a few words what is going on, how long it has taken and how far it is, and the line itself is the bar: the colour fills it from the left, behind the text. When nobody can say how far it is, as while the server is being asked, a block goes to and fro instead.

### For the curious

**How it works.** The window starts `pi python3 <scripts folder>/a314_run.py <script> <options>`. `a314_run.py` runs the script, turns accents and symbols into plain text (the A314 software ends a run when half of such a letter arrives), and reports the real exit code, which the `pi` command does not. You can try the same line in a Shell.

**Building it yourself** is not necessary. If you change `a314_retroplay_gui.c`, `amiga/build.sh` makes the program on any Debian, Ubuntu or Raspberry Pi OS machine with `sudo apt install gcc-m68k-linux-gnu` and the NDK's include files; commands for vbcc, SAS/C and m68k-amigaos-gcc are at the top of the source, but only `build.sh` has been tried with this version.

---

## Mac OSX / Linux Setup

**For Macs and Linux computers. With an A314 this part is optional**: the Amiga program has the Pi do all of it, as [described above](#what-the-program-does-for-you). Everything here is typed in a terminal on the Mac or the Linux computer, in the `whdsync` folder from step 1; nothing is typed on the Amiga.

### Run the setup

```bash
./setup.sh
```

That is the whole install: save the zip where you want it, unpack, run `./setup.sh`.

It will:

1. install the tools it needs (`apt` on Linux, Homebrew on macOS);
2. download and compile `unlzx`, which has no package anywhere (the source is 1990s C and leaves out the headers a modern compiler insists on — setup adds them, so it builds on a current Raspberry Pi OS and on macOS);
3. add the two text encodings Linux needs for Amiga filenames;
4. ask three questions — where the collection should go, which machines you build for, and whether you want failure notifications. It measures the drive you choose first and suggests how many collections fit (all five, the three plain ones, or one), showing the room each choice needs;
5. offer to set up the nightly update;
6. finish by checking everything.

It's safe to run again at any time: every step checks first and only does what's missing. `./setup.sh --yes` takes every default without asking; `./setup.sh --dry-run` shows what it would do and changes nothing. `./setup.sh --tools` only installs what is missing.

**You can also skip it.** On a Raspberry Pi (or another Debian-like Linux) a run that finds a tool missing installs it first — `wget`, `lha`, `7z`, `unar`, `unlzx`, `curl`, `unzip`, `python3`, `flock` and the locales old archives need, and `detox` or Pillow when a setting asks for them — whether you started it at the terminal, at night, or from the Amiga. That needs administrator rights:

- where `sudo` asks for no password, as on many a Raspberry Pi, it just happens;
- at a terminal, `sudo` asks you for your password as usual;
- otherwise nobody is there to type it, so the run doesn't wait: it tells you to run `./setup.sh --tools` once, and carries on if it can.

`./doctor.sh` says which of these applies to your machine. `AUTO_INSTALL="no"` in `retroplay.conf` turns it off. On a Mac it is off unless you set `AUTO_INSTALL="yes"`. Everything installed this way is recorded, and `./uninstall_deps.sh` removes it again.

### If it says "Permission denied"

The scripts are marked as executable already. Unpacking or copying them from the Amiga side, or by way of a USB stick or a network drive, can lose that mark. Go to the folder you unpacked the scripts to (for example `whdsync/scripts`) and set it again:

```bash
cd /home/pi/whdsync/scripts     # the folder with start.sh in it
sudo chmod +x *
```

The Amiga program doesn't need the mark.

### Your first run

```bash
./start.sh --plan      # optional: shows what WOULD happen (and which names would be cleaned); changes nothing
./all.sh               # the real thing
```

What to expect, in order:

| Phase | What happens | How long |
|---|---|---|
| `[1/5] Preflight` | Checks your settings, the tools and that the drive is there | seconds |
| `[2/5] Updates` | Fetches the artwork packs, then mirrors the Retroplay archives | minutes; **hours** on a first run |
| `[3/5] Plan` | Works out what each collection needs | seconds |
| `[4/5] Build` | Extracts, sorts, adds artwork and installs each collection | **hours** on a Pi |
| `[5/5] Finalise` | Makes file and drawer names Amiga-safe, writes the report, sends notifications, tidies up | seconds; minutes the first time on a Pi |

Each phase announces itself with the time, and long jobs show progress, so you can always tell it's working. A readable report is written to `logs/`, and a summary appears at the end, including how long extracting, sorting, the artwork merge and installing each took — the numbers to look at before changing any `JOBS` setting.

A run you start by hand at a terminal is also copied, as plain text, to `logs/last_run.log`, so you can read it back after it has scrolled away.

While it downloads, the line on screen says what it is doing — connecting, logging in, which folder it is reading, how many files have arrived — so a slow server never looks like a stuck script.

**You can stop it at any time with Ctrl-C.** Nothing is left half-installed: an interrupted build is redone next time, and everything already downloaded is kept and still reaches your collections.

When it finishes, your collections are in `build/retro_aga/`, `build/retro_ecs/`, `build/retro_rtg/`, `build/retro_aga_laced/` and `build/retro_ecs_laced/`. Copy the one you want to your Amiga's drive, or point your A314 or network share at it.

Five collections is five times the space and five times the artwork merge. On a small card, set `VARIANTS="aga ecs rtg"` (or just the one you use) in `retroplay.conf` — every run prints the list it is about to build.

---

## Everyday use

These are for a terminal on the Mac, the Linux computer or the Pi. On an Amiga with an A314, the window does the same: see [Using the window](#using-the-window).

```bash
./start.sh                 # menu, if you'd rather not remember options
./start.sh --status        # what happened last night, what's waiting
./all.sh                   # update and rebuild everything
./aga.sh                   # just the AGA collection (also ecs.sh, rtg.sh)
./start.sh --plan          # what a run would do; changes nothing
./start.sh --preview-new   # build just the new games; leave the collection alone
./start.sh --check-server  # can the download server be reached, and if not, why not
./doctor.sh                # check the setup, and be told how to fix anything wrong
```

`./start.sh --help` lists the everyday commands first; `./start.sh --help advanced`
explains the rest.

After the first run, a nightly update usually takes a few minutes: only newly published games are downloaded and added.

**New games appear in two places:** merged into your collection, and copied on their own into `build/new_aga/<date>/`, so you can send just the new ones to your Amiga instead of recopying everything. The run report and the notification list them by name.

---

## Where everything lives

```
whdsync/
├── artwork/          the iGame artwork packs
│   ├── iGame_AGA/{laced,lores}/{Covers,Screens,Titles}/...
│   ├── iGame_ECS/{laced,lores}/...
│   ├── iGame_RTG/{Covers,Screens,Titles}/...
│   └── TinyLauncher/
├── build/            your finished collections — this is what you copy to the Amiga
│   ├── retro_aga/  retro_ecs/  retro_rtg/  retro_aga_laced/  retro_ecs_laced/
│   └── new_aga/<date>/          only the games added that night
├── downloads/        the Retroplay mirror — the raw archives
│   ├── WHDLoad/  HD_Loaders/  JST/
│   ├── artwork_archive/         downloaded artwork archives
│   └── old/                     superseded archives, kept for a while
├── logs/             the latest log and run report — cleared on every run
├── .retroplay/       state: the queue, what's built, artwork manifests
│                     (tidied at the start of every run - only essentials stay)
├── retroplay.conf    your settings
└── the scripts
```

`logs/` only ever holds the most recent of each thing: the last run's report (`<date>.txt`, with its lists of games that have no artwork), `last_run.log` for the last run you started by hand, `all_cron.log` for the last nightly run, `update.log` for the last download pass, `retroerror.log` and `amiga_names.log` when the last run had something to put in them. There is no separate `reports/` folder any more — if you have one from an earlier version, the next run moves its newest report into `logs/` and removes it.

`build/` can live on another drive — set `OUTPUT_ROOT` during setup or in `retroplay.conf`. The scripts can also be in a `scripts/` subfolder, with everything else alongside it: with an A314 they are put there, and `./setup.sh` offers it.

---

## The download server

The archives come from the Turran FTP server: `ftp2.grandis.nu`, and its mirror `ftp.grandis.nu` if the first does not answer. Plain `grandis.nu`, used up to 0.6, is not a download address. The scripts log in as the anonymous user `ftp`; you need no account.

It is one person's server, and it has rules ([its FAQ](https://ftp2.grandis.nu/turran/faq)). The scripts keep to them, but two are worth knowing:

- **One connection per internet address.** Every machine on your home network shares one address, so run whdsync on **one machine at a time**, and close any other FTP program first.
- **Heavy use earns a temporary ban, and each one is longer.** The scripts stop at once when they are told so. Don't keep restarting them: check the ban, or lift it, at <http://grandis.nu:81>.

```bash
./start.sh --check-server
```

tells you whether the server lets you in and, if not, why and what to do. It downloads nothing.

| It says | What it means |
|---|---|
| "all the anonymous places are taken" | Everyone downloading anonymously shares one account, and it is full. Nothing is wrong at your end; a run waits and tries again, up to six times, then leaves it for the next one |
| "another connection from your internet address is open" | Another machine, another program, or a `wget` left over from a run that was killed. Stop it, wait a minute, try again |
| "temporarily banned" | Leave it alone for a while, or use the page above |
| "a download from this server is already running on this machine" | It gives the process number, and the command that stops it |
| "the connection that carries the files is blocked" | A firewall, VPN or router on your side. FTP needs outgoing connections to any port |
| "the server did not answer" / "said nothing" | It is down, or your address is blocked: check the page above |
| "the folder is not on the server" | The packs have moved. Set `DOWNLOAD_PATH` in `retroplay.conf` — no need to wait for a new release |

Changing between the two servers never downloads your collection again: only files that are new, or a different size, are fetched.

---

## Artwork

Artwork comes from the Turran FTP mirror and is installed where the merge step expects it.

```bash
./start.sh --artwork-status     # what's installed, and whether it's current
./start.sh --artwork-plan       # what an update would do — changes nothing
./start.sh --artwork-sync       # fetch and install everything
./start.sh --artwork-sync --for aga     # only what an AGA build needs
./start.sh --artwork-verify     # check what's installed
./start.sh --artwork-rollback iGame_AGA/lores/Covers    # undo one update
```

| Published archive | Installed as |
|---|---|
| `IGame_Covers_RTG.lha` | `artwork/iGame_RTG/Covers/…` |
| `IGame_Screens_AGA_Laced.lha` | `artwork/iGame_AGA/laced/Screens/…` |
| `IGame_Titles_ECS_LoRes.lha` | `artwork/iGame_ECS/lores/Titles/…` |
| `TinyLauncher.lha` | `artwork/TinyLauncher/…` |

A plain `--aga` or `--ecs` build uses the **LoRes** artwork; `--aga-laced` and `--ecs-laced` use the **Laced** artwork; `--rtg` uses the RTG packs.

**When a download fails.** The artwork host is sometimes busy and answers with an error (`503`). The build carries on with the artwork you already have, and the pack that failed is *not* recorded as up to date: its entry in `.retroplay` is left exactly as it was, and the "checked recently" stamp is cleared, so the next run tries again straight away instead of waiting out `ARTWORK_CHECK_INTERVAL_HOURS`. `./start.sh --artwork-status` lists anything still outstanding under **Last failure**.

**Refreshing artwork.** Every merge writes artwork from the packs' current version — `iGame.iff`, `iGame.data` and the rest — so updating a pack refreshes your collection. (Checking each file first was measured *slower* than simply writing it: 23 s against 11 s over 1500 games.)

The nightly gap-fill only visits games that have no artwork yet. To refresh **every** game, including those:

```bash
./all.sh --refresh-artwork                    # every variant, every game
./aga.sh --refresh-artwork                    # one variant
./start.sh --merge --aga --refresh-artwork --dest build/retro_aga
```

Each merge reports what it did: which mode it is in, and how many artwork files were added and refreshed. To leave existing artwork alone, use `--only-missing`.

**Artwork you already have is not downloaded twice.** Before fetching anything, the size of your cached archive is compared with the size the source reports (from its listing, or an HTTP header request — no download either way). Unchanged archives are reused.

**Which packs are replaced, and which are yours.** `iGame_AGA`, `iGame_ECS`, `iGame_RTG` (with their `laced`/`lores` folders) and `TinyLauncher` are this tool's own: they are always replaced with the source's current version, and no backup is kept. A pack you added yourself — `iGame_art`, or anything else — is never overwritten automatically (`ARTWORK_LOCAL_CHANGE_POLICY`), and keeps a backup so `--artwork-rollback` can undo an update. Put your own images in `artwork/iGame_art/` in whatever structure you like; they're used whenever a game has no artwork in the main packs.

### When no pack has the artwork

After every pack has been tried, the games still without artwork can be looked up elsewhere. This is **off by default**, and you decide what does the looking:

```
ARTWORK_FETCH="yes"
ARTWORK_FETCH_COMMAND="/home/pi/bin/find-cover"     # your command
ARTWORK_FETCH_LIMIT=25                              # per run
```

Your command is called as `<command> "<game name>" "<output .png>"`; it writes one picture and exits 0, or exits non-zero if it found nothing. People plug in an AI command line tool, an image-search API wrapper, or a script that picks from their own folder of pictures. Nothing is fetched unless you set this up.

What the suite does with the result: checks it really is an image, converts it to a proper Amiga IFF ILBM with the **same size and colour depth as your existing artwork**, then installs it into `artwork/iGame_art/<Game>/` (your own pack, which artwork updates never overwrite) and into the collection. It says what it is doing for each game and counts the results:

```
  [3/18] Blastaway: searching... found - converted and installed (320x128, 256 colours)
  [4/18] Zoetrope: searching... nothing found

  Artwork found and installed: 11
  Still without artwork:       7
```

Needs `python3` with Pillow (`sudo apt install python3-pil`). `./doctor.sh` checks it for you.

### Artwork of your own

If you have pictures you made or collected, put them in a folder and name it in `retroplay.conf`:

```
ARTWORK_OTHER_DIR="/home/pi/my_artwork"
ARTWORK_OTHER_USE="primary"     # or fallback, or no
```

- **`primary`** tries it before every `iGame_*` pack: wherever you have a picture, yours is used.
- **`fallback`** (what you get without the line) tries it as the very last folder: only for games that nothing else has a picture of.
- **`no`** leaves it out, and keeps the folder's name in the settings.

Inside it, make a folder for each game, named as the game's folder in the collection, with an `iGame.iff` in it: `Alpha/iGame.iff`. They can be at any depth. A layout like the packs' (`Screens/Games/A/Alpha/iGame.iff`, and `Covers` and `Titles`) works too, and then the artwork order counts.

The next run sees a change, in the settings or in the folder, and brings the collections up to date without building them again. After going from `primary` to one of the others, every game gets the packs' picture back. If the folder can't be found, for instance because its drive is not plugged in, the collection stays as it is. Artwork updates never touch the folder, and `./doctor.sh` says how many pictures are in it.

On the Amiga it is **Other artwork folder**, on the Task and Artwork pages (tick **Advanced**). The button beside it opens a file selector on the Pi's drive; the folder has to be there, because it is the Pi that adds the artwork. For one run only: `--other-artwork DIR` and `--other-artwork-use primary|fallback|no`.

### Which artwork a build uses, and what it falls back to

Each build tries its own artwork first, then works down the list until it finds a picture. "Your own art" is `artwork/iGame_art/`.

| Build | Order it tries |
|---|---|
| `--aga` | AGA (lores) → your own art → ECS → TinyLauncher |
| `--aga-laced` | AGA Laced → AGA (lores) → your own art → ECS → TinyLauncher |
| `--ecs` | ECS (lores) → your own art → TinyLauncher |
| `--ecs-laced` | ECS Laced → ECS (lores) → your own art → TinyLauncher |
| `--rtg` | RTG → AGA Laced → AGA (lores) → your own art → ECS Laced → ECS → TinyLauncher |
| `--set NAME` | that pack → your own art → TinyLauncher |
| no variant given | your own art → TinyLauncher |

Two things are added to these automatically:

- **Artwork you installed the older flat way** (`iGame_AGA/Covers/…` rather than `iGame_AGA/lores/…`) is tried immediately after the pack it belongs to, so nothing is lost.
- **Any other `iGame_*` pack you have** is tried last, after TinyLauncher — so a pack the list doesn't mention still gets used rather than ignored.

A folder in `ARTWORK_OTHER_DIR` comes before all of this, or after all of it: see [Artwork of your own](#artwork-of-your-own).

Within each pack, sections are tried in `ART_ORDER` — `Screens,Covers,Titles` by default, and `Covers,Screens,Titles` for RTG. Demos use `DEMO_ART_ORDER`.

---

## Amiga-safe names

The last job of every run that changed something is a pass over what was built, so that no file or drawer reaches the Amiga with a name it handles badly. It runs `amiga_names.py`, which sits beside the scripts, as

```bash
python3 amiga_names.py --apply <folder>
```

for each collection (`build/retro_*`) and each dated batch (`build/new_*/<date>`) — wherever your `build/` folder is, including on another drive.

`#` and `?` are AmigaDOS's pattern-matching wildcards and `\` is not a name character there, which is why those three go. `-` and `+` are ordinary, legal characters on the Amiga: WHDLoad slaves open their data files by name, so they are never touched.

| In a name | Becomes |
|---|---|
| `ä ö ü ß` (and `Ä Ö Ü ẞ`) | `ae oe ue ss` |
| `æ œ ø ł` | `ae oe o l` |
| any other accented letter (`é`, `ñ`, `ç` …) | the plain letter |
| `#` `?` `\` | `_` |
| `-` `+` and everything else | left exactly as it is |

- **It shows its progress** with the same bar as every other stage: first checking each folder, then one step per name changed. On most nights there is nothing to change and it stops after the check.
- **What it changed is recorded.** The run report gets one line (`[Amiga names] 12 renamed`), and every rename is listed in `logs/amiga_names.log`.
- **Nothing is overwritten.** If the Amiga-safe name is already taken, the file is left as it is and listed as `SKIP`.
- **It never fails a run.** If `python3` or `amiga_names.py` is missing, the run says so and carries on.
- **A quiet night skips it.** When nothing was built there is nothing new to rename — except the first time, so collections you built before this existed are cleaned on the very next run.
- **The folders the tool names itself are left alone** (`retro_aga`, the batch dates): only what is inside them is renamed.

Turn it off for one run with `--no-amiga-names`, or for good with `AMIGA_NAMES="no"` in `retroplay.conf`; `--amiga-names` turns it back on for one run.

To see what it would do without changing anything, ask for the plan — it lists how many names in each collection would change, with examples:

```bash
./start.sh --plan
```

or run the script yourself without `--apply`: `python3 amiga_names.py build/retro_aga`. `./start.sh --status` shows when the names were last checked, and `./doctor.sh` checks that `python3` and `amiga_names.py` are both there.

---

## Staying up to date

Once a day, a run asks GitHub for the newest version, and says so when there is one:

```
 A newer release is available: 1.0   (you are running 0.9.11)
 What is new:   https://github.com/craziazkowboi/whdsync/blob/main/CHANGELOG.md
 To install it: ./start.sh --update-suite
```

With an A314, [the program on the Amiga](#new-versions) looks for itself, and offers to install it on both sides. Everywhere else:

```bash
./start.sh --check-update        # look now (in a terminal it offers to install it, too)
./start.sh --update-suite        # download and install it
./start.sh --previous-version    # go back to the one before
```

**What is replaced.** Only whdsync's own files. `retroplay.conf`, downloads, artwork and collections stay as they are. If your scripts are in `whdsync/scripts/`, they are replaced there and the rest in the main folder. New settings are optional; `CHANGELOG.md` lists them.

**What is checked.** It is downloaded over HTTPS, from the repository in `REPO_URL` only. Before anything is replaced, the download has to be whole, complete, of the version that was announced, with every script of the same set and free of syntax errors, and without links or paths that lead out of the folder. If a file can't be replaced half way, the old set is put back. The version you had is kept in `.retroplay/previous_version/`. It is never installed during a run.

**Who decides.** `UPDATE_CHECK` in `retroplay.conf`: `yes` looks, and installs only when you say so; `auto` installs it by itself, after a run that worked or when the program on the Amiga starts; `no` doesn't look. Looking reads one version number and nothing else.

A folder you made with `git clone` is left to git: use `git pull` there.

You can also do it by hand: unpack the new `whdsync.zip` over the old folder, the **whole set**, since the scripts refuse to run as a mix of versions. If your scripts live in `whdsync/scripts/`, copy the new `*.sh` and `*.py` files there.

---

## The nightly run

```bash
./start.sh --schedule                 # every night at 02:00
./start.sh --schedule --time 04:30    # at a time that suits you
./start.sh --schedule --show          # what's scheduled now
./start.sh --schedule --disable       # stop it
```

The nightly run is silent unless something needs you. To hear about failures, set `NTFY_TOPIC` (a free [ntfy.sh](https://ntfy.sh) topic) or `NOTIFY_EMAIL` in `retroplay.conf`, then check it works:

```bash
./start.sh --test-notify
```

Output from the latest night goes to `logs/all_cron.log`, and its summary to `logs/<date>.txt`; each run replaces the previous ones. Artwork updates are part of the nightly run by default (`ARTWORK_SYNC="auto"`); set it to `ask` to fetch artwork by hand only.

---

## Settings

Settings live in `retroplay.conf`, looked for in this order: **the folder you ran the script from**, then the folder the scripts are in, then the folder above it (so it works whether the scripts sit in `scripts/` or not). With none, the built-in defaults are used and every run says so. `./start.sh --status` shows which file is in force.

**Artwork order.** The default is `Screens,Covers,Titles`. RTG uses `Covers,Screens,Titles` (set by `ART_ORDER_RTG`), because covers read better on an RTG display. Any variant can be overridden with `ART_ORDER_<VARIANT>`, and `--art` overrides everything for one run. Copy `retroplay.conf.example` if you don't have one; every setting is commented there, and the values in it are the built-in defaults. The ones people change most:

| Setting | Default | What it does |
|---|---|---|
| `VARIANTS` | `aga ecs rtg aga-laced ecs-laced` | Which collections to build. Each is a full copy on the drive |
| `NICE` | `auto` | Run extraction gently (`nice`, plus `ionice` on Linux) when nobody is watching — cron, a redirected log. `no` turns it off |
| `OUTPUT_ROOT` | `.` | Where `build/` goes — point this at a USB SSD |
| `ART_ORDER` | `Screens,Covers,Titles` | Which artwork iGame shows first |
| `ART_ORDER_RTG` | `Covers,Screens,Titles` | Overrides the order for RTG (`ART_ORDER_<VARIANT>` works for any variant) |
| `FILESYSTEM` | `pfs` | The [filesystem of your games drive](#the-filesystem). `pfs` = long filenames, for PFS, SFS and FFS with long filenames: up to 106 characters; every run ends with a reminder that a PFS drive (not the others) needs `setfnsize <drive:> 107` once, which the window on the Amiga [does for you](#long-names). `sfs` or `lnfs` = the same without the reminder. `ffs` = the original FFS, names of 30 characters |
| `ARTWORK_SYNC` | `auto` | Artwork is kept up to date as part of a run. `ask` = only when you run `--artwork-sync`; `no` = never |
| `AMIGA_NAMES` | `yes` | Make file and drawer names Amiga-safe at the end of a run (see [Amiga-safe names](#amiga-safe-names)). `no` turns it off |
| `AUTO_INSTALL` | `auto` | Install missing tools before a run: `auto` (on a Pi yes, on a Mac no), `yes` or `no`. Never waits for a password when nobody is there |
| `UPDATE_CHECK` | `yes` | A [newer version](#staying-up-to-date) on GitHub: `yes` = say so, `auto` = install it by itself, `no` = don't look |
| `PROGRESS_STYLE` | `auto` | `auto` = blocks on macOS, ASCII on Linux/A314; or `smooth`/`ascii` |
| `ARTWORK_OTHER_DIR` | *(empty)* | A folder with [artwork of your own](#artwork-of-your-own): a full path, or a name inside the whdsync folder |
| `ARTWORK_OTHER_USE` | `fallback` | `primary` = before the packs, `fallback` = after everything else, `no` = not used |
| `ARTWORK_KEEP_BACKUPS` | `2` | Previous artwork versions kept for rollback |
| `STATE_BACKUP` | `no` | Keep rolling copies of the state folder (queue and markers only) |
| `JOBS` | `auto` | How many things to do at once. `auto` is what each stage works out from the CPU count and the memory; `EXTRACT_JOBS`, `MERGE_JOBS` and `SORT_JOBS` set one stage, and `--jobs N` overrides them all for one run |
| `MIRROR_DIRS` | `HD_Loaders/Games, JST/Games, WHDLoad/Magazines, WHDLoad/Demos, WHDLoad/Games` | Which Retroplay folders are mirrored, comma separated. Each must be under `WHDLoad/`, `HD_Loaders/` or `JST/`. Add `WHDLoad/Games/Beta & Unreleased` for the betas |
| `DOWNLOAD_HOSTS` | `ftp2.grandis.nu, ftp.grandis.nu` | The download server's addresses, in the order to try them. Host names only |
| `DOWNLOAD_PATH` | `Retroplay WHDLoad Packs` | The folder on the server that holds the packs |
| `DOWNLOAD_PAUSE` | `0` | Seconds to wait between files. `1` or `2` is gentler if the server has banned you |
| `DOWNLOAD_TIMEOUT` | `60` | Seconds a server may go quiet, with no data arriving, before that attempt is given up and retried. Not a limit on the whole download. Finding and reaching the server has its own limit of 15 seconds |
| `ARTWORK_TIMEOUT` | `3600` | Seconds one artwork pack may take in all (an hour). `0` = no limit. A pack that runs out of time is left as it was and tried again next run |
| `RUN_LOG` | `yes` | Copy a run started by hand at a terminal to `logs/last_run.log` |
| `NTFY_TOPIC` | *(empty)* | Get told when a run fails |

See what's in force with `./start.sh --status`, and the full list in `retroplay.conf.example`.

`LOG_RETENTION_DAYS`, `LOG_MAX_MB` and `LOG_KEEP` from earlier versions are still accepted, so an older `retroplay.conf` keeps working, but they no longer do anything: `logs/` is cleared on every run instead.

---

## When something goes wrong

**Start here:**

```bash
./doctor.sh
```

It checks the whole setup and, for anything wrong, tells you the command that fixes it.

| Message | What it means |
|---|---|
| "the output folder did not pass its check" | The lines above it say what was found. Usually the USB drive isn't mounted: the "It is on …, mounted at …" line shows which disk that folder is really on. Nothing was changed — mount the drive and run again. If the marker file was deleted, or another copy of the scripts replaced it, and your collections are in the folder, the run repairs that itself and carries on |
| "some archives couldn't be extracted" (exit 5) | A damaged download. Everything else was installed; it retries by itself, and after three attempts fetches a fresh copy |
| "network or server problem" (exit 3) | The line after it says why, and what to do; `./start.sh --status` repeats it, and [The download server](#the-download-server) explains each one. It tries again next run, and `./all.sh --skip-update` builds from what is already downloaded. If downloads keep stalling on a very poor connection, raise `DOWNLOAD_TIMEOUT` (and `ARTWORK_TIMEOUT` if it is the artwork packs that don't finish) |
| "Syntax error", "Bad substitution" or "Illegal option -o pipefail" on Linux | On 0.6 and earlier: the script was started with `sh`. Since 0.7 that works too. Otherwise a file was damaged in copying: `./doctor.sh` names it. Copy the `.zip` itself across and unpack it there |
| The A314 window says "Unable to handle redirected input", or a run ends at once and says it is done | That is the window from 0.6 or 0.7, which the A314 `pi` command refuses to work with. Use the one from 0.8, and copy `a314_run.py` to the Pi with it |
| "Permission denied" when you start a script on the Pi | The scripts lost their executable mark on the way. In the folder you unpacked them to (for example `whdsync/scripts`), type `sudo chmod +x *` |
| The A314 window says "The Pi has no a314_run.py" | There is no whdsync in the folder that "Pi folder" and "Scripts folder" on its Set-up page make together. It looks for it elsewhere, and otherwise [puts it there](#on-the-pi) |
| The A314 window says "whdsync could not be put on the Pi" | The lines above it on the Output page say why. Mostly the Pi has no internet connection, or may not write in that folder: check "Pi folder" on the Set-up page |
| "This download can't be used" after `--update-suite` | Nothing was changed. GitHub can take a few minutes to hand out a version that has just been published: try again later |
| **Stop** does nothing in the A314 window, and it won't close | That was the window from 0.8. Use the one from 0.9, with its `a314_run.py` on the Pi |
| The A314 window says "this window has let go of it" | The `pi` command on the Amiga did not end by itself. The Pi has been told to stop, and you can go on. If it keeps happening, the line below it (`open …, packets …`) helps to find out why |
| The Amiga froze after the Pi was restarted | See *Restarting the Pi* under [Running it from the Amiga](#running-it-from-the-amiga-a314). Switch the Amiga off and on |
| **Mount Pi** says the Pi does not answer yet | The Pi needs a minute or so after switching on. Try again then; nothing has been mounted meanwhile, on purpose |
| **Mount Pi** says the drive is in the Amiga's list, but does not answer or can't be read | It was mounted, perhaps by your `S:User-Startup` or `DEVS:DOSDrivers`, before the Pi was ready. Restart the Amiga while the Pi stays on. To keep it from happening, take that entry out and use the button |
| Icons (`.info`) or other files are missing on the Amiga after a copy | Up to 0.9.5, files that were read-only on the Pi were left out. Update the scripts and the Amiga program, and press **Copy now**: only what is missing is copied |
| "belong to another user, so the Amiga may not be able to copy them" | whdsync was once run with `sudo`, or by root. Type the line it shows, once, on the Pi |
| The A314 window says "The A314 did not answer" | The Pi is still starting (it needs a minute or so), or its A314 service isn't running |
| "This machine asks for a password before it installs anything" | A tool is missing and nobody was there to type the password. Run `./setup.sh --tools` once at the Pi or over SSH, or, in a Shell on the Amiga, `cd PI0:whdsync` and then `pi bash setup.sh --tools` |
| "unlzx is not installed" | A warning, not a stop: the few `.lzx` archives are tried with `unar`. A run tries to build it once a day; `./setup.sh --tools` does it now |
| "scripts are not from the same version" | Some files weren't updated. Copy the whole set across |
| "no UTF-8 locale is installed" / "no ISO-8859-1 locale is installed" | A warning, not a stop: the run carries on, and a few old archives may extract with odd names. `./setup.sh` adds the locales. Any of `en_GB`, `en_AU`, `en_US` or `C.UTF-8` will do |
| A game has no artwork | Ask why: `./merge.sh --why SuperSkidmarks -d build/retro_aga`. It lists every set and section it looked in, and anything in `artwork/` with a similar name |

**Ask it why:**

```bash
./start.sh --why-build aga     # why this collection would (or wouldn't) be rebuilt
./start.sh --why-artwork NAME  # where artwork for one game was looked for
./start.sh --why-space         # where the disk space has gone
./start.sh --why-queued Zool   # why an archive is (or isn't) waiting to be processed
./start.sh --show-failed       # archives that wouldn't extract, games with no artwork
./start.sh --retry-failed      # try the set-aside archives once more
./start.sh --unlock-stale      # clear a lock left by a run that no longer exists
./start.sh --support-bundle    # one file to send when asking for help
./start.sh --clean-backups     # delete saved state backups and old artwork (asks first)
```

None of these need the archive tools, so `--doctor` and `--status` still work on
a machine where `lha` or `7z` is what's missing.

**`--support-bundle`** writes `logs/whdsync-support-<date>.tar.gz`: versions, OS
and tool versions, your settings, `--status`, the doctor report, queue and
manifest summaries and the last 500 lines of each log. It never contains a
game, archive or artwork file, and your ntfy topic, notification e-mail,
artwork search command, anything named like a token, key or password,
passwords in URLs and your home folder's name are replaced with `<hidden>`
or `~` — in the logs as well as the settings. Look inside before you send it:
`tar -tzvf logs/whdsync-support-*.tar.gz`.

Each answers from what the run actually recorded — the queues, the build markers
and each collection's own manifest — not from a guess.

**Only one run at a time.** A build takes a lock, and the stage scripts
(`merge.sh`, `sort.sh`, `extract.sh`, `update.sh`) take the same one when you run
them by hand, so nothing can work on a collection a nightly build is halfway
through. If a run is killed outright, the next one takes the lock over by itself;
`--unlock-stale` is there for the rare case where it can't. It shows the PID,
machine, start time, command and script version that took the lock, and it never removes a
lock whose run is still alive or which was taken on another machine.

**Exit codes**, if you script around it: `0` done, `2` nothing to do, `3` network, `4` setup problem, `5` some archives failed, `130` interrupted.

The last run's logs and its summary are both in `logs/`. They are replaced by the next run, so copy anything you want to keep (or make a `--support-bundle`, which is never cleared).

---

## Uninstalling

**Stop the nightly run, keep everything else:**

```bash
./start.sh --schedule --disable
```

**Remove the tools it installed for you** — and only those; anything you already had is left alone:

```bash
./uninstall_deps.sh --dry-run    # see what would go
./uninstall_deps.sh              # do it
```

It works from the list of what was installed, kept in the main folder (`.retroplay_installed_deps.log`), and finds it whether the scripts sit there or in `scripts/`.

**Remove everything:** disable the schedule, run `./uninstall_deps.sh`, then delete the folder. Your collections are just files in `build/` — copy them somewhere first if you want to keep them.

---

## How it keeps your collection safe

Every one of these has an automated test that fails if the protection is removed:

- **Your collection is never removed before its replacement is ready**, and free space is checked before each stage.
- **An unmounted drive is refused**, rather than quietly rebuilding hundreds of GB onto your SD card.
- **A damaged archive never blocks the rest**, and a file that isn't an archive at all is never taken for one. It's retried, then re-downloaded, and always reported by name.
- **Interrupted downloads are never treated as complete**, what did arrive is never forgotten, and an interrupted build is redone rather than left half-installed.
- **Artwork you changed is never overwritten**, and the previous version is kept so an update can be rolled back.
- **Two runs can't overlap**, and a refused run says which one holds the lock.
- **Your queue of pending downloads is backed up** every run, and restored if it's ever lost.
- **Filenames are made Amiga-safe** (the limits of your filesystem, and no accented letters or `# ? \`) before anything reaches your Amiga.

---

## Command reference

Every script takes `-h` / `--help`. Options are case-insensitive where a variant is named (`--AGA` works).

### Everyday commands

| Command | What it does |
|---|---|
| `./setup.sh` | Install and set up everything (safe to repeat) |
| `./all.sh` | Update and build every configured variant |
| `./aga.sh` `./ecs.sh` `./rtg.sh` | Build one variant (pass any `start.sh` option) |
| `./start.sh` | Menu |
| `./doctor.sh` | Check the setup and explain any fixes |
| `./start.sh --version` | The one suite version and release |
| `./start.sh --make-copyable` | Take the write protection off the files in `build/`, which the A314 can't open. Every run that builds does this at its end, and the Amiga program when it needs it |
| `./start.sh --install-missing-tools` | Install everything that is missing now, and nothing else (the same as `./setup.sh --tools`) |

### `all.sh` — the engine

| Option | Meaning |
|---|---|
| `--aga` `--ecs` `--rtg` `--aga-laced` `--ecs-laced` | Build just this variant (repeatable) |
| `--set NAME` | Build using the `iGame_NAME` artwork pack |
| `--other-artwork DIR` | [Artwork of your own](#artwork-of-your-own), for this run |
| `--other-artwork-use primary\|fallback\|no` | Try it before the packs, after everything else, or not at all |
| `--variants LIST` / `--variant NAME` | Variants as a list: `--variants aga,ecs` |
| `--clean` | Rebuild from scratch, discarding the existing collection |
| `--rebuild` | Rebuild from the archives you already have (no server check) |
| `--skip-update` | Don't check the server |
| `--force` | Also fill in artwork for games that have none |
| `--refresh-artwork` | Rewrite artwork for **every** game, not just gaps |
| `--no-amiga-names` / `--amiga-names` | Skip (or force) the Amiga-safe names clean-up for this run; `AMIGA_NAMES` sets the default |
| `--dry-run` / `--plan` | Show what would happen, including which names the clean-up would change; change nothing |
| `--dest DIR` | Build into this folder (single variant only) |
| `--art LIST` / `--demo-art LIST` | Artwork order, e.g. `Covers,Screens,Titles` |
| `--ffs` / `--pfs` / `--sfs` / `--lnfs` | Filename limits to enforce: 30 characters for the original FFS, or 106 for PFS, SFS and FFS with long filenames (LNFS) |
| `--detox` / `--no-detox` | Clean filenames with detox, or don't |
| `--status` | Last run, what's queued, drive, schedule |
| `--test-notify` | Send a test notification |
| `--cron` | Unattended mode: full `PATH`, own log (`logs/all_cron.log`, latest run only), no prompts |
| `--preview-new` | Build the dated folder of just the new games; leave the collection alone |
| `--jobs N` | How many things to do at once (overrides `JOBS` in the config) |
| `--quiet` / `--verbose` / `--debug` | How much to print |
| `--version` | Print the version and exit |
| `--color=auto\|always\|never` | Colour, regardless of whether output is a terminal. `NO_COLOR` or `NOCOLOR` set to anything turns colour off; an explicit `--color=always` still wins, as the [no-color.org](https://no-color.org) convention says |

### `start.sh` — the front end

Accepts the variant and formatting options above, plus:

| Option | Meaning |
|---|---|
| `--sync` (or `--auto`) | Update and build the collections in `VARIANTS` (`retroplay.conf`), or the one you name: `--sync --rtg` |
| `--plan` | Show what a run would do, including how many MB it would download and the names plan |
| `--update` `--extract` `--merge` `--sort` `--quick` | Run one stage only |
| `--rebuild` | Rebuild from downloaded archives |
| `--status` | Full status |
| `--test-notify` | Check notifications work |
| `--setup` | Run the setup helper |
| `--schedule [options]` | Set up, show or remove the nightly run |
| `--doctor` | Check the setup, including whether the download server can be reached (`--doctor --offline` leaves the server alone) |
| `--check-server` | Can the download server be reached, and if not, why not. Downloads nothing |
| `--check-update` | Is there a newer version of whdsync on GitHub? |
| `--update-suite` | Download it and install it. Settings and collections are not touched |
| `--previous-version` | Go back to the version before the last `--update-suite` |
| `--artwork-status` `--artwork-plan` `--artwork-sync` `--artwork-verify` `--artwork-rollback NAME` | Artwork (see below) |
| `--no-amiga-names` / `--amiga-names` | Skip (or force) the Amiga-safe names clean-up for this run |
| `--only-missing` | Merge only games with no artwork |
| `--refresh-artwork` | Rewrite artwork for every game |
| `--report-missing FILE` | Write the no-artwork list to a file |
| `--skipchk` `--skip-variant-sort` | Skip the filename check / the variant sort |
| `--exit` | Leave the menu |

### `artwork_sync.sh` — the artwork packs

| Option | Meaning |
|---|---|
| `--status` | What's installed and whether it's current |
| `--plan` | What an update would do; changes nothing |
| `--sync` | Download, check and install |
| `--verify` | Check what's installed and the cached archives |
| `--rollback NAME` | Restore the previous version, e.g. `iGame_AGA/lores/Covers` |
| `--for VARIANT` | Only what this build needs (`aga`, `aga-laced`, `ecs`, `ecs-laced`, `rtg`) |
| `--all-artwork` | Everything the source offers |
| `--tinylauncher` | Include TinyLauncher |
| `--force` | Re-download and re-install even if unchanged |
| `--yes` | Don't ask; use the configured policies |

### `artwork_fetch.sh` — artwork the packs don't have

Off unless `ARTWORK_FETCH="yes"`; normally run for you by `all.sh`.

| Option | Meaning |
|---|---|
| `--list FILE` | Games with no artwork (produced by the merge step) |
| `--variant NAME` | Which collection they belong to |
| `--dest DIR` | That collection's folder |
| `--limit N` | Stop after N games this run |
| `--dry-run` | Show what would happen; fetch nothing |

### The stage scripts

Run these directly only if you want one job done. Each works out which collection you mean from the variant you name, or uses the only one you have.

| Script | Options |
|---|---|
| `merge.sh` | variant options, `-d DIR`, `--art LIST`, `--demo-art LIST`, `--only-missing`, `--refresh-artwork`, `--report-missing FILE`, `--why NAME`, `--a314`, `--custom`, `--debug` |
| `sort.sh` | `-d DIR`, `--ffs`, `--pfs`, `--sfs`, `--lnfs`, `--skipchk`, `--skip-variant-sort`, `--detox`/`--no-detox`, `--custom` |
| `extract.sh` | `-d DIR`, `-u` (unattended), `--exclude-tags LIST`, `--only-tags LIST`, `--jobs N`, `--debug` |
| `update.sh` | `--dry-run` (what would be downloaded, and how much), `--check` (the same as `start.sh --check-server`) — the folders it mirrors are `MIRROR_DIRS` in `retroplay.conf`; `--help` lists them |
| `quick.sh` | **deprecated** — it now runs `./start.sh --preview-new` and passes your options through. It will be removed in a later release |

`merge.sh`, `sort.sh` and `extract.sh` also take `--jobs N`. Run by hand, each
takes the same lock a build does, so they cannot clash with a nightly run.

`merge.sh --why NAME` is the one to reach for when a game reports no artwork: it lists every set and section it looked in, and anything in `artwork/` with a similar name.

### Setup and housekeeping

| Command | Options |
|---|---|
| `setup.sh` | `--tools` (only install what is missing), `--yes`, `--dry-run`, `--cron`, `--no-cron` (with `--yes` it takes the number of collections that fits the drive) |
| `install_cron.sh` (`start.sh --schedule`) | `--time HH:MM`, `--daily`, `--show`, `--disable`, `--dry-run`, `--yes` |
| `uninstall_deps.sh` | `--dry-run`, `--yes` |
| `doctor.sh` | `--offline` (don't contact the download server), `--color=MODE` |

### Exit codes

`0` done · `2` nothing to do · `3` network or server problem · `4` setup or option problem · `5` some archives couldn't be extracted · `130` interrupted

## For developers

```bash
tests/run_tests.sh                    # 1054 tests, no network needed
tests/option_matrix.sh                # 261 runs: every option of every script
MATRIX_SECTIONS="1 2" tests/option_matrix.sh    # just some sections
```

Both run offline against mock tools and a mock server, so a full run takes minutes and touches nothing outside its temporary folder. GitHub Actions runs them on Ubuntu and macOS (bash 3.2), plus ShellCheck.

Released as `whdsync.zip` (unpack and run `./setup.sh`) and `whdsync.bundle` (a complete Git repository in one file: `git clone whdsync.bundle whdsync`).

The layout: `all.sh` is the engine; `a314_retroplay_gui.c` is the Amiga front end; `start.sh` is the front end; `update.sh`, `extract.sh`, `merge.sh`, `sort.sh` and `artwork_sync.sh` each do one job; `amiga_names.py` is the end-of-run names clean-up, called by `all.sh`; `a314_run.py` runs any of them for the window on the Amiga; `lib.sh` holds everything shared (section 18 is the download server: its rules, and what its refusals mean). `tests/gui_host/` lets the Amiga program be compiled and run on a PC. `amiga/` is what builds it: a start-up, the system calls it makes, and a converter to the Amiga's file format. `A314RetroplayGUI` and `docs/` come from there; the tests notice when the program is older than its source. All scripts carry a version stamp and refuse to run as a mixed set.

Contributions welcome — please keep the tests passing, add one for whatever you change, and stick to bash 3.2 (macOS ships it) outside `merge.sh`.

---

## Thanks

In alphabetical order:

- The **A314 community** on Discord
- The **EAB community**
- The **iGame artwork packs** and their maintainers
- **Retroplay**, for the WHDLoad archives
- **Turran FTP**, where the artwork packs come from

This tool downloads publicly published archives. Make sure you're entitled to the games you use.

---

## Licence

MIT — see [`LICENSE`](LICENSE). It covers these scripts only; the WHDLoad
archives, artwork packs and games belong to their respective authors.
