import argparse
import json
import re
from dataclasses import dataclass
from pathlib import Path

EXDB_REQUEST = b"\xc1\x0f\x35"
EXDB_REPLY = b"\xc1\x1a\x35"
MEMBER_HEADER = b"\xc2\x00\x11\x65"
IDENTITY_HEADER = b"\xc1\x3c\x66"
PLAYER_FIRST, PLAYER_END = 4800, 5598
MASTER_STATUS = 0x80
CREST_BYTES = 32
STOCK_GUILD_HEADS = {0x5A, 0x5B}
CLIENT_GUILD_HEADS = {0x65, 0x66}
SERVER_WIRE_XOR = 0xAA


@dataclass(frozen=True)
class GuildReceipt:
    digest: str
    case: str
    character: str
    guild: str | None
    normalized_frames: tuple[bytes, ...]


def require(condition: bool, message: str) -> None:
    if not condition:
        raise ValueError(message)


def client_guild_frames(data: bytes) -> list[bytes]:
    cursor = 0
    guild = []
    while cursor < len(data):
        kind = data[cursor]
        require(kind in (0xC1, 0xC2, 0xC3, 0xC4), f"unknown client stream frame at {cursor}")
        head_at = 2 if kind in (0xC1, 0xC3) else 3
        require(len(data) - cursor > head_at, f"truncated client header at {cursor}")
        size = int.from_bytes(data[cursor + 1:cursor + head_at], "big")
        require(head_at < size <= len(data) - cursor, f"invalid client frame size at {cursor}")
        head = data[cursor + head_at]
        if kind in (0xC1, 0xC2):
            require(head not in STOCK_GUILD_HEADS, "stock 5A/5B leaked to the client")
            if head in CLIENT_GUILD_HEADS:
                guild.append(data[cursor:cursor + size])
        cursor += size
    return guild


def verify_member_pair(
    frames: list[bytes], slot: int, number: int, guild: bytes, crest: bytes, master: bool
) -> tuple[bytes, bytes]:
    require(len(frames) == 2, "expected exactly one member frame and one identity frame")
    member, identity = frames
    require(member.startswith(MEMBER_HEADER) and identity.startswith(IDENTITY_HEADER), "expected 65 followed by 66")
    encoded_number = number.to_bytes(2, "little")
    require(member[4] == 1 and member[5:7] == encoded_number, "65 did not identify the attached guild")
    require(member[9] == (MASTER_STATUS if master else 0), "65 did not report the expected member status")
    require(member[12:14] == slot.to_bytes(2, "big"), "65 did not target the entering slot")
    require(identity[4:6] == encoded_number, "66 does not match the guild in 65")
    require(identity[17:25] == guild and identity[25:57] == crest, "66 guild name or crest changed")
    normalized_member = member[:5] + b"\0\0" + member[7:12] + b"\0\0" + member[14:]
    normalized_identity = identity[:4] + b"\0\0" + identity[6:]
    return normalized_member, normalized_identity


def request_slot(request: bytes, character: str) -> int:
    require(len(request) == 15 and request.startswith(EXDB_REQUEST), "missing full client entry ExDB request 35")
    require(request[5:15] == character.encode("ascii").ljust(10, b"\0"), "ExDB request did not name the fixture")
    slot = int.from_bytes(request[3:5], "big")
    require(PLAYER_FIRST <= slot < PLAYER_END, "ExDB request slot is outside the tested user range")
    return slot


def read_client_entry(directory: Path, encoding: str) -> bytes:
    require(encoding in ("decoded", "xor-aa"), "unknown client entry encoding")
    entry = (directory / "client-entry.bin").read_bytes()
    return bytes(value ^ SERVER_WIRE_XOR for value in entry) if encoding == "xor-aa" else entry


