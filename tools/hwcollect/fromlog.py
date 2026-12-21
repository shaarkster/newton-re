#!/usr/bin/env python3
"""The collection package's samples out of a newton-re log or a mail (tools/hwcollect/README.md).

Purpose
    On a newton-re build (the desktop, the reMarkable, the Boox, ...) the
    package prints each sample it keeps as one line of the log:
        "hwcollect: sample|WRITER|N|HAND|STYLE|INPUT|LICENCE|PROMPT|TIMES|x,y x,y ...;x,y ..."
    (Print's quotes around it; TIMES each stroke's "down,up", or "-"; the
    points in eighths of a pixel, the strokes separated by ";"; before
    2026-12-19 there were no TIMES).  On any Newton the samples can be mailed
    from the Action button, or copied into the Notepad and exported from
    there, as text (app.ns's hcFormat says how it is written: "hwcollect-mail
    3", then "@", "t", "m", "d", "b", "p", "s" and "+" lines; version 2 had
    no "p", version 1 no "m", "d" or "b" either).  This
    turns either into JSON, one sample a line, which training scripts read.
    The soup itself, copied off a Newton by tools/dock/dock.py --soup
    HWCollect:newtonre -o FILE (an NSOF array of the entries; each
    stroke a 'stroke binary, four bytes a point, v then h, eighths of a
    pixel), is read as well.
Inputs
    One or more logs (newton.log, the output of a run), mails (the
    message's text, or a whole .eml/mbox file: its text parts are read)
    or soups (dock.py --soup's file).
Output
    JSON lines on stdout or -o: {"writer", "n", "hand", "style", "input",
    "licence", "text", "strokes": [[[x, y], ...], ...] (eighths of a pixel),
    "source": the log's file name}, and "strokeTimes": [[down, up] or null,
    ...], one a stroke, in ticks (a sixtieth of a second) after startTime,
    when the sample has them; from a mail, a note or a soup also
    "made" (minutes), "startTime", "endTime" (ticks), "device" {manufacturer,
    machineType, ROMversion, ROMstage, screenWidth, screenHeight,
    screenResolutionX, screenResolutionY, newtonre} and "bounds" (each
    word's [left, top, right, bottom]).  A sample written twice (the same
    writer and number in two logs) is kept once.
Invocation
    python3 tools/hwcollect/fromlog.py newton.log|mail.eml [more ...] [-o samples.jsonl]
"""
import argparse, json, os, re, struct, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "dock"))
import nsof  # noqa: E402
from nsof import Symbol  # noqa: E402

LINE = re.compile(r'"?hwcollect: sample\|([^"\n]*)"?')
MORE = re.compile(r'^[-0-9,;| ]*"?$')		# (the rest of a sample's times and points)


def joined(text):
    """The log with each sample's line whole again: a long line reaches the
    log in pieces of about 4 KB, other threads' lines (the window's "[rm]",
    Qt's warnings) between them, so a sample's line not yet closed by its
    quote takes the next lines that hold nothing but points, until its
    closing quote, the next sample or newton's next start."""
    out = []
    open_sample = None
    # (another thread's line can even start where a piece ends, with no line
    # break between: it is put on a line of its own)
    text = re.sub(r"(?<=[0-9, ;])(\[(?:rm|host)\] )", "\n\\1", text)
    for line in text.splitlines():
        if open_sample is not None:
            if MORE.match(line) and line.strip():
                open_sample += line
                if line.endswith('"'):
                    out.append(open_sample)
                    open_sample = None
                continue
            if not ("hwcollect: sample|" in line or line.startswith("--- ")):
                continue				# (another thread's line, in between: the
                                        # window's "[rm]", the reader's, even Qt's
                                        # own warnings; the rest can come ~1000
                                        # lines later)
            out.append(open_sample)		# (cut short by a new sample or a restart:
            open_sample = None			# kept as far as it got)
        if "hwcollect: sample|" in line and line.startswith('"') and not line.endswith('"'):
            open_sample = line
        else:
            out.append(line)
    if open_sample is not None:
        out.append(open_sample)
    return "\n".join(out)


