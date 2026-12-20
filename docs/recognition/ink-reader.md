# Our own handwriting reader

The project's own reader of handwritten words (`recognition/InkReader.h`),
meant in time to read the Newton's writing as well as Rosetta does or better.
For now it only **watches**: each word Rosetta reads is read again by ours,
and both readings are logged, so the two can be compared over real writing.
What appears on the screen is Rosetta's.

## How it reads

A small network - three bidirectional LSTM layers, then a linear layer to the
letters and a blank - reads a word's strokes as a run of short pen moves, and
gives at each move how likely each letter is to have just been written.  The
word is then the likeliest spelling that follows the letters and a list of
words together (a beam search over the list held as a tree of its letters).
What is in no list costs it: a letter of an unlisted word 4 (a natural
logarithm), a figure or a mark of something with no letter at all - a
number, "?" alone, "3," - only 1, so that it can read numbers and lone
marks without making words of them (found on the Move, 2026-12-17: at 4
"1, 2, 3, 4, 5" came out as letters; 0.5 begins to read "do" as "/O").
It never cuts the ink into letters, which is what makes it good at joined
writing, where Rosetta is weak.  `InkReader.cpp` has no Newton headers and
touches no object heap, so it can run on a thread of its own.

## Its files (not in the repository)

- `model.bin`: the network, written from a trained PyTorch model by
  `tools/recognition/inkreader_model.py` (its header gives the format).  The
  network so far was trained on the BRUSH set of handwriting, which is for
  non-commercial use only, so no trained network goes into the repository.
- `words.tsv`: the words it may read, a `word<TAB>bonus` line each, the bonus
  the natural logarithm of a frequent word's advantage (`word` alone has
  none), and at the end `<TAB>count`, how many words there are.
  `tools/recognition/inkreader_words.py` writes it from such lines.  The
  words in use were put together outside the repository from the Newton's own
  word lists (`romsrc/lexicons`).  NOT YET: a tool in this repository that
  does that.

A damaged file is refused whole and the reader stays off, with a line on the
standard error naming the file: a network of the wrong length or with a
number that is none, a word list cut short or with a line that is something
else (one partly right would only read worse, and nobody would know why).
(Not found: a number in the network changed to another number.)
A word list from before 2026-12-19 has no count: give it to the tool.

newton looks for them in the folder `NEWTON_INKREADER` names, else in
`inkreader/` beside the newton program.  Without them there is no reader.

## In newton (`host/HostInkReader.cpp`)

It is the host's word reader (`recognition/WordReader.h`) where the host has
no other (the Boox has its own, which goes first), so its checkbox, "Log our
own reader's words", is the one under the letter set in the Handwriting
Recognition slip, off until ticked, and like the Boox's it works with
"Printing".  It is a reader that only watches (`SWordReader::fLog`):
Rosetta's reading is handed on as it is, the writer is never kept waiting,
and ours reads on a thread of its own at a lower priority (on Linux) - on
the reMarkable Move about 66 ms a word, on the second core.  If it falls 8
words behind it drops the oldest.  Each word gives a line on the standard
error (newton.log on the reMarkable), whatever "Log handwriting" says:

    reader: 4617514 ms: Ours read 3 strokes as "to" "To" "Ho" "ta" "lo"; Rosetta "to": logged, 11 ms (asked 11 ms before)

A password is not logged: nothing written in a view with a `passwordLine`
slot, its own or that of a view it is in (as the mail account's lines have),
nor anything while the caret is in one (`IsPasswordView`,
`recognition/Areas.cpp`), nor anything at all while a form with a password is
open (`docs/host-settings.md`, "Passwords").

With "Log handwriting" on, Rosetta's own lines and the word chooser's are
beside it, by the same clock.

The reader's mutex and condition variable are never destroyed: the thread
still waits on them when newton exits, and glibc's `pthread_cond_destroy`
waits for its waiters, so a static one hung newton at exit.

## Tools and tests

- `readink model.bin words.tsv file.strokes...` (`recognition/tools/readink.cpp`):
  each file's reading and how long it took, with the median at the end;
  `-` for the words reads letter by letter; `--chances` prints the letters'
  chances.  A `.strokes` file has a line for each point, `x y ms flag`, flag
  0 the pen down.
- ctest `recognition.InkReader`: a tiny network made in the test, which reads
  an "o" for each stroke: what it reads and scores, odd ink (none, a point
  that is no number, too much) and damaged files of both kinds.
- ctest `host.NewtonInkReader` (`src/host/demo/inkreader.ns`), with that tiny
  network: "to" written with the reader on, both readings logged; "not"
  written in a password line, not logged.  `host.NewtonInkReader.real` is the
  same with the real one, registered only when the CMake cache's
  `NEWTON_INKREADER_FILES` names a folder with the two files.

## How it compares so far

On 154 of the owner's words written on the Boox, with the word list: ours
135, Rosetta 128 (MyScript, the Boox's engine, 140).  On a short session on
the Move (2026-12-17): where both had the same word, ours was right and
Rosetta wrong 4 times (for, country, today, to), the other way round twice
(and, hill).
