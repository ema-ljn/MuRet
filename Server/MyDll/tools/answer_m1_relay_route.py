import argparse
import json
import re
import selectors
import socket
from ipaddress import IPv4Address
from time import monotonic

TOKEN_BYTES = 24
TIMEOUT_SECONDS = 30


def echo_tcp(listener: socket.socket, peer_ip: str, token: bytes) -> bool:
    stream, peer = listener.accept()
    with stream:
        if peer[0] != peer_ip:
            return False
        stream.settimeout(1)
        try:
            with stream.makefile("rb") as reader:
                if reader.read(TOKEN_BYTES) != token:
                    return False
            stream.sendall(token)
        except (TimeoutError, OSError):
            return False
    return True


def echo_udp(listener: socket.socket, peer_ip: str, token: bytes) -> bool:
    packet, peer = listener.recvfrom(TOKEN_BYTES + 1)
    if peer[0] != peer_ip or packet != token:
        return False
    return listener.sendto(token, peer) == TOKEN_BYTES


def observe(bind: str, peer: str, tcp_port: int, udp_port: int, token: bytes) -> dict[str, bool]:
    result = {"tcp": False, "udp": False}
    with (
        socket.socket(socket.AF_INET, socket.SOCK_STREAM) as tcp,
        socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as udp,
        selectors.DefaultSelector() as wait,
    ):
        tcp.bind((bind, tcp_port))
        tcp.listen(1)
        udp.bind((bind, udp_port))
        wait.register(tcp, selectors.EVENT_READ, ("tcp", echo_tcp))
        wait.register(udp, selectors.EVENT_READ, ("udp", echo_udp))
        print(json.dumps({"status": "ready"}), flush=True)
        deadline = monotonic() + TIMEOUT_SECONDS
        while not all(result.values()) and (remaining := deadline - monotonic()) > 0:
            for key, _ in wait.select(remaining):
                protocol, echo = key.data
                if echo(key.fileobj, peer, token):
                    result[protocol] = True
                    wait.unregister(key.fileobj)
    return result


def main() -> int:
    parser = argparse.ArgumentParser(description="One-shot M1 route echo; does not connect to a server or database.")
    parser.add_argument("--bind", required=True, type=IPv4Address)
    parser.add_argument("--peer", required=True, type=IPv4Address)
    parser.add_argument("--tcp", required=True, type=int)
    parser.add_argument("--udp", required=True, type=int)
    parser.add_argument("--token", required=True)
    args = parser.parse_args()
    if any(not ip.is_private or ip.is_unspecified or ip.is_multicast for ip in (args.bind, args.peer)):
        parser.error("explicit private IPv4 addresses are required")
    if any(not 1024 <= port <= 65535 for port in (args.tcp, args.udp)):
        parser.error("ports must be non-privileged")
    if not re.fullmatch(r"[0-9a-f]{24}", args.token):
        parser.error("token must be 24 lowercase hexadecimal characters")
    try:
        result = observe(str(args.bind), str(args.peer), args.tcp, args.udp, args.token.encode("ascii"))
    except OSError as exc:
        parser.exit(2, f"error: {exc}\n")
    print(json.dumps(result))
    return 0 if all(result.values()) else 3


if __name__ == "__main__":
    raise SystemExit(main())