def samples(text):
    for m in LINE.finditer(joined(text)):
        f = m.group(1).split("|")
        if len(f) not in (8, 9):
            continue
        writer, n, hand, style, kind, licence, prompt = f[:7]
        ink = f[-1]
        strokes = []
        for s in ink.split(";"):
            pts = [[int(v) for v in p.split(",")] for p in s.split() if "," in p]
            if pts:
                strokes.append(pts)
        s = {"writer": writer, "n": int(n), "hand": hand, "style": style, "input": kind,
             "licence": licence, "text": prompt, "strokes": strokes}
        if len(f) == 9:
            s["strokeTimes"] = _times(f[7])
        yield s


def _times(text):
    """Each stroke's "down,up" (ticks after the ink's start), or None for "-"."""
    return [[int(v) for v in t.split(",")] if "," in t else None for t in text.split()]


DEVICE = ("manufacturer", "machineType", "ROMversion", "ROMstage", "screenWidth", "screenHeight",
          "screenResolutionX", "screenResolutionY", "newtonre")


def _value(t):
    """A field of the mail's "m", "d" or "b" lines: a number, nothing (None) or the text."""
    if t == "":
        return None
    try:
        return int(t)
    except ValueError:
        try:
            return float(t)
        except ValueError:
            return t


def _number(t):
    return int(t) if t.lstrip("-").isdigit() else t


