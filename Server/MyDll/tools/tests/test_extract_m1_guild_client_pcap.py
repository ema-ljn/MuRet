import socket
import struct
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from extract_m1_guild_client_pcap import ACK, GAME_PORT, SYN, analyze, analyze_pair

SERVER = "192.168.0.22"
CLIENT = "172.16.198.129"
CLIENT_PORT = 49123
SERVER_ISN = 100
MEMBER = b"\xc2\x00\x11\x65" + bytes(13)
IDENTITY = b"\xc1\x3c\x66" + bytes(57)
WIRE = bytes(value ^ 0xAA for value in MEMBER + IDENTITY)


def packet(source, dest, source_port, dest_port, sequence, ack, flags, payload=b""):
    ethernet = bytes(12) + b"\x08\x00"
    ip = struct.pack(">BBHHHBBH4s4s", 0x45, 0, 40 + len(payload), 0, 0, 64, 6, 0,
                     socket.inet_aton(source), socket.inet_aton(dest))
    tcp = struct.pack(">HHIIBBHHH", source_port, dest_port, sequence, ack, 0x50, flags, 4096, 0, 0)
    return ethernet + ip + tcp + payload


def from_server(sequence, payload=b"", flags=ACK):
    return packet(SERVER, CLIENT, GAME_PORT, CLIENT_PORT, sequence, 200, flags, payload)


def from_client(ack, payload=b""):
    return packet(CLIENT, SERVER, CLIENT_PORT, GAME_PORT, 201, ack, ACK, payload)


def pcap(*frames):
    header = struct.pack("<IHHIIII", 0xA1B2C3D4, 2, 4, 0, 0, 65535, 1)
    return header + b"".join(struct.pack("<IIII", 1, 0, len(frame), len(frame)) + frame for frame in frames)


class GuildClientCaptureTest(unittest.TestCase):
    def test_member_and_unaffiliated_connection_are_graded_independently(self):
        base = SERVER_ISN + 1
        other_port = CLIENT_PORT + 1
        keepalive = bytes(value ^ 0xAA for value in b"\xc1\x03\x0e")
        capture = pcap(
            from_server(SERVER_ISN, flags=SYN | ACK), from_server(base, WIRE), from_client(base + len(WIRE)),
            packet(SERVER, CLIENT, GAME_PORT, other_port, SERVER_ISN, 200, SYN | ACK),
            packet(SERVER, CLIENT, GAME_PORT, other_port, base, 200, ACK, keepalive),
            packet(CLIENT, SERVER, other_port, GAME_PORT, 201, base + len(keepalive), ACK),
        )
        first, second = analyze_pair(capture, SERVER, CLIENT)
        self.assertEqual(([client["client_port"] for _, client in (first, second)], second[1]["guild_frames_hex"]),
                         ([CLIENT_PORT, other_port], []))

    def test_client_acknowledges_both_reassembled_guild_frames(self):
        base = SERVER_ISN + 1
        capture = pcap(from_server(SERVER_ISN, flags=SYN | ACK), from_server(base + 12, WIRE[12:]),
                       from_server(base, WIRE[:20]), from_client(base + len(WIRE)))
        _, report = analyze(capture, SERVER, CLIENT)
        self.assertEqual(report["guild_frames_hex"], [MEMBER.hex(), IDENTITY.hex()])

    def test_missing_ack_does_not_count_as_delivery(self):
        base = SERVER_ISN + 1
        capture = pcap(from_server(SERVER_ISN, flags=SYN | ACK), from_server(base, WIRE),
                       from_client(base + len(WIRE) - 1))
        with self.assertRaisesRegex(ValueError, "did not acknowledge"):
            analyze(capture, SERVER, CLIENT)

    def test_client_payload_is_refused(self):
        capture = pcap(from_server(SERVER_ISN, flags=SYN | ACK), from_client(SERVER_ISN + 1, b"fixture-only"))
        with self.assertRaisesRegex(ValueError, "not ACK-only"):
            analyze(capture, SERVER, CLIENT)

    def test_gap_in_server_stream_is_refused(self):
        base = SERVER_ISN + 1
        capture = pcap(from_server(SERVER_ISN, flags=SYN | ACK), from_server(base, WIRE[:5]),
                       from_server(base + 6, WIRE[6:]), from_client(base + len(WIRE)))
        with self.assertRaisesRegex(ValueError, "server stream is incomplete"):
            analyze(capture, SERVER, CLIENT)


if __name__ == "__main__":
    unittest.main()
