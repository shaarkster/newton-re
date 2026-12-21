#!/usr/bin/env python3
"""Write the word list recognition/InkReader.cpp reads (words.tsv).

Purpose: the ink reader refuses a list that is damaged or cut short, which it
knows by the count in the last line; this checks a list of words, leaves out
what need not be said, and writes that line.

Input: a file with a "word<TAB>bonus" line for each word, the bonus the
natural logarithm of a frequent word's advantage; "word" alone has none.  A
list this wrote may be given again.
Or (--lexicons) the Newton's own word lists, romsrc/lexicons/*.words: every
word of them but the six lists that are no words (single letters, symbols,
prefixes, suffixes, the empty list), in small letters, leaving out what the
reader's alphabet cannot spell (the accented words of other languages'
lists); a word on the Newton's list of frequent words
(gEnum81sh_common_freq_fwd, a class of 1-3 each) gets a bonus of its class x
--frequent (1.5).  This is the list in use since 2026-12-15 (73,831 words).
Output: "word<TAB>bonus" lines, "word" alone where the bonus is 0, in order,
and at the end "<TAB>count", the number of words.

Invocation:
    python3 tools/recognition/inkreader_words.py <words> -o words.tsv
    python3 tools/recognition/inkreader_words.py --lexicons romsrc/lexicons -o words.tsv
"""
import argparse, math, sys
from pathlib import Path

LONGEST = 67        # kInkReaderMaxLength - 5
MOST_BONUS = 100    # kMostBonus


def words_of(text):
    words = {}
    for number, line in enumerate(text.splitlines(), 1):
        word, _, bonus = line.partition('\t')
        if not word:
            continue                        # the count of a list this wrote
        value = float(bonus) if bonus else 0.0
        if (len(word) > LONGEST or word != word.lower() or not all(' ' <= c <= '~' for c in word)
                or not math.isfinite(value) or abs(value) > MOST_BONUS):
            sys.exit('line %d is no word in small letters with a bonus: %r' % (number, line))
        if words.get(word, value) != value:
            sys.exit('line %d: %r again, with another bonus' % (number, word))
        words[word] = value
    return words


# the lexicons that are no words to read
NOT_WORDS = {'gEnum80Empty', 'gEnum80Letters', 'gSymb80Symbols', 'gSymb80SwedishSymbols',
             'gEnum80prefixes', 'gEnum80suffixes'}


def lexicon_words(folder, frequent):
    """The Newton's word lists as "word<TAB>bonus" lines ==> (text, how many left out)"""
    folder = Path(folder)
    if not (folder / 'gEnum81sh_common_freq_fwd.words').is_file():
        sys.exit('%s: not the Newton\'s word lists (no gEnum81sh_common_freq_fwd.words)' % folder)
    words, left = set(), 0
    for f in sorted(folder.glob('*.words')):
        if f.stem in NOT_WORDS:
            continue
        for line in f.read_text(encoding='utf-8').splitlines():
            # the file's header: comments, "type 0x..", "$US"
            if not line or line.startswith(('#', 'type ', '$')):
                continue
            word = line.split('\t')[0].lower()
            if len(word) > LONGEST or not all(' ' <= c <= '~' for c in word):
                left += 1
                continue
            words.add(word)
    classes = {}
    for line in (folder / 'gEnum81sh_common_freq_fwd.words').read_text(encoding='utf-8').splitlines():
        f = line.split('\t')
        if len(f) == 2 and not line.startswith('#'):
            classes[f[0].lower()] = max(classes.get(f[0].lower(), 0), int(f[1]))
    return ''.join('%s\t%g\n' % (w, frequent * classes.get(w, 0)) for w in sorted(words)), left


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('words', nargs='?')
    ap.add_argument('--lexicons', help="the Newton's word lists (romsrc/lexicons) instead of a file")
    ap.add_argument('--frequent', type=float, default=1.5, help='bonus a frequency class (--lexicons)')
    ap.add_argument('-o', '--output', required=True)
    a = ap.parse_args()
    if (a.words is None) == (a.lexicons is None):
        sys.exit('give a file of words or --lexicons, not both')
    if a.lexicons:
        text, left = lexicon_words(a.lexicons, a.frequent)
        print('%d words of the lexicons left out: not in the reader\'s alphabet' % left)
    else:
        text = Path(a.words).read_text(encoding='ascii')
    words = words_of(text)
    if not words:
        sys.exit('no words')
    out = ''.join(word + ('\t%g' % bonus if bonus else '') + '\n' for word, bonus in sorted(words.items()))
    Path(a.output).write_bytes((out + '\t%d\n' % len(words)).encode('ascii'))
    print('%d words, %d bytes' % (len(words), Path(a.output).stat().st_size))


if __name__ == '__main__':
    main()