def _deltas(text):
    """The differences a stroke line holds (app.ns's Encode, reversed)."""
    out, i = [], 0
    while i < len(text):
        c = ord(text[i])
        if c == 33:
            z = (ord(text[i + 1]) - 63) * 64 + ord(text[i + 2]) - 63
            i += 3
        elif c == 34:
            z = ((ord(text[i + 1]) - 63) * 64 + ord(text[i + 2]) - 63) * 64 + ord(text[i + 3]) - 63
            i += 4
        else:
            z = c - 63
            i += 1
        out.append(z // 2 if z % 2 == 0 else -(z + 1) // 2)
    return out


def mail_texts(raw):
    """The text of a mail, or of each message of an mbox; anything else as it is."""
    head = raw[:2000]
    if not re.search(r"^(From |Received:|Return-Path:|Content-Type:|MIME-Version:|Subject:)", head, re.M):
        return [raw]
    import email, email.policy
    messages = re.split(r"\n(?=From \S+ )", raw) if raw.startswith("From ") else [raw]
    texts = []
    for m in messages:
        msg = email.message_from_string(m, policy=email.policy.default)
        for part in msg.walk():
            if part.get_content_type() == "text/plain":
                try:
                    texts.append(part.get_content())
                except Exception:
                    pass
    return texts or [raw]


def mail_samples(text):
    """The samples of the mail format: "@", "t", "s", "+" lines after a
    "hwcollect-mail N" line (Print's quotes around a line, in a log, and a
    mail reader's "> ", are let be)."""
    sample, stroke, inside = None, None, False
    for line in text.replace("\r\n", "\n").replace("\r", "\n").split("\n"):
        line = line.strip().strip('"')
        while line.startswith(">"):
            line = line[1:].lstrip()
        if re.match(r"hwcollect-mail [123]\b", line):
            inside = True
            continue
        if not inside:
            continue
        if line == "end":
            if sample:
                yield sample
            sample, stroke, inside = None, None, False
        elif line.startswith("@ "):
            if sample:
                yield sample
            f = line[2:].split("|")
            if len(f) != 6:
                sample, stroke = None, None
                continue
            sample = {"writer": f[0], "n": _number(f[1]), "hand": f[2], "style": f[3], "input": f[4],
                      "licence": f[5], "text": "", "strokes": []}
            stroke = None
        elif sample is None:
            continue
        elif line.startswith("t "):
            sample["text"] = line[2:]
        elif line.startswith("m ") or line == "m":
            f = (line[2:].split(" ") + ["", "", ""])[:3]
            sample["made"], sample["startTime"], sample["endTime"] = (_value(v) for v in f)
        elif line.startswith("d "):
            sample["device"] = dict(zip(DEVICE, (_value(v) for v in line[2:].split("|"))))
        elif line.startswith("b ") or line == "b":
            sample.setdefault("bounds", []).extend(
                [_value(v) for v in r.split(",")] for r in line[2:].split() if r.count(",") == 3)
        elif line.startswith("p ") or line == "p":
            sample.setdefault("strokeTimes", []).extend(_times(line[2:]))
        elif line.startswith("s "):
            first, _, rest = line[2:].partition(" ")
            x, y = (int(v) for v in first.split(","))
            stroke = [[x, y]]
            sample["strokes"].append(stroke)
            if rest:
                d = _deltas(rest)
                for k in range(0, len(d) - 1, 2):
                    x, y = x + d[k], y + d[k + 1]
                    stroke.append([x, y])
        elif line.startswith("+ ") and stroke:
            x, y = stroke[-1]
            d = _deltas(line[2:])
            for k in range(0, len(d) - 1, 2):
                x, y = x + d[k], y + d[k + 1]
                stroke.append([x, y])


def soup_samples(entries):
    """The samples among a soup's entries (dock.py --soup's file, decoded)."""
    def get(e, k):
        return e.get(Symbol(k))
    for e in entries:
        if not isinstance(e, dict) or get(e, "kind") != Symbol("sample"):
            continue
        strokes = []
        for b in get(e, "strokes") or []:
            data = b.data if hasattr(b, "data") else bytes(b)
            pts = [[h, v] for v, h in struct.iter_unpack(">hh", data[:len(data) // 4 * 4])]
            if pts:
                strokes.append(pts)
        n = get(e, "n")
        s = {"writer": get(e, "writer"), "n": n if n is not None else get(e, "made"),
             "hand": get(e, "hand"), "style": get(e, "style"), "input": get(e, "input"),
             "licence": get(e, "licence"), "text": get(e, "prompt"), "strokes": strokes,
             "made": get(e, "made"), "startTime": get(e, "startTime"), "endTime": get(e, "endTime")}
        if isinstance(get(e, "strokeTimes"), list):
            s["strokeTimes"] = get(e, "strokeTimes")
        d = get(e, "device")
        if isinstance(d, dict):
            s["device"] = {k: (1 if d.get(Symbol(k)) is True else d.get(Symbol(k))) for k in DEVICE}
        b = get(e, "bounds")
        if isinstance(b, list):
            s["bounds"] = [[r.get(Symbol(k)) for k in ("left", "top", "right", "bottom")]
                           for r in b if isinstance(r, dict)]
        yield s


def all_samples(raw):
    for s in samples(raw):
        yield s
    for text in mail_texts(raw):
        for s in mail_samples(text):
            yield s


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[1])
    ap.add_argument("logs", nargs="+")
    ap.add_argument("-o", "--output")
    a = ap.parse_args(argv)
    seen = set()
    out = open(a.output, "w", encoding="utf-8") if a.output else sys.stdout
    count = 0
    for path in a.logs:
        with open(path, "rb") as f:
            data = f.read()
        found = soup_samples(nsof.decode(data)) if data[:1] == b"\x02" else all_samples(data.decode("utf-8", "replace"))
        for s in found:
            key = (s["writer"], s["n"], s["text"])
            if key in seen:
                continue
            seen.add(key)
            s["source"] = os.path.basename(path)
            out.write(json.dumps(s) + "\n")
            count += 1
    out.flush()
    print("fromlog.py: %d samples" % count, file=sys.stderr)
    return 0 if count else 1


if __name__ == "__main__":
    sys.exit(main())
