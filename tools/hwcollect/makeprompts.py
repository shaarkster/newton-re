#!/usr/bin/env python3
"""Make the collection package's prompt list (tools/hwcollect/README.md).

Purpose
    prompts.txt, the sentences and words the package asks writers to copy
    out, from four sources, each prompt short enough for a MessagePad's
    screen:
    - own-sentences.txt: written for the package (all of them);
    - short sentences of public-domain books (Project Gutenberg plain-text
      files given with --book): five to twelve words, plain letters, digits
      and . , ; : ' ! ? - only, no dialect spellings (a word cut with an
      apostrophe at its start or end), none sharing four words in a row with
      a --leave-out text (the recognizer's test passages);
    - groups of words from the Newton's own word lists (romsrc/lexicons/):
      three of its most common words, three first names, three cities;
    - Newton-style notes made here: times, dates, phone numbers, prices,
      addresses, money and to-do items, with random numbers.
    The order is shuffled (the package then walks it from a place and with a
    step of each writer's own).  The same arguments give the same list.
Inputs
    own-sentences.txt; the books' files; romsrc/lexicons/; --leave-out texts.
Output
    prompts.txt (-o), a prompt to a line under a header naming this script
    and its arguments; build.py reads it.
Invocation
    python3 tools/hwcollect/makeprompts.py --book pg21.txt --book pg74.txt ... \\
        --leave-out handwriting-passage.txt [--per-book 220] [--seed 1] [-o tools/hwcollect/prompts.txt]
    The list in the repo was made from Project Gutenberg's plain-text eBooks
    16, 21, 55, 74, 120, 1342, 1661 and 2591 (https://www.gutenberg.org/cache/
    epub/N/pgN.txt, fetched 2026-12-18) and the passage of
    newton-re_data/handwriting-passage.txt left out; Alice (11), whose text
    the passage is, and Huckleberry Finn (76, dialect) were not used.
"""
import argparse, os, random, re, sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
ALLOWED = re.compile(r"^[A-Za-z0-9 .,;:'!?\-]+$")


def words_of(path):
    out = []
    for line in open(path, encoding="utf-8"):
        if line.startswith("#") or line.startswith("type ") or not line.strip():
            continue
        out.append(line.rstrip("\n").split("\t")[0])
    return out


def tokens(text):
    return re.findall(r"[a-z]+", text.lower())


def book_sentences(path, leave, per_book, rng):
    text = open(path, encoding="utf-8-sig", errors="replace").read()
    a = re.search(r"\*\*\* ?START OF.*?\*\*\*", text)
    b = re.search(r"\*\*\* ?END OF", text)
    text = text[a.end() if a else 0:b.start() if b else len(text)]
    text = (text.replace("\r", "").replace("\u2019", "'").replace("\u2018", "'")
            .replace("\u201c", "").replace("\u201d", "").replace('"', "").replace("_", "")
            .replace("\u2014", " - ").replace("--", " - "))
    text = re.sub(r"\s+", " ", text)
    found = []
    for s in re.split(r"(?<=[.!?])\s+", text):
        s = s.strip()
        n = len(s.split())
        if not (5 <= n <= 12) or len(s) > 64 or not s[0].isupper() or not ALLOWED.match(s):
            continue
        if not s.endswith((".", "!", "?")) or re.search(r"\b[A-Z]{2,}\b", s):
            continue
        if re.search(r"(^|\s)'|'(\s|[.,;:!?]|$)|\bain't\b", s):
            continue				# (dialect: 'em, goin', ...)
        tk = tokens(s)
        if any(tuple(tk[i:i + 4]) in leave for i in range(len(tk) - 3)):
            continue
        found.append(s)
    found = sorted(set(found))
    rng.shuffle(found)
    return found[:per_book]


def word_groups(rng):
    lex = os.path.join(ROOT, "romsrc", "lexicons")
    common = [w for w in words_of(os.path.join(lex, "gEnum81sh_common_freq_fwd.words")) if w.isalpha()]
    first = [w for w in words_of(os.path.join(lex, "gEnum80sh_first.words")) if w.isalpha()]
    city = [w for w in words_of(os.path.join(lex, "gEnum80sh_city.words")) if ALLOWED.match(w)]
    out = []
    rng.shuffle(common)						# (every common word once, in threes)
    out += [" ".join(common[i:i + 3]) for i in range(0, len(common) - 2, 3)]
    out += [", ".join(rng.sample(first, 3)) for _ in range(150)]
    out += [", ".join(rng.sample(city, 3)) for _ in range(150)]
    return out


