# Backing up with Newton Connection for Mac OS X (NCX)

newton-re docks with NCX over your network by the Dock's **Network**
connection.  Docking this way is **not encrypted**: use it on a home network
only.

The steps below are those of NCX 3.0.2.  It has backed up and restored a
newton that called it with the Dock TCP package.  By the Network connection it
has been found in the list, has backed up the changes of a newton it knew, and
has restored into an empty one (without packages).  Not tried: its first, whole
backup of a newton over this connection, and restoring packages.

1. Copy your store file somewhere safe first.
2. On the Mac, open NCX.  If it shows an earlier backup, choose File > New:
   it waits for a Newton only in a new window.
3. On newton-re, open Dock from Extras and choose **Network** under "Connect
   via".
4. Tap **Address**.  With NCX waiting, the Mac should appear in the list:
   tap it, then **Save**.  If it does not, give its IP address (port 3679
   unless you changed it) and tap **Save**.
5. Tap **Connect**, then press Backup or Restore in NCX.

Things to know:

- **Back up only one newton-re per Mac, for now.**  Every newton-re answers the
  same serial number, and NCX 3.1 names its backup file by it, so two share a
  file.  Seen: the second's backup took 83 entries out of the first's file,
  its own notes were not saved, and a meeting was deleted on the Newton without
  asking.  Before trying with a test newton, move its backup file out of NCX's
  way.
- After a connection ends, quit NCX and open it again before the next.
- Do not press Backup or Sync with a Newton that lacks what the backup file
  holds (an empty one, say): restore it first.
- A restore brings back the Internet setups before the preference that says
  which is the default.  If a restore is cut off, networking through the NIE
  may say "No link setup is defined": choose the setup again in Internet
  Setup.  The Network connection does not use it.
- The Network line is in the Newton's System soup, so a backup carries it.  On
  a machine that is not newton-re it only says that it cannot connect.
