import json
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from verify_m1_guild_smoke import client_guild_frames, grade_receipts, verify_case, verify_pair

CHARACTER = "qsh987abc"
GUILD = "qg987abc"
CREST = bytes(range(32))


def write_receipt(directory, digest, slot, number, *, unaffiliated=False):
    directory.mkdir()
    guild = None if unaffiliated else GUILD
    plan = {"run_id": digest[:8], "dll_sha256": digest, "case": "unaffiliated" if unaffiliated else "member",
            "character": CHARACTER, "guild": guild, "master": True, "crest_hex": CREST.hex()}
    sample = {"run_id": plan["run_id"], "slot": slot, "character": CHARACTER, "connected": 3,
              "guild": guild, "guild_number": number, "stock_guild_attached": not unaffiliated,
              "unallied": not unaffiliated}
    (directory / "plan.json").write_text(json.dumps(plan), encoding="utf-8")
    (directory / "gs-attachment.json").write_text(json.dumps(sample), encoding="utf-8")
    encoded_slot = slot.to_bytes(2, "big")
    (directory / "exdb-request.bin").write_bytes(b"\xc1\x0f\x35" + encoded_slot + CHARACTER.encode() + b"\0")
    if unaffiliated:
        (directory / "client-entry.bin").write_bytes(b"\xc3\x04\x65\x66")
        return
    reply = b"\xc1\x1a\x35" + GUILD.encode() + b"\0" + CHARACTER.encode() + b"\0" * 5
    (directory / "exdb-reply.bin").write_bytes(reply)
    encoded_number = number.to_bytes(2, "little")
    member = b"\xc2\x00\x11\x65\x01" + encoded_number + b"\0\0\x80\0\0" + encoded_slot + b"\0" * 3
    identity = b"\xc1\x3c\x66\0" + encoded_number + b"\0" * 11 + GUILD.encode() + CREST + b"\0" * 3
    (directory / "client-entry.bin").write_bytes(member + identity)


class GuildSmokeVerifierTest(unittest.TestCase):
    def test_original_wire_xor_is_removed_before_framing(self):
        with tempfile.TemporaryDirectory() as folder:
            original = Path(folder) / "original"
            write_receipt(original, "a" * 64, 4801, 0x1645)
            wire = original / "client-entry.bin"
            decoded = wire.read_bytes()
            wire.write_bytes(bytes(value ^ 0xAA for value in decoded))
            plan_file = original / "plan.json"
            plan = json.loads(plan_file.read_text(encoding="utf-8"))
            plan["client_entry_encoding"] = "xor-aa"
            plan_file.write_text(json.dumps(plan), encoding="utf-8")
            self.assertEqual(len(verify_case(original).normalized_frames), 2)

    def test_original_receipt_can_be_graded_before_the_candidate_exists(self):
        with tempfile.TemporaryDirectory() as folder:
            original = Path(folder) / "original"
            write_receipt(original, "a" * 64, 4801, 0x1645)
            self.assertEqual(grade_receipts(original, None)["observed_client_guild_frames"], 2)

    def test_same_native_guild_arrives_with_different_stock_slot_and_number(self):
        with tempfile.TemporaryDirectory() as folder:
            original, candidate = Path(folder) / "original", Path(folder) / "candidate"
            write_receipt(original, "a" * 64, 4801, 0x1645)
            write_receipt(candidate, "b" * 64, 4802, 0x2396)
            self.assertEqual(verify_pair(original, candidate)["matched_client_guild_frames"], 2)

    def test_valid_client_frames_do_not_replace_a_native_attachment(self):
        with tempfile.TemporaryDirectory() as folder:
            target = Path(folder) / "run"
            write_receipt(target, "a" * 64, 4801, 0x1645)
            path = target / "gs-attachment.json"
            sample = json.loads(path.read_text(encoding="utf-8"))
            sample["stock_guild_attached"] = False
            path.write_text(json.dumps(sample), encoding="utf-8")
            with self.assertRaisesRegex(ValueError, "expected an attached unallied guild"):
                verify_case(target)

    def test_swapped_client_frame_order_fails(self):
        with tempfile.TemporaryDirectory() as folder:
            target = Path(folder) / "run"
            write_receipt(target, "a" * 64, 4801, 0x1645)
            wire = target / "client-entry.bin"
            parts = client_guild_frames(wire.read_bytes())
            wire.write_bytes(parts[1] + parts[0])
            with self.assertRaisesRegex(ValueError, "65 followed by 66"):
                verify_case(target)

    def test_unaffiliated_control_does_not_treat_encrypted_payload_as_a_guild_head(self):
        with tempfile.TemporaryDirectory() as folder:
            target = Path(folder) / "run"
            write_receipt(target, "a" * 64, 4801, 0, unaffiliated=True)
            self.assertEqual(verify_case(target).normalized_frames, ())

    def test_stock_broadcast_is_not_client_guild_evidence(self):
        with self.assertRaisesRegex(ValueError, "5A/5B leaked"):
            client_guild_frames(b"\xc2\x00\x09\x5b\x01\x12\xc1\x16\x45")


if __name__ == "__main__":
    unittest.main()
