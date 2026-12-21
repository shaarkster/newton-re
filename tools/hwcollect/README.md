# tools/hwcollect - a Newton package that collects handwriting

`HWCollect.pkg` ("Writing Collector" in the Extras drawer, with an icon of its
own, `src/part0/resources/`) asks the writer to
copy out short sentences and keeps the ink of each with the sentence, as
training data for an open handwriting recognizer (`docs/recognition/ink-reader.md`).
It uses only what NewtonOS 2.x has, so the one package runs on a
MessagePad 2x00 or eMate, in Einstein, and in newton-re's own builds
(the desktop, the reMarkable, the Boox, Android).

## What the writer sees

A NewtonOS 2.x application as the built-in ones are: `protoApp`'s framed
base, its title at the top and its status bar at the bottom (the clock and
the close box), with three pages between them.

1. **Consent:** what the writing is for, what is kept (the ink,
   the time of each stroke, the sentence, the kind of device and the three choices below - no name),
   and the licence: the writing is shared with everyone under **CC BY
   4.0** (Creative Commons Attribution), the credit being "the newton-re
   handwriting collection's contributors" - no names.  (The owner's
   choice, 2026-12-18, "for now": a later change of licence would apply
   only to writing collected after it, so each sample keeps its own.)
   "No thanks" closes the application and nothing is kept; "I agree" goes on.
