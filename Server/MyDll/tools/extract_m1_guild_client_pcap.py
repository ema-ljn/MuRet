import argparse
import hashlib
import ipaddress
import json
import struct
from dataclasses import dataclass
from pathlib import Path
from typing import Iterator

from verify_m1_guild_smoke import SERVER_WIRE_XOR, client_guild_frames

MAX_CAPTURE_BYTES = 8 * 1024 * 1024
MAX_STREAM_BYTES = 1024 * 1024
GAME_PORT = 55901
LINK_ETHERNET = 1
ETHERNET_HEADER = 14
MIN_IPV4_HEADER = 20
MIN_TCP_HEADER = 20
SYN = 0x02
ACK = 0x10
PCAP_FORMATS = {
    b"\xd4\xc3\xb2\xa1": "<",
    b"\xa1\xb2\xc3\xd4": ">",
    b"\x4d\x3c\xb2\xa1": "<",
    b"\xa1\xb2\x3c\x4d": ">",
}


@dataclass(frozen=True)
class Segment:
    from_server: bool
    client_port: int
    sequence: int
    acknowledgement: int
    flags: int
    payload: bytes


def ethernet_packets(blob: bytes) -> Iterator[bytes]:
    endian = PCAP_FORMATS.get(blob[:4])
    if not endian or len(blob) < 24:
        raise ValueError("expected a complete classic pcap header")
    major, minor, _, _, snaplen, network = struct.unpack_from(endian + "HHIIII", blob, 4)
    if (major, minor, network) != (2, 4, LINK_ETHERNET):
        raise ValueError("expected Ethernet pcap 2.4")
    offset = 24
    while offset < len(blob):
        if len(blob) - offset < 16:
            raise ValueError("truncated pcap record header")
        included, original = struct.unpack_from(endian + "II", blob, offset + 8)
        offset += 16
        if not 0 < included == original <= snaplen or offset + included > len(blob):
            raise ValueError("truncated Ethernet packet")
        yield blob[offset:offset + included]
        offset += included


def tcp_segment(frame: bytes, server: bytes, client: bytes) -> Segment:
    if len(frame) < ETHERNET_HEADER + MIN_IPV4_HEADER + MIN_TCP_HEADER or frame[12:14] != b"\x08\x00":
        raise ValueError("expected an Ethernet IPv4 TCP packet")
    ip = frame[ETHERNET_HEADER:]
    header = (ip[0] & 15) * 4
    total = int.from_bytes(ip[2:4], "big")
    fragment = int.from_bytes(ip[6:8], "big") & 0x3FFF
    if (ip[0] >> 4 != 4 or header < MIN_IPV4_HEADER or not header + MIN_TCP_HEADER <= total <= len(ip)
            or ip[9] != 6 or fragment):
        raise ValueError("invalid or fragmented TCP/IP packet")

    tcp = ip[header:total]
    source_port, dest_port, sequence, acknowledgement = struct.unpack_from(">HHII", tcp)
    data_at = (tcp[12] >> 4) * 4
    if not MIN_TCP_HEADER <= data_at <= len(tcp):
        raise ValueError("invalid TCP header length")
    source, dest = ip[12:16], ip[16:20]
    from_server = source == server and dest == client and source_port == GAME_PORT
    from_client = source == client and dest == server and dest_port == GAME_PORT
    if not (from_server or from_client):
        raise ValueError("packet is outside the approved fixture connection")
    if from_client and (data_at != len(tcp) or not tcp[13] & ACK):
        raise ValueError("capture is not ACK-only in the client direction")
    return Segment(from_server, dest_port if from_server else source_port, sequence, acknowledgement,
                   tcp[13], tcp[data_at:] if from_server else b"")


def reassemble(segments: list[Segment]) -> tuple[int, bytes, int]:
    flows = {item.client_port for item in segments}
    starts = {(item.sequence + 1) & 0xFFFFFFFF for item in segments
              if item.from_server and item.flags & (SYN | ACK) == (SYN | ACK)}
    if len(flows) != 1 or len(starts) != 1:
        raise ValueError("expected one client connection with its server SYN-ACK")
    (port,), (base,) = flows, starts
    pieces = sorted(((item.sequence - base) & 0xFFFFFFFF, item.payload)
                    for item in segments if item.from_server and item.payload)
    assembled = bytearray()
    for position, data in pieces:
        if position > len(assembled) or position + len(data) > MAX_STREAM_BYTES:
            raise ValueError("server stream is incomplete or exceeds the fixture limit")
        overlap = min(len(data), len(assembled) - position)
        if data[:overlap] != assembled[position:position + overlap]:
            raise ValueError("conflicting TCP retransmission")
        assembled.extend(data[overlap:])
    acks = {(item.acknowledgement - base) & 0xFFFFFFFF for item in segments if not item.from_server}
    confirmed = max((number for number in acks if number <= len(assembled) + 1), default=0)
    if not assembled or confirmed < len(assembled):
        raise ValueError("the client did not acknowledge the complete captured server stream")
    return port, bytes(assembled), confirmed


def parse_capture(blob: bytes, server: str, client: str) -> list[Segment]:
    source, destination = (ipaddress.IPv4Address(value).packed for value in (server, client))
    return [tcp_segment(frame, source, destination) for frame in ethernet_packets(blob)]


def analyze_connection(
    segments: list[Segment], server: str, client: str, digest: str
) -> tuple[bytes, dict[str, object]]:
    port, raw, confirmed = reassemble(segments)
    decoded = bytes(value ^ SERVER_WIRE_XOR for value in raw)
    guild = client_guild_frames(decoded)
    return raw, {
        "client_ip": client,
        "client_port": port,
        "server_ip": server,
        "server_port": GAME_PORT,
        "pcap_sha256": digest,
        "server_stream_sha256": hashlib.sha256(raw).hexdigest(),
        "server_bytes": len(raw),
        "acknowledged_sequence_bytes": confirmed,
        "guild_frames_hex": [frame.hex() for frame in guild],
    }


def analyze(blob: bytes, server: str, client: str) -> tuple[bytes, dict[str, object]]:
    return analyze_connection(parse_capture(blob, server, client), server, client, hashlib.sha256(blob).hexdigest())


def analyze_pair(blob: bytes, server: str, client: str) -> list[tuple[bytes, dict[str, object]]]:
    flows: dict[int, list[Segment]] = {}
    for segment in parse_capture(blob, server, client):
        flows.setdefault(segment.client_port, []).append(segment)
    if len(flows) != 2:
        raise ValueError("expected exactly two independent fixture connections")
    digest = hashlib.sha256(blob).hexdigest()
    return [analyze_connection(flow, server, client, digest) for flow in flows.values()]


def main() -> int:
    parser = argparse.ArgumentParser(description="Extract only the XP-acknowledged server stream from a guild capture.")
    parser.add_argument("capture", type=Path)
    parser.add_argument("--server", required=True)
    parser.add_argument("--client", required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    try:
        with args.capture.open("rb") as capture:
            blob = capture.read(MAX_CAPTURE_BYTES + 1)
        if len(blob) > MAX_CAPTURE_BYTES:
            raise ValueError("capture exceeds the fixture limit")
        stream, report = analyze(blob, args.server, args.client)
        with args.output.open("xb") as output:
            output.write(stream)
    except (OSError, ValueError, struct.error) as error:
        parser.exit(2, f"error: {error}\n")
    print(json.dumps(report, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
