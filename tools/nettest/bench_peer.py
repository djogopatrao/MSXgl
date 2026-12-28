#!/usr/bin/env python3
"""The other side of projects/netbench: sends the datagrams that the MSX asks for. Run it in a PC of
the same local network, before NETBENCH.COM. The firewall must let UDP port 45999 in."""
import socket

PORT = 45999


def answer(d):
    """Datagrams that answer d."""
    if len(d) != 8 or d[:3] != b"NB?":
        return []
    return [(b"NB!" + bytes([i]) + bytes(range(256)))[:max(d[4], 4)] for i in range(min(d[3], 32))]


def main():
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.bind(("", PORT))
    print(f"Listening to port {PORT}. Now run NETBENCH in the MSX. Ctrl+C ends.")
    seen, asked, sent = None, 0, 0
    try:
        while True:
            d, a = s.recvfrom(2048)
            if a != seen:
                seen = a
                print("MSX at", a[0])
            for r in answer(d):
                s.sendto(r, a)
                sent += 1
            asked += bool(answer(d))
    except KeyboardInterrupt:
        print(f"\n{asked} requests, {sent} datagrams sent")


if __name__ == "__main__":
    main()
