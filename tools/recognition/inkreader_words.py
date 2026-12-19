#!/usr/bin/env python3
"""Write the word list recognition/InkReader.cpp reads (words.tsv).

Purpose: the ink reader refuses a list that is damaged or cut short, which it
knows by the count in the last line; this checks a list of words, leaves out
what need not be said, and writes that line.

Input: a file with a "word<TAB>bonus" line for each word, the bonus the
natural logarithm of a frequent word's advantage; "word" alone has none.  A
list this wrote may be given again.
Output: "word<TAB>bonus" lines, "word" alone where the bonus is 0, in order,
and at the end "<TAB>count", the number of words.

Invocation:
    python3 tools/recognition/inkreader_words.py <words> -o words.tsv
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


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('words')
    ap.add_argument('-o', '--output', required=True)
    a = ap.parse_args()
    words = words_of(Path(a.words).read_text(encoding='ascii'))
    if not words:
        sys.exit('no words')
    out = ''.join(word + ('\t%g' % bonus if bonus else '') + '\n' for word, bonus in sorted(words.items()))
    Path(a.output).write_bytes((out + '\t%d\n' % len(words)).encode('ascii'))
    print('%d words, %d bytes' % (len(words), Path(a.output).stat().st_size))


if __name__ == '__main__':
    main()
