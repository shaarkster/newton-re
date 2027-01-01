"""A desktop announcing itself for a dock, as NCX does - for tests.

Answers the mDNS question for _newton-dock._tcp (the legacy unicast query of
print/host/dnssd/HostDNSSD.cpp) on a port of 127.0.0.1: nothing is put on the
network.  ncx.py uses announce() to be found.

Usage
    python tools/dock/mdnsstandin.py --spawn <newton and its arguments...>

Inputs / outputs
    Runs the newton with three places to ask, each "127.0.0.1:port", in its
    environment: DOCK_LOOK_TWO (two desktops answer), DOCK_LOOK_ONE (one of
    them only: the other has gone) and DOCK_LOOK_NONE (nothing answers).
    Exits as the newton does.
"""

import argparse
import os
import socket
import struct
import subprocess
import sys
import threading

SERVICE = [b"_newton-dock", b"_tcp", b"local"]


def labels(names):
    return b"".join(bytes([len(n)]) + n for n in names) + b"\0"


def record(name, kind, data):
    return labels(name) + struct.pack(">HHIH", kind, 1, 10, len(data)) + data


def announce(desktops):
    """Answers for [(name, dock port), ...] on a thread; ==> where to ask."""
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sock.bind(("127.0.0.1", 0))

    def serve():
        while True:
            query, asker = sock.recvfrom(9000)
            if labels(SERVICE) not in query:
                continue
            records = b""
            for name, port in desktops:
                instance = [name.encode()] + SERVICE
                records += record(SERVICE, 12, labels(instance))
                records += record(instance, 33, struct.pack(">HHH", 0, 0, port) + labels([b"standin", b"local"]))
            sock.sendto(query[:2] + struct.pack(">HHHHH", 0x8400, 0, 2 * len(desktops), 0, 0) + records, asker)

    if desktops:
        threading.Thread(target=serve, daemon=True).start()
    announce.open.append(sock)      # (kept, so that a silent port stays taken)
    return "127.0.0.1:%d" % sock.getsockname()[1]


announce.open = []


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--spawn", nargs=argparse.REMAINDER, required=True, help="the newton to run, and its arguments")
    args = ap.parse_args()
    # (a name with a dot, and one not ASCII and longer than the slip shows)
    stays = ("Studio v2.1", 3679)
    goes = ("Chris\u2019s very long computer name", 4000)
    env = dict(os.environ, DOCK_LOOK_TWO=announce([stays, goes]), DOCK_LOOK_ONE=announce([stays]),
               DOCK_LOOK_NONE=announce([]))
    sys.exit(subprocess.call(args.spawn, env=env))


if __name__ == "__main__":
    main()
