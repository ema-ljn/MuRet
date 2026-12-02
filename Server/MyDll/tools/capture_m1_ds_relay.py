import argparse
import asyncio
import hashlib
import os
from ipaddress import IPv4Address
from pathlib import Path

LOAD_REPLY_HEADER = b"\xc2\x03\xbc\x06"
RESULT_OFFSET = 4
CONTROL_OFFSET = 0x384
BLOCKED_CHARACTER_MASK = 1
CHANNEL_OFFSET = 2
CONNECT_TIMEOUT_SECONDS = 5


class LoadReplyCapture:
    def __init__(self, output: Path, channel: int) -> None:
        self.output = output
        self.channel = channel
        self.buffer = bytearray()
        self.done = False

    def observe(self, chunk: bytes) -> None:
        if self.done:
            return
        self.buffer.extend(chunk)
        while len(self.buffer) >= 3:
            kind = self.buffer[0]
            if kind == 0xC1:
                size, minimum = self.buffer[1], 3
            elif kind == 0xC2:
                size, minimum = int.from_bytes(self.buffer[1:3], "big"), 4
            else:
                size, minimum = 0, 1
            if size < minimum:
                self.stop("OBSERVATION_STOP invalid DataServer framing")
                return
            if len(self.buffer) < size:
                return
            frame = bytes(self.buffer[:size])
            del self.buffer[:size]
            if is_load_reply(frame):
                self.save(frame)
                return

    def save(self, frame: bytes) -> None:
        try:
            fd = os.open(self.output, os.O_CREAT | os.O_EXCL | os.O_WRONLY, 0o600)
            with os.fdopen(fd, "wb") as stream:
                stream.write(frame)
        except FileExistsError:
            self.stop("OBSERVATION_STOP output already exists")
        except OSError:
            self.stop("OBSERVATION_STOP could not write output")
        else:
            digest = hashlib.sha256(frame).hexdigest()
            self.stop(f"LOAD_REPLY channel={self.channel} bytes={len(frame)} sha256={digest}")

    def stop(self, message: str) -> None:
        self.done = True
        self.buffer.clear()
        print(message, flush=True)


def is_load_reply(frame: bytes) -> bool:
    return (
        frame.startswith(LOAD_REPLY_HEADER)
        and len(frame) == int.from_bytes(LOAD_REPLY_HEADER[1:3], "big")
        and bool(frame[RESULT_OFFSET])
        and not (frame[CONTROL_OFFSET] & BLOCKED_CHARACTER_MASK)
    )


async def forward(
    reader: asyncio.StreamReader, writer: asyncio.StreamWriter, capture: LoadReplyCapture | None = None
) -> None:
    while chunk := await reader.read(65536):
        writer.write(chunk)
        await writer.drain()
        if capture is not None:
            capture.observe(chunk)
    writer.write_eof()


async def relay_connection(
    reader: asyncio.StreamReader,
    writer: asyncio.StreamWriter,
    guest_ip: str,
    upstream: int,
    output: Path,
) -> None:
    backend_writer = None
    tasks: list[asyncio.Task[None]] = []
    try:
        peer = writer.get_extra_info("peername")
        if peer is None or peer[0] != guest_ip:
            print(f"REJECT_PEER channel={upstream}", flush=True)
            return
        backend_reader, backend_writer = await asyncio.wait_for(
            asyncio.open_connection(guest_ip, upstream), CONNECT_TIMEOUT_SECONDS
        )
        print(f"RELAY_UP channel={upstream}", flush=True)
        tasks = [
            asyncio.create_task(forward(reader, backend_writer)),
            asyncio.create_task(forward(backend_reader, writer, LoadReplyCapture(output, upstream))),
        ]
        await asyncio.gather(*tasks)
    except (OSError, TimeoutError) as exc:
        print(f"RELAY_ERROR channel={upstream} type={type(exc).__name__}", flush=True)
    finally:
        for task in tasks:
            task.cancel()
        await asyncio.gather(*tasks, return_exceptions=True)
        writer.close()
        if backend_writer is not None:
            backend_writer.close()


async def serve(bind: str, guest_ip: str, listen: int, upstream: int, output: Path) -> None:
    async def listen_on(channel: int) -> asyncio.Server:
        async def accept(reader: asyncio.StreamReader, writer: asyncio.StreamWriter) -> None:
            await relay_connection(reader, writer, guest_ip, upstream + channel, output)

        return await asyncio.start_server(accept, bind, listen + channel)

    async with await listen_on(0), await listen_on(CHANNEL_OFFSET):
        print(f"RELAY_READY ports={listen},{listen + CHANNEL_OFFSET}", flush=True)
        await asyncio.Future()


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--bind", type=IPv4Address, required=True)
    parser.add_argument("--guest", type=IPv4Address, required=True)
    parser.add_argument("--listen", type=int, required=True)
    parser.add_argument("--upstream", type=int, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    if any(ip.is_unspecified or not ip.is_private for ip in (args.bind, args.guest)):
        parser.error("the relay requires specific private IPv4 endpoints")
    if not all(1024 <= port <= 65535 - CHANNEL_OFFSET for port in (args.listen, args.upstream)):
        parser.error("both port pairs must be non-privileged and in range")
    if args.output.exists() or not args.output.parent.is_dir():
        parser.error("the output must be a new file in an existing directory")
    try:
        asyncio.run(serve(str(args.bind), str(args.guest), args.listen, args.upstream, args.output))
    except KeyboardInterrupt:
        pass


if __name__ == "__main__":
    main()
