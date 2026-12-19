#!/usr/bin/env python3
"""Run the collection package's demo and check its mail text (tools/hwcollect/README.md).

Purpose
    ctest host.NewtonHWCollect: runs the newton command given after "--"
    (demo/hwcollect.ns), passes its output on, then reads that output with
    fromlog.py: the sample's log line ("hwcollect: sample|...") and the
    mail text the demo printed (the routing format's TextScript) must
    give the same sample - the NewtonScript encoder and fromlog.py's
    reader agree - and the mail's sample has its times, device (a
    newton-re build) and word bounds.
Inputs
    The newton command line.
Output
    newton's output, then "hwcollect: the mail matches the log" and
    "hwcollect: the note matches the log" (Copy to Notepad's note holds the
    beamed copy), or "... FAILED ..."; newton's exit status.
Invocation
    python3 tools/hwcollect/demo_check.py -- build/host/host/newton --display 320x480 ... --script src/host/demo/hwcollect.ns
"""
import os, subprocess, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import fromlog


def main(argv):
    if "--" not in argv:
        sys.exit("demo_check.py: give the newton command after --")
    cmd = argv[argv.index("--") + 1:]
    r = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    out = r.stdout.decode("utf-8", "replace")
    sys.stdout.write(out)
    logged = list(fromlog.samples(out))
    mailed = [s for t in fromlog.mail_texts(out) for s in fromlog.mail_samples(t)]
    # the mail's sample (n 0, the one written) and the note's (n 99, the
    # beamed copy of it, put away)
    mail = [m for m in mailed if logged and m.get("n") == logged[0]["n"]]
    note = [m for m in mailed if m.get("n") == 99]
    same = (len(logged) == 1 and len(mail) == 1
            and all(mail[0].get(k) == v for k, v in logged[0].items()))
    extra = same and isinstance(mail[0].get("device"), dict) and mail[0]["device"].get("newtonre") == 1 \
        and mail[0].get("bounds") and all(isinstance(mail[0].get(k), int) for k in ("made", "startTime", "endTime"))
    if same and extra:
        print("hwcollect: the mail matches the log")
    else:
        print("hwcollect: the mail check FAILED: %d logged, %d mailed%s" % (
            len(logged), len(mailed), ", they differ" if not same and logged and mailed
            else ", the time, device or bounds missing" if logged and mailed else ""))
    if same and len(note) == 1 and note[0]["strokes"] == logged[0]["strokes"] \
            and note[0].get("device") == mail[0].get("device") and note[0].get("bounds") == mail[0].get("bounds"):
        print("hwcollect: the note matches the log")
    else:
        print("hwcollect: the note check FAILED: %d notes' samples" % len(note))
    sys.stdout.flush()
    return r.returncode


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