def verify_case(directory: Path) -> GuildReceipt:
    plan = json.loads((directory / "plan.json").read_text(encoding="utf-8"))
    sample = json.loads((directory / "gs-attachment.json").read_text(encoding="utf-8"))
    digest, case = plan["dll_sha256"], plan["case"]
    character, guild = plan["character"], plan["guild"]
    require(bool(re.fullmatch(r"[0-9a-f]{64}", digest)) and case in ("member", "unaffiliated"), "invalid plan")
    require(bool(re.fullmatch(r"qsh[0-9a-f]{6}|qsl[0-9a-f]{6}", character)), "not a disposable fixture character")
    slot = request_slot((directory / "exdb-request.bin").read_bytes(), character)
    require(sample["run_id"] == plan["run_id"] and sample["slot"] == slot, "attachment is from a different entry")
    require(sample["character"] == character and sample["connected"] == 3, "attachment was not sampled in play")
    frames = client_guild_frames(read_client_entry(directory, plan.get("client_entry_encoding", "decoded")))
    if case == "unaffiliated":
        require(guild is None and sample["guild"] is None and sample["guild_number"] == 0
                and sample["stock_guild_attached"] is False, "unexpected attachment")
        require(not (directory / "exdb-reply.bin").exists() and not frames, "unaffiliated entry sent guild data")
        return GuildReceipt(digest, case, character, None, ())

    require(bool(re.fullmatch(r"qg[0-9a-f]{6}", guild)), "not a disposable guild")
    require(guild == sample["guild"] and sample["unallied"] is True and sample["stock_guild_attached"] is True,
            "expected an attached unallied guild")
    number = sample["guild_number"]
    require(type(number) is int and 0 < number <= 0xFFFF, "invalid attached guild number")
    crest = bytes.fromhex(plan["crest_hex"])
    require(len(crest) == CREST_BYTES and type(plan["master"]) is bool, "invalid crest or master status")
    reply = (directory / "exdb-reply.bin").read_bytes()
    guild_bytes = guild.encode("ascii")
    require(len(reply) == 26 and reply.startswith(EXDB_REPLY), "missing full native ExDB reply 35")
    require(reply[3:12] == guild_bytes + b"\0", "ExDB reply named a different guild")
    require(reply[12:22] == character.encode("ascii").ljust(10, b"\0"), "ExDB reply named a different member")
    pair = verify_member_pair(frames, slot, number, guild_bytes, crest, plan["master"])
    return GuildReceipt(digest, case, character, guild, pair)


def verify_pair(original: Path, candidate: Path) -> dict[str, object]:
    left, right = verify_case(original), verify_case(candidate)
    require(left.digest != right.digest, "comparison requires different DLL hashes")
    require((left.case, left.character, left.guild) == (right.case, right.character, right.guild),
            "comparison requires the same fixture and case")
    require(left.normalized_frames == right.normalized_frames, "client frames differ after slot/guild number normalization")
    return {"case": left.case, "character": left.character, "guild": left.guild, "original_sha256": left.digest,
            "candidate_sha256": right.digest, "matched_client_guild_frames": len(left.normalized_frames)}


def grade_receipts(original: Path, candidate: Path | None) -> dict[str, object]:
    if candidate is not None:
        return verify_pair(original, candidate)
    receipt = verify_case(original)
    return {"case": receipt.case, "character": receipt.character, "guild": receipt.guild,
            "original_sha256": receipt.digest, "observed_client_guild_frames": len(receipt.normalized_frames)}


def main() -> int:
    parser = argparse.ArgumentParser(description="Verify correlated ExDB, server attachment and client guild receipts.")
    parser.add_argument("original", type=Path)
    parser.add_argument("candidate", type=Path, nargs="?", help="omit to grade the original alone")
    args = parser.parse_args()
    try:
        result = grade_receipts(args.original, args.candidate)
    except (OSError, ValueError, KeyError, TypeError) as error:
        parser.exit(2, f"error: {error}\n")
    print(json.dumps(result, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