2. **Details:** first "What will you write this time?", a label picker of
   the way of writing (print, cursive, mixed).  It is asked each time the
   application is opened ("tap to choose"; "Start writing" waits for it) and
   holds for every sentence until the application is closed or it is
   changed, so that no sample is marked by a choice forgotten from another day.
   Then the usual choices, which are remembered: the writing hand (right,
   left) and what is written with (pen, finger, mouse or trackpad: a
   mouse's writing is kept but marked, as it is not handwriting).  While
   writing, "Writing choices…" in the "i" button's list comes back here;
   changing a choice throws away ink not yet kept with Next, and the samples
   already kept stay as they were marked.
3. **Writing:** the sentence at the top, the writing area under it, a
   counter, and Redo (the ink thrown away), Skip (the next sentence,
   nothing kept) and Next (the ink kept, the next sentence) twice: in a row
   at the right just above the writing area, nearer the writing hand, and
   in the status bar.
   After 20 the counter says "enough for today, thank you!" (more can be
   written).

The status bar has, as the built-in applications' do, the **"i"** button
after the clock - its **About** says what the application is for and how
the writing may be used (CC BY 4.0, the credit, what is kept, that nothing
leaves the Newton unless the writer sends it) - and, once the writer has
agreed, the **Action** button beside the close box, which sends the
samples (below, "Getting the samples").

Each sample is kept the moment Next is tapped, so the writer can stop at
any time with the close box: everything kept so far stays (only the ink
of a sentence not yet passed with Next is dropped), and opening the
application again goes straight to the details page and on from the
sentence after the last.

The prompts (`prompts.txt`, 2,827, made by `makeprompts.py`; regenerate,
don't edit; plain ASCII, as `build.py` checks) are short enough for a MessagePad's screen and of four kinds:

| Kind | How many | From |
|---|---|---|
| Sentences written for the package | 161 | `own-sentences.txt` (every letter, the digits and the common marks often; a quarter Newton-style notes) |
| Short sentences from public-domain books | 1,680 | Project Gutenberg's Aesop, Grimm, Peter Pan, Oz, Tom Sawyer, Treasure Island, Pride and Prejudice and Sherlock Holmes: five to twelve words, plain marks, no dialect spellings, none sharing four words with the recognizer's test passages (Alice, which they come from, is not used) |
| Word groups | 586 | the Newton's own word lists (`romsrc/lexicons/`): its 866 most common words in threes, first names in threes, cities in threes |
| Notes | 400 | made by the script: times, dates, phone numbers, prices, addresses, shopping and to-do lines |

    python3 tools/hwcollect/makeprompts.py --book pg16.txt --book pg21.txt ... --leave-out handwriting-passage.txt

Each writer goes through them in an order of their own: from a random
place, with a random step (a prime the list's length is not a multiple
of), both kept in the settings entry, so 2,827 prompts pass before one
comes back and two writers rarely write the same ones side by side.

## What is kept

The soup `HWCollect:newtonre` (a union soup, on the default store), one
entry a sample:

| Slot | What |
|---|---|
| `kind` | `'sample` (one entry `'settings` holds the writer's choices) |
| `prompt` | the sentence |
| `strokes` | the strokes, each a `'stroke` binary: four bytes a point, v then h, in eighths of a pixel, big-endian (`docs/recognition/README.md`, "Stroke bundles") |
| `strokeTimes` | one a stroke: `[down, up]`, when the pen went down and came up, in ticks after `startTime`; nil for a stroke whose times are not known (samples from 2026-12-19 on, `version` 2) |
| `bounds` | only in the samples before that: each word's bounds, as the recognition system handed its ink over |
| `startTime`, `endTime` | the ink's, in ticks (sixtieths of a second); `made`, the entry's, in minutes (`Time()`) |
| `writer` | a random twelve-digit number made once per device, to tell one writer's samples from another's - not who they are |
| `n` | the sample's number for this writer (0, 1, ...; samples kept before it was added have none: `made` stands in) |
| `sent` | when it was mailed (the mail format's `TextScript`), so the next mail takes the ones not yet sent |
| `received` | on a Newton the samples were beamed to: when it put them away |
| `hand`, `style`, `input` | the three choices as they were when the sample was kept (`style` is not in the settings entry: it is the session's) |
| `licence` | `"CC BY 4.0"` - kept with every sample, so that samples under another licence later stay told apart |
| `device` | Gestalt's system information (manufacturer, machine type, ROM version and stage, screen size and resolution) and `newtonre` (true on a newton-re build) |

How the ink is had: the writing area is a plain view that allows strokes
and reads nothing (`viewFlags` visible, clickable, strokes allowed), so the
recognition system hands it each stroke as the pen comes up
(`viewStrokeScript`); the view takes the stroke at its full precision
(`ExpandUnit`), its times (`GetUnitDownTime`, `GetUnitUpTime`), and draws
what it has kept.  It must answer true.  A stroke it left to the system
would become ink, and after ink the system passes over every stroke, and
every click, begun within half a second of the one before
(`HandleUnitList`, ROM 0x0019d72c: a tap just after writing is taken for
writing), so that only the first stroke of a word would come.  Ink that
comes back as a word's stroke bundle all the same (`viewRawInkScript`) is
kept too, its strokes' times nil unless it is of one stroke.

**On a newton-re build** each sample is also printed into the log as one
line (`hwcollect: sample|writer|n|hand|style|input|licence|sentence|times|x,y x,y;...`,
the times each stroke's `down,up` or `-`, the points in eighths of a pixel), which `fromlog.py` reads:

    python3 tools/hwcollect/fromlog.py newton.log [more.log ...] -o samples.jsonl

(one JSON object a line: `writer`, `n`, `hand`, `style`, `input`,
`licence`, `text`, `strokes` as `[[x, y], ...]` per stroke, `strokeTimes`
as `[down, up]` or null per stroke, `source`).

## The same writer on two Newtons

The details page shows the writer number ("Writer number: 8150 2381
5349").  "Same writer as another Newton…" (also "Writer number…" in the "i"
list) opens a slip where the number
of the writer's other Newton is typed twice (spaces and dashes allowed);
twelve figures, the same both times, and this Newton's new samples carry
it.  Samples already written keep the number they had, and the first
number is kept in the settings as `ownWriter`.  The Owner Info is not
used: a number made from a name could be made by anyone who guessed the
name.

## Deleting the samples

Removing the package leaves its soup, so the "i" button's list has
"Delete samples…": it says how many samples the Newton holds and how many
have not been sent; Delete sent removes the ones mailed, beamed or copied
to the Notepad, Delete all removes every one (a first tap, when some have
not been sent, only says so; the second deletes them).  "Give me a new
writer number" gives the writer a new random number as well.  The
settings (the consent, the choices, the place in the sentences) stay.
The notes Copy to Notepad made are the writer's to delete in the Notepad.
The list's "Writer number…" opens the same slip as the details page's
button.

## Getting the samples

The writer's ways are on the Action button - Mail, Beam and Copy to
Notepad; `dock.py --soup` and the log are ours, for our own devices.
`fromlog.py` reads them all (a sample that comes more than one way - the
same writer, number and sentence - is kept once).

The log is not to be trusted for a long sample: a line of ~6 KB reaches
newton.log in pieces, other threads' lines between them, and on the
reMarkable Move (2026-12-17) a piece came ~1000 lines later, after Qt's
warnings, or after the log had been copied, and one sample's middle was
never put together right.  `fromlog.py` rejoins what it can; the soup
(Copy to Notepad, Mail, `dock.py --soup`) is the whole ink.  The cause:
written to a file, stdout was buffered 4 KB at a time, so a longer line went
out in pieces and stderr's lines landed between them.  Since 2026-12-20
newton line-buffers stdout with room for 64 KB (not on Windows), so a
sample's line is written whole (ctest `host.NewtonOutputLine`); a newton
built before then still breaks them.

- **Copy to Notepad** (the Action button's own item, a `routeScripts`
  entry): every sample not yet sent goes into the Notepad as the mail's
  text below, ten samples at most a note (fewer if a note would pass 24,000
  characters), titled "Handwriting samples (N) - Writing Collector", and
  is marked sent.  From there it leaves as any note does - NCX's Notes
  export on a Mac, NCU's Notepad export (text only) on Windows, or the
  Notepad's own Mail, Beam, Print - and the writer sends the text file to
  the collection however they like.  A sample is ~1.5-2 KB of text, so ten
  make a note of ~20,000 characters.  Not yet tried with NCX or NCU on a
  real Newton.

- **Mail** (the Action button, on any Newton with a mail transport: ours,
  or a MessagePad's with an Internet mail client).  The target
  (`GetTargetInfo`) is the samples not yet mailed, ten at most - when all
  have been, the last ten again - and the format, `hcFormat` (registered
  for the data class `|samples:HWCollect:newtonre|` by the part's
  `InstallScript`), gives the transport text as it sends (`TextScript`,
  which also marks them `sent`):

      hwcollect-mail 3
      (two lines saying what it is)
      @ WRITER|N|HAND|STYLE|INPUT|LICENCE
      t PROMPT
      m MADE START END     the entry's time (minutes), the ink's start and end (ticks)
      d MANUFACTURER|MACHINETYPE|ROMVERSION|ROMSTAGE|WIDTH|HEIGHT|RESX|RESY|NEWTONRE
      b L,T,R,B ...        each word's bounds (samples before 2026-12-19)
      p DOWN,UP - ...      each stroke's times, ticks after START ("-": not known;
                           as many "p" lines as needed)
      s X,Y DDDD...        a stroke: its first point, then each point's
      + DDDD...            difference from the one before, x then y
      end

  (Version 1, before 2026-12-18's afternoon, had no `m`, `d` or `b`
  lines, version 2 no `p`; `fromlog.py` reads them all.)  So everything the soup entry holds
  goes, but the entry's soup bookkeeping.

  A difference d is z = 2d (d >= 0) or -2d-1, written as the character
  63+z when z < 64, else `!` and two characters (63 + z div 64, 63 + z mod
  64), else `"` and three; lines stay under 76 characters of plain ASCII,
  so no mail system rewrites them, and a sample's ink is ~2 KB rather than
  the log line's ~6 KB.  The text is put together in one binary with
  `StuffByte` and made a string once (`ExtractCString`): a MessagePad's
  heap takes ten samples easily.  Save the mail (or the whole mailbox) and
  give it to `fromlog.py`; a quoted reply's `> ` is let be.
- **Beam** (the same button): the target as a frame, to another Newton with
  the Writing Collector, whose `PutAwayScript` adds each sample it does not
  have yet (the In Box's Put Away) - a MessagePad's samples gathered on the
  one that sends the mail or docks.
- **Our own devices:** `tools/dock/dock.py --soup HWCollect:newtonre -o
  samples.nsof --connect HOST:PORT` (or `--spawn` a newton) docks as the
  Newton Connection does - Connect tapped in the Connection application -
  and copies the soup from every store that has it ('snds') into one NSOF
  file, which `fromlog.py` reads (it is a tool of this repository, not
  something to ask a writer to install):

      python3 tools/hwcollect/fromlog.py samples.nsof -o samples.jsonl

  Tried against newton-re's docker (ctest `host.NewtonHWCollect.dock`); a
  MessagePad or Einstein speaks the same protocol, not yet tried.

## Building it

    python3 tools/hwcollect/build.py --newtonscript build/host/host/newtonscript [-o OUT.pkg]

(default output `build/hwcollect/HWCollect.pkg`).  The source is
`src/`: `package.txt` (the package's directory, `tools/armpart/README.md`;
its flags 0, so the Newton keeps the package LZ-compressed on its store, as
the Newton Toolkit's packages are - a package file itself is never
compressed on the way: 133 KB to send, ~80 KB on the store)
and the frames part as a `romsrc.py` tree, `part0/` - `layout.tsv` pins
only the part frame to the start of the area, the builder lays out the
rest; `objects/app.ns` is the whole application in the tree's notation
(`romsrc/README.md`: frames, arrays, literals, `@protoName` magic
pointers, functions written where they are used).  `build.py` drops its
`//` comment lines (the notation has none), packs `prompts.txt` into
`resources/prompts.bin` - a count, each prompt's offset, then the prompts
as one-byte text, each ended by a zero byte; the application takes one out
when it is shown (`ExtractLong`, `ExtractCString`), so the 2,827 prompts
are ~110 KB rather than ~250 KB of strings - and runs `romsrc.py package pack`, which compiles the
functions with the host's NewtonScript compiler.  Notes for editing
`app.ns`: numbers outside functions are decimal (no `0x`, no sums);
`\u000D` is a line break in a string; a declared child view (a
`stepAllocateContext` pair) needs `preallocatedContext` naming its slot,
as the Newton Toolkit writes it; and a child made without `vVisible` is
never made at all, so the three pages are made visible and two hidden.

## Installing it

- newton-re: `newton --package HWCollect.pkg`, or the package file opened
  as any other (`docs/packages/README.md`).
- Einstein or a MessagePad: as any package - Newton Connection, NCX, or
  `tools/dock/dock.py --package HWCollect.pkg --connect HOST:3679`.

## Tests

- ctest `host.NewtonHWCollect` (`src/host/demo/hwcollect.ns`, after
  `host.NewtonHWCollect.pkg` builds the package with this build's
  newtonscript; run by `demo_check.py`): installed, opened from the Extras
  drawer, agreed to, the "i" button's About opened and closed, "Start
  writing" refused until "print" is picked, "to to"
  and a dot written at a real pen's pace (`PacePen`), Next - one sample in the soup and its log line; the Action
  button's picker offering Beam and Mail; the mail's text printed, which
  `demo_check.py` reads back with `fromlog.py` and finds the same sample as
  the log line, with its times and device, every stroke's own times in order (the NewtonScript
  encoder and the Python reader agree), the sample then marked sent; a
  beamed item put away twice, its sample added once; Copy to Notepad picked
  from the Action button, the note's text printed and found to hold the
  beamed sample, and the note shown in the Notepad; "Writing choices…"
  while writing, "cursive" picked: the ink not kept gone, the next sample
  cursive and the earlier ones print; the application opened again: the
  style asked for again, the hand and pen remembered.
- ctest `host.NewtonHWCollect.dock` (`src/host/demo/hwcollect-dock.ns`):
  `dock.py --soup` copies the soup off the store the demo left, and
  `tools.HWCollectFromSoup` reads its two samples back with `fromlog.py`.
- ctest `tools.HWCollectFromLog` (`test_fromlog.py`): `fromlog.py` on
  made-up log lines and mails (big differences, a quoted-printable .eml).
