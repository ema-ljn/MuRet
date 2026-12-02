import argparse
import asyncio
import hashlib
import json
import re
import sys
from contextlib import suppress
from ipaddress import IPv4Address
from pathlib import Path
from time import monotonic_ns

# 06-selection-native-integration § Blocking round trip with a controlled endpoint.
HEADER_BYTES = 3
F1_REQUEST_HEADER = b"\x10\x00\xf1"
F1_REPLY_HEADER = b"\x28\x00\xf1"
FA_EMPTY_REQUEST = b"\x00\x00\xfa"
F1_REPLY_BYTES = 40
INDEX_OFFSET = 3
NAME_OFFSET, NAME_END = 5, 16
PARTNER_TERMINATOR = 31
FIRST_PLAYER, END_PLAYER = 4800, 5598
SUCCESS = 0

HOLD_MS = 1200
EOF_BEFORE_REPLY, EOF_AFTER_REPLY = "before-reply", "after-reply"
PARTIAL_REPLY_LIMIT_MS = 100
NS_PER_SECOND = 1_000_000_000
NS_PER_MS = 1_000_000
READ_BYTES = 4096
CONNECT_SECONDS = 5
MAX_CONNECTIONS = 8
MAX_RUN_SECONDS = 600


class ConnectionProbe:
    def __init__(self, character: bytes) -> None:
        self._name = character.ljust(NAME_END - NAME_OFFSET, b"\0")
        self._requests = bytearray()
        self._expected = b""
        self._partial = b""
        self._deadline_ns = 0
        self._finished = False

    def _matches_request(self, frame: bytes) -> bool:
        if not frame.startswith(F1_REQUEST_HEADER) or frame[NAME_OFFSET:NAME_END] != self._name:
            return False
        index = int.from_bytes(frame[INDEX_OFFSET:NAME_OFFSET], "little")
        return FIRST_PLAYER <= index < END_PLAYER

    def _finish(self) -> None:
        self._finished = True
        self._expected = b""
        self._requests.clear()

    def observe_requests(self, chunk: bytes) -> None:
        if self._finished:
            return
        if self._expected and chunk:
            self._finish()
            return
        self._requests.extend(chunk)
        while len(self._requests) >= HEADER_BYTES:
            header = self._requests[:HEADER_BYTES]
            size = HEADER_BYTES if header == FA_EMPTY_REQUEST else int.from_bytes(header[:2], "little")
            if size < HEADER_BYTES:
                self._finish()
                return
            if len(self._requests) < size:
                return
            frame = bytes(self._requests[:size])
            del self._requests[:size]
            if self._matches_request(frame):
                if self._requests:
                    self._finish()
                else:
                    self._expected = F1_REPLY_HEADER + frame[INDEX_OFFSET:NAME_END] + bytes((SUCCESS,))
                return

    def observe_reply(self, chunk: bytes) -> tuple[bytes, bool]:
        data = self._partial + chunk
        self._partial = b""
        if not self._expected:
            return data, False
        shared = min(len(data), len(self._expected))
        if data[:shared] != self._expected[:shared] or (len(data) > PARTNER_TERMINATOR and data[PARTNER_TERMINATOR]):
            self._finish()
            return data, False
        if len(data) >= F1_REPLY_BYTES:
            self._finish()
            return data, True
        if not self._deadline_ns:
            self._deadline_ns = monotonic_ns() + PARTIAL_REPLY_LIMIT_MS * NS_PER_MS
        self._partial = data
        return b"", False

    def partial_timeout(self) -> float | None:
        if self._partial:
            return max(0, self._deadline_ns - monotonic_ns()) / NS_PER_SECOND
        return None

    def release_partial(self) -> bytes:
        self._finish()
        data, self._partial = self._partial, b""
        return data


async def write_bytes(writer: asyncio.StreamWriter, data: bytes) -> None:
    if data:
        writer.write(data)
        await writer.drain()


class SingleHold:
    def __init__(self, run_id: str, delay_ms: int, output: Path) -> None:
        self._run_id = run_id
        self._delay_ms = delay_ms
        self._output = output
        self.claimed = False
        self.recorded = False

    async def forward_match(self, writer: asyncio.StreamWriter, data: bytes) -> bool:
        if self.claimed:
            await write_bytes(writer, data)
            return False
        self.claimed = True
        start_ns = monotonic_ns()
        if self._delay_ms:
            await asyncio.sleep(self._delay_ms / 1000)
        release_ns = monotonic_ns()
        await write_bytes(writer, data)
        with self._output.open("x", encoding="utf-8") as stream:
            json.dump({"run_id": self._run_id, "start_ns": start_ns, "release_ns": release_ns}, stream)
            stream.write("\n")
        self.recorded = True
        return False


class SingleEof:
    def __init__(self, run_id: str, mode: str, output: Path) -> None:
        if mode not in (EOF_BEFORE_REPLY, EOF_AFTER_REPLY):
            raise ValueError("invalid F1 EOF mode")
        self._run_id = run_id
        self._mode = mode
        self._output = output
        self.claimed = False
        self.recorded = False

    async def forward_match(self, writer: asyncio.StreamWriter, data: bytes) -> bool:
        if self.claimed or len(data) != F1_REPLY_BYTES:
            await write_bytes(writer, data)
            return False
        self.claimed = True
        sent = data if self._mode == EOF_AFTER_REPLY else b""
        await write_bytes(writer, sent)
        writer.write_eof()
        receipt = {
            "run_id": self._run_id,
            "mode": self._mode,
            "eof_queued_ns": monotonic_ns(),
            "slot": int.from_bytes(data[INDEX_OFFSET:NAME_OFFSET], "little"),
            "backend_reply_sha256": hashlib.sha256(data).hexdigest(),
            "forwarded_reply_bytes": len(sent),
        }
        with self._output.open("x", encoding="utf-8") as stream:
            json.dump(receipt, stream)
            stream.write("\n")
        self.recorded = True
        return True


