# Ink reader user guide

How to use the ink reader in newton, newton-re's program.  What it is:
[About the ink reader](ink-reader-about.md).  (The Ink Reader *package*, for Einstein, is another
thing and has a guide of its own: do not install it in newton.)

## Is it there?

Most copies of newton are built without it.  Open **Extras**, then **Prefs**, and
look for **Handwriting Readers** in the list.

<img src="../images/handwriting-readers-prefs.png" width="244" alt="The Preferences list, with Developer and Handwriting Readers in it">

If that is not there, or the choices of its "Words read by" do not name the ink reader,
this copy of newton does not have it.  [The ink reader in
newton](ink-reader.md#building-newton-with-it) says how to build one that has.

## Switch it on

1. In Prefs, open **Handwriting Readers**.
2. Tap **Words read by** and choose **Rosetta + Ink**.
3. Close the page and write.

<img src="../images/handwriting-readers.png" width="244" alt="The Handwriting Readers page, with Words read by set to Rosetta + Ink">

It takes effect at once and is kept when newton is started again.  To go back to
the Newton as Apple made it, choose **Rosetta**.

It works with printed writing: in Prefs, **Handwriting Recognition**, keep
**Printing** chosen, for joined-up writing too.  With Cursive or Unistroke
chosen these settings do nothing.

## The settings

The circled **?** at the end of each line says what it does.

| Setting | What it does |
|---|---|
| **Words read by** | Chooses who reads the handwriting. *Rosetta*: only Apple's reader is used. *Rosetta + Ink*: both readers read each word, and the likelier answer is written. *Ink Reader*: the ink reader's answer is written, and Rosetta's are kept as other guesses. *MyScript*: the reader built into Boox tablets is used. This choice appears only on a Boox |
| **Compare the readers** | For testing: every reader reads every word, and the answers are logged. Leave it off for everyday writing. It is off again when newton is next started |
| **Suggest for the word before** (experimental) | Puts a dotted underline under a word that the next one makes doubtful. Nothing is changed until a suggestion is picked |
| **Underline words it is unsure of** | Under **Unsure Words (experimental)**. Works with *Rosetta + Ink* only, and is gray without it. A dotted line appears under a word that may be read wrong; a double tap on it shows the other guesses. Most wrong words get one, and some right words do too. The line stays until you pick a word there, even the same one, or change the word. Starting a new note or opening the overview takes the lines away |
| **Keep examples of my handwriting** | Under **Unsure Words (experimental)**. Works with *Rosetta + Ink* only. Keeps the underlined words and a few others on this device: the ink, what the readers guessed and the word on the page, at most 2,000. With the underline off, it keeps only a few. Nothing is sent anywhere |
| **Read words left as ink** (experimental) | Lets the ink reader try a word Rosetta gave up on and left as a drawing |
| **Learn my handwriting** (experimental) | The ink reader learns from words as they are left or corrected. It takes some hundred words to show. Correct wrong words when you can, because it learns from the words you leave as well |
| **Forget my handwriting** | Removes what was learned, and the examples kept |
| **Use my letters to help check words** (experimental) | Works with *Rosetta + Ink* only, and is gray without it. When the readers' guesses are close, such as "son" and "sun", each is drawn in the writer's own letters and compared with the ink. It may not help with joined-up writing |
| **My Letters...** | Opens the page where those letters are written |

All the boxes are off until ticked.

## My Letters

Ticking "Use my letters to help check words" for the first time opens this page.  Write each
letter and number twice, the way you usually do.  Each is saved as it is written, so
the page can be closed and finished later; the letters written so far are already used.

- The small **X** in a box empties that box, to write it again.
- **Forget my letters...** erases them all, and turns the setting off.
- Turning the setting off keeps the letters.

## When a word is wrong

Double-tap it.  The other guesses are listed, both readers' among them: tap the
right one.  With "Learn my handwriting" on, a word put right teaches the reader too.

## Things to know

- **Text may be slow to appear on a reMarkable Paper Pro Move.**  The word is read about
  a second after it is finished, but with "Fast screen" on it is shown only when the pen has rested for
  half a second.  A short pause brings it up.
- **Unusual names and words are harder**, because they are not on its word list.
- **A name that is also a word** (Mark, May) may lose its capital inside a sentence. Paris and acronyms keep theirs.
- **Years and prices** ("1980s", "$12.50") are read much better than by Rosetta, but
  not always right.
- **Privacy**: the ink reader works without an internet connection and never sends
  data outside the Newton.  Learning keeps numbers, not the ink or the words.  My Letters keeps
  the letters as they were written, in a file of their own on this machine.  Passwords are never shown to the ink reader.  "Log handwriting", on the
  Developer page, does write down what is read: leave it off unless a log is wanted.
