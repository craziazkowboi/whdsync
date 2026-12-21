# whdsync suite 2026.12.22.2

## Since 2026.12.22.1
- "Restricted to 10 simultaneous logins" is recognised: it is the anonymous
  account everyone shares being full, not a refused login. The mirror is tried,
  then it waits and tries again, up to six times.
- The update line always says what it is doing (connecting, logging in, reading
  a folder, how long it has waited) instead of sitting still.
- 15 seconds to find and reach the server (was 60, on every address it has),
  and IPv4 first.
- A server that answers but says nothing, and a blocked data connection, are
  described as such.
- A wget left over from a killed run is named, with the command to stop it.
- A lost job status on macOS bash 3.2 can no longer look like a failed download.
- tests/: mocks answer like real wget and .lha files; new sections 125-130.

# 2026.12.22.1

Replace the complete set of scripts (all.sh refuses a mix of versions).
retroplay.conf keeps working as it is; the new settings are optional.

## Downloads
- Fixed: downloads used `grandis.nu`, which is not one of the server's FTP
  addresses. Now `ftp2.grandis.nu`, then its mirror `ftp.grandis.nu`.
- New settings: DOWNLOAD_HOSTS, DOWNLOAD_PATH, DOWNLOAD_PAUSE.
- New: `./start.sh --check-server` (also `./update.sh --check`, and in doctor.sh).
- Failures say why (banned, connection limit, login, no answer, name lookup,
  folder moved) and what to do, on screen, in the report, in the notification
  and in --status.
- A ban stops the run at once instead of being retried.
- Switching address never re-downloads files that have not changed.
- Fixed: archives that arrived before an interrupted download (Ctrl-C, reboot,
  power cut) were never added to an existing collection.
- Fixed: wget's .listing files were counted and queued as new games.
- Fixed: --plan opened one connection per letter folder; now one per pack. It
  also compares sizes and shows how many MB would be downloaded.
- Fixed: re-published files in "Beta & Unreleased" were lost (the "&").
- Wget2 and BusyBox wget are recognised and explained.
- Live count of files downloaded; Ctrl-C stops the download at once.

## Building
- Fixed: a file that is not an archive (an error page saved as .lha) passed
  both the download test and the extraction, so the game was silently missing.
- Fixed: a full build with failed archives reported "No errors logged".
- Fixed: a missing unlzx stopped the whole build; .lzx now falls back to unar.
- New: the run report and notification name the games that were added.

## Smaller fixes
- merge.sh run by hand ignored DEMO_ART_ORDER.
- Artwork packs could be downloaded again though unchanged when the server
  replied over HTTP/1.1 (Raspberry Pi OS and macOS awk).
- A second artwork rollback could not find the backup made by the first.
- --artwork-plan showed the wrong target folder.
- doctor.sh: `--offline` skips the server check.