ReplyAction = SingleHold | SingleEof


async def forward_requests(
    reader: asyncio.StreamReader, writer: asyncio.StreamWriter, probe: ConnectionProbe, hold: ReplyAction
) -> None:
    while chunk := await reader.read(READ_BYTES):
        if not hold.claimed:
            probe.observe_requests(chunk)
        await write_bytes(writer, chunk)
    writer.write_eof()


async def forward_replies(
    reader: asyncio.StreamReader, writer: asyncio.StreamWriter, probe: ConnectionProbe, hold: ReplyAction
) -> None:
    while True:
        try:
            chunk = await asyncio.wait_for(reader.read(READ_BYTES), probe.partial_timeout())
        except TimeoutError:
            await write_bytes(writer, probe.release_partial())
            continue
        if not chunk:
            await write_bytes(writer, probe.release_partial())
            writer.write_eof()
            return
        data, match = (
            (probe.release_partial() + chunk, False) if hold.claimed else probe.observe_reply(chunk)
        )
        if match:
            if await hold.forward_match(writer, data):
                return
        else:
            await write_bytes(writer, data)


async def close_writer(writer: asyncio.StreamWriter) -> None:
    writer.close()
    with suppress(OSError):
        await writer.wait_closed()


class F1Relay:
    def __init__(self, peer_ip: str, backend: tuple[str, int], character: bytes, hold: ReplyAction) -> None:
        self._peer_ip = peer_ip
        self._backend = backend
        self._character = character
        self._hold = hold
        self._active = 0

    async def connect(self, reader: asyncio.StreamReader, writer: asyncio.StreamWriter) -> None:
        peer = writer.get_extra_info("peername")
        if not peer or peer[0] != self._peer_ip or self._active == MAX_CONNECTIONS:
            await close_writer(writer)
            return
        self._active += 1
        upstream = None
        tasks: list[asyncio.Task[None]] = []
        try:
            source, upstream = await asyncio.wait_for(asyncio.open_connection(*self._backend), CONNECT_SECONDS)
            probe = ConnectionProbe(self._character)
            tasks = [
                asyncio.create_task(forward_requests(reader, upstream, probe, self._hold)),
                asyncio.create_task(forward_replies(source, writer, probe, self._hold)),
            ]
            await asyncio.gather(*tasks)
        except (OSError, TimeoutError) as exc:
            print(json.dumps({"status": "relay_error", "type": type(exc).__name__}), file=sys.stderr)
        finally:
            self._active -= 1
            for task in tasks:
                task.cancel()
            await asyncio.gather(*tasks, return_exceptions=True)
            if upstream is not None:
                await close_writer(upstream)
            await close_writer(writer)


async def serve(relay: F1Relay, listen: tuple[str, int], run_id: str, seconds: int) -> None:
    async with await asyncio.start_server(relay.connect, *listen):
        print(json.dumps({"status": "ready", "run_id": run_id}), file=sys.stderr, flush=True)
        await asyncio.sleep(seconds)


def main() -> int:
    parser = argparse.ArgumentParser(description="Delay or close once on a matched M1 F1 success in the private lab.")
    for name in ("bind", "peer", "backend"):
        parser.add_argument(f"--{name}", required=True, type=IPv4Address)
    for name in ("listen", "backend-port", "seconds"):
        parser.add_argument(f"--{name}", required=True, type=int)
    parser.add_argument("--character", required=True)
    parser.add_argument("--run-id", required=True)
    action = parser.add_mutually_exclusive_group(required=True)
    action.add_argument("--delay-ms", type=int, choices=(0, HOLD_MS))
    action.add_argument("--eof", choices=(EOF_BEFORE_REPLY, EOF_AFTER_REPLY))
    parser.add_argument("--output", required=True, type=Path)
    args = parser.parse_args()
    if any(not ip.is_private or ip.is_unspecified or ip.is_multicast for ip in (args.bind, args.peer, args.backend)):
        parser.error("the relay requires explicit private IPv4 addresses")
    listen, backend = (str(args.bind), args.listen), (str(args.backend), args.backend_port)
    if listen == backend or not all(1024 <= port <= 65535 for _, port in (listen, backend)):
        parser.error("listen and backend endpoints must be different, non-privileged TCP ports")
    if not re.fullmatch(r"qsh[0-9a-f]{6}|qsl[0-9a-f]{6}", args.character):
        parser.error("character must be an existing disposable M1 fixture name")
    if not args.run_id.strip() or not 1 <= args.seconds <= MAX_RUN_SECONDS:
        parser.error("invalid run ID or run duration")
    if args.output.exists() or not args.output.parent.is_dir():
        parser.error("output must be a fresh file in an existing directory")
    hold: ReplyAction = (SingleEof(args.run_id, args.eof, args.output) if args.eof
                         else SingleHold(args.run_id, args.delay_ms, args.output))
    relay = F1Relay(str(args.peer), backend, args.character.encode("ascii"), hold)
    try:
        asyncio.run(serve(relay, listen, args.run_id, args.seconds))
    except KeyboardInterrupt:
        pass
    except OSError as exc:
        parser.exit(2, f"error: {exc}\n")
    print(json.dumps({"run_id": args.run_id, "matched_reply_recorded": hold.recorded}))
    return 0 if hold.recorded else 3


if __name__ == "__main__":
    raise SystemExit(main())