def notes(rng, count):
    months = ["January", "February", "March", "April", "May", "June", "July", "August",
              "September", "October", "November", "December"]
    days = ["Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday", "Sunday"]
    streets = ["Elm", "Oak", "Maple", "Main", "Pine", "Cedar", "Park", "Hill", "Lake", "River", "Mill", "Bay"]
    kinds = ["Street", "Road", "Avenue", "Lane", "Drive", "Court"]
    things = ["milk", "bread", "stamps", "batteries", "coffee", "rice", "apples", "soap", "tape", "envelopes",
              "lemons", "flour", "candles", "string", "yogurt", "jam", "oats", "pens", "glue", "tea"]
    jobs = ["Call", "Email", "Visit", "Pay", "Phone", "Text", "Meet", "Thank", "Remind", "Ask"]
    out = []
    for _ in range(count):
        k = rng.randrange(8)
        h, m = rng.randint(1, 12), rng.choice([0, 5, 10, 15, 20, 30, 40, 45, 50])
        if k == 0:
            out.append("%s %d at %d:%02d %s" % (rng.choice(days), rng.randint(1, 28), h, m, rng.choice(["am", "pm"])))
        elif k == 1:
            out.append("%s %d, %d" % (rng.choice(months), rng.randint(1, 28), rng.randint(1990, 2030)))
        elif k == 2:
            out.append("Phone: (%d) %d-%04d" % (rng.randint(200, 989), rng.randint(200, 989), rng.randint(0, 9999)))
        elif k == 3:
            out.append("%d %s %s, Apt %d" % (rng.randint(1, 999), rng.choice(streets), rng.choice(kinds), rng.randint(1, 40)))
        elif k == 4:
            out.append("Total: $%d.%02d (%d items)" % (rng.randint(1, 250), rng.randint(0, 99), rng.randint(2, 30)))
        elif k == 5:
            out.append("Buy %s, %s and %d %s." % tuple(rng.sample(things, 2) + [rng.randint(2, 12), rng.choice(things)]))
        elif k == 6:
            out.append("%s %s by %d:%02d." % (rng.choice(jobs), rng.choice(["Sam", "Ana", "Dr. Lee", "the bank", "Mom", "Raj", "Kim"]), h, m))
        else:
            out.append("%d/%d/%02d - %d%% done, %d left" % (rng.randint(1, 12), rng.randint(1, 28), rng.randint(0, 99),
                                                       rng.randint(5, 95), rng.randint(1, 20)))
    return out


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[1])
    ap.add_argument("--book", action="append", default=[])
    ap.add_argument("--leave-out", action="append", default=[])
    ap.add_argument("--per-book", type=int, default=220)
    ap.add_argument("--notes", type=int, default=400)
    ap.add_argument("--seed", type=int, default=1)
    ap.add_argument("-o", "--output", default=os.path.join(HERE, "prompts.txt"))
    a = ap.parse_args(argv)
    rng = random.Random(a.seed)
    leave = set()
    for t in a.leave_out:
        tk = tokens(open(t, encoding="utf-8", errors="replace").read())
        leave |= {tuple(tk[i:i + 4]) for i in range(len(tk) - 3)}
    own = words_of(os.path.join(HERE, "own-sentences.txt"))
    books = []
    for b in sorted(a.book):
        books += book_sentences(b, leave, a.per_book, rng)
    groups = word_groups(rng)
    made = notes(rng, a.notes)
    allp = []
    seen = set()
    for p in own + books + groups + made:
        if "|" in p or p.lower() in seen:
            continue
        seen.add(p.lower())
        allp.append(p)
    rng.shuffle(allp)
    with open(a.output, "w", encoding="utf-8", newline="\n") as f:
        f.write("# The collection package's prompts, a line each (CC BY 4.0 with the writing;\n"
                "# the book sentences are public domain).  Made by tools/hwcollect/makeprompts.py\n"
                "# --seed %d --per-book %d --notes %d, books: %s; regenerate, don't edit.\n"
                "# %d own sentences, %d from the books, %d word groups from the Newton's word\n"
                "# lists, %d made notes.\n"
                % (a.seed, a.per_book, a.notes, " ".join(os.path.basename(b) for b in sorted(a.book)),
                   len(own), len(books), len(groups), len(made)))
        f.write("\n".join(allp) + "\n")
    print("makeprompts.py: %d prompts (%d own, %d from books, %d word groups, %d notes) -> %s"
          % (len(allp), len(own), len(books), len(groups), len(made), a.output))
    return 0


if __name__ == "__main__":
    sys.exit(main())
