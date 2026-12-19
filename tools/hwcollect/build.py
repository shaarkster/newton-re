#!/usr/bin/env python3
"""Build the handwriting collection package (tools/hwcollect/README.md).

Purpose
    Makes HWCollect.pkg, a NewtonOS 2.x application package, from its
    source: src/ (the package's directory, package.txt, and its frames part
    as a romsrc.py tree, part0/) and prompts.txt (the sentences, packed here
    into one binary, part0/resources/prompts.bin: a big-endian count, the
    offset of each prompt, then the prompts as one-byte text, each ended by
    a zero byte - the application takes one out with ExtractCString when
    it is shown, so 2,827 prompts cost ~110 KB, not ~250 KB of strings).
    romsrc.py's `package pack` lays the objects out and compiles the
    functions with the host's newtonscript.
Inputs
    tools/hwcollect/src/, tools/hwcollect/prompts.txt; a built newtonscript.
Output
    The package file (-o, default build/hwcollect/HWCollect.pkg).
Invocation
    python3 tools/hwcollect/build.py --newtonscript build/host/host/newtonscript [-o OUT.pkg]
"""
import argparse, os, shutil, struct, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))


def prompts(path):
    out = []
    for line in open(path, encoding="utf-8"):
        line = line.rstrip("\n")
        if not line.strip() or line.startswith("#"):
            continue
        if "|" in line:
            sys.exit("build.py: a prompt may not hold '|': %s" % line)
        if any(ord(c) > 126 or ord(c) < 32 for c in line):
            sys.exit("build.py: a prompt must be plain ASCII: %s" % line)
        out.append(line)
    return out


def prompts_binary(lines):
    """count, then each prompt's offset from the binary's start, then the
    prompts, zero-ended: all words big-endian (ExtractLong)."""
    head = 4 + 4 * len(lines)
    offsets, text = [], b""
    for t in lines:
        offsets.append(head + len(text))
        text += t.encode("ascii") + b"\0"
    return struct.pack(">%dI" % (1 + len(lines)), len(lines), *offsets) + text


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[1])
    ap.add_argument("--newtonscript", required=True)
    ap.add_argument("-o", "--output", default=os.path.join(ROOT, "build", "hwcollect", "HWCollect.pkg"))
    a = ap.parse_args()
    lines = prompts(os.path.join(HERE, "prompts.txt"))
    with tempfile.TemporaryDirectory() as tmp:
        tree = os.path.join(tmp, "src")
        shutil.copytree(os.path.join(HERE, "src"), tree)
        # (romsrc.py's notation has no comments: a line that is one is dropped)
        objects = os.path.join(tree, "part0", "objects")
        for name in os.listdir(objects):
            path = os.path.join(objects, name)
            with open(path, encoding="utf-8") as f:
                kept = [l for l in f if not l.lstrip().startswith("//")]
            with open(path, "w", encoding="utf-8") as f:
                f.writelines(kept)
        with open(os.path.join(tree, "part0", "resources", "prompts.bin"), "wb") as f:
            f.write(prompts_binary(lines))
        os.makedirs(os.path.dirname(os.path.abspath(a.output)), exist_ok=True)
        r = subprocess.run([sys.executable, os.path.join(ROOT, "tools", "newton-rom", "analysis", "romsrc.py"),
                            "package", "pack", tree, a.output, "--newtonscript", a.newtonscript])
        if r.returncode:
            return r.returncode
    print("build.py: %d prompts -> %s" % (len(lines), a.output))
    return 0


if __name__ == "__main__":
    sys.exit(main())
