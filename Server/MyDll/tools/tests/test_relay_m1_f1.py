import asyncio
import json
import sys
import tempfile
import unittest
from pathlib import Path
from time import monotonic_ns

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from measure_m1_heartbeat import Capture, Hold, delay_result
from relay_m1_f1 import ConnectionProbe, F1Relay, SingleEof, SingleHold

LOOPBACK = "127.0.0.1"
CHARACTER = b"qsh5a1c2d"
REQUEST = b"\x10\x00\xf1\xc1\x12" + CHARACTER.ljust(11, b"\0")
REPLY = b"\x28\x00" + REQUEST[2:] + b"\0" * 20 + b"\x2c\x01\0\0"
FA_REQUEST = b"\x00\x00\xfa"
FA_TERMINAL = b"\x04\x00\xfa\x04"
F4_REQUEST = b"\x27\x00\xf4" + b"\0" * 36
F4_ACK = b"\x01"
MS = 1_000_000


class ProbeTest(unittest.TestCase):
    def armed(self):
        probe = ConnectionProbe(CHARACTER)
        probe.observe_requests(REQUEST)
        return probe

    def test_wrong_identity_releases_tentative_prefix_unchanged(self):
        wrong = REPLY[:3] + b"\xc2" + REPLY[4:]
        probe = self.armed()
        self.assertEqual(probe.observe_reply(wrong[:3]), (b"", False))
        self.assertEqual(probe.observe_reply(wrong[3:]), (wrong, False))

    def test_failure_response_is_not_delayed(self):
        failed = b"\x11\0" + REQUEST[2:] + b"\x01"
        self.assertEqual(self.armed().observe_reply(failed), (failed, False))

    def test_missing_partner_terminator_does_not_qualify(self):
        invalid = REPLY[:31] + b"\x7f" + REPLY[32:]
        self.assertEqual(self.armed().observe_reply(invalid), (invalid, False))

    def test_eof_with_a_partial_reply_releases_only_observed_bytes(self):
        probe = self.armed()
        self.assertEqual(probe.observe_reply(REPLY[:19]), (b"", False))
        self.assertEqual(probe.release_partial(), REPLY[:19])
        self.assertEqual(probe.observe_reply(REPLY), (REPLY, False))

    def test_raw_ack_is_unmodified_and_does_not_disarm_an_idle_probe(self):
        probe = ConnectionProbe(CHARACTER)
        probe.observe_requests(F4_REQUEST)
        self.assertEqual(probe.observe_reply(F4_ACK), (F4_ACK, False))
        probe.observe_requests(REQUEST)
        self.assertEqual(probe.observe_reply(REPLY), (REPLY, True))

    def test_unsynchronized_request_stream_is_never_delayed(self):
        probe = ConnectionProbe(CHARACTER)
        probe.observe_requests(b"\x00\x00\x01")
        probe.observe_requests(REQUEST)
        self.assertEqual(probe.observe_reply(REPLY), (REPLY, False))

    def test_overlapping_request_makes_the_hold_ineligible(self):
        probe = self.armed()
        probe.observe_requests(REQUEST)
        self.assertEqual(probe.observe_reply(REPLY), (REPLY, False))

    def test_same_character_from_another_connection_does_not_arm_this_one(self):
        first = self.armed()
        second = ConnectionProbe(CHARACTER)
        self.assertEqual(second.observe_reply(REPLY), (REPLY, False))
        self.assertEqual(first.observe_reply(REPLY), (REPLY, True))


class LoopbackTest(unittest.IsolatedAsyncioTestCase):
    async def listener(self, handler):
        server = await asyncio.start_server(handler, LOOPBACK, 0)
        self.addAsyncCleanup(self.close_listener, server)
        return server.sockets[0].getsockname()[1]

    async def close_listener(self, server):
        server.close()
        await server.wait_closed()

    async def reply_then_wait_for_close(self, reader, writer):
        try:
            await reader.readexactly(len(REQUEST))
            writer.write(REPLY)
            await writer.drain()
            await reader.read()
        finally:
            writer.close()
            await writer.wait_closed()

    async def submit_to_relay(self, port):
        reader, writer = await asyncio.open_connection(LOOPBACK, port)
        try:
            writer.write(REQUEST)
            await writer.drain()
            return await asyncio.wait_for(reader.read(), 2)
        finally:
            writer.close()
            await writer.wait_closed()

    async def test_eof_before_reply_sends_no_reply_bytes(self):
        upstream = await self.listener(self.reply_then_wait_for_close)
        with tempfile.TemporaryDirectory() as folder:
            output = Path(folder) / "eof.json"
            fault = SingleEof("before", "before-reply", output)
            port = await self.listener(F1Relay(LOOPBACK, (LOOPBACK, upstream), CHARACTER, fault).connect)
            self.assertEqual(await self.submit_to_relay(port), b"")
            self.assertEqual(json.loads(output.read_text())["forwarded_reply_bytes"], 0)

    async def test_eof_after_reply_delivers_the_complete_reply_before_close(self):
        upstream = await self.listener(self.reply_then_wait_for_close)
        with tempfile.TemporaryDirectory() as folder:
            output = Path(folder) / "eof.json"
            fault = SingleEof("after", "after-reply", output)
            port = await self.listener(F1Relay(LOOPBACK, (LOOPBACK, upstream), CHARACTER, fault).connect)
            self.assertEqual(await self.submit_to_relay(port), REPLY)
            self.assertEqual(json.loads(output.read_text())["forwarded_reply_bytes"], len(REPLY))

    async def test_fresh_connection_after_eof_passes_through_unchanged(self):
        upstream = await self.listener(self.reply_then_wait_for_close)
        with tempfile.TemporaryDirectory() as folder:
            output = Path(folder) / "eof.json"
            fault = SingleEof("recovery", "before-reply", output)
            port = await self.listener(F1Relay(LOOPBACK, (LOOPBACK, upstream), CHARACTER, fault).connect)
            self.assertEqual(await self.submit_to_relay(port), b"")
            before = output.read_bytes()
            reader, writer = await asyncio.open_connection(LOOPBACK, port)
            try:
                writer.write(REQUEST)
                self.assertEqual(await asyncio.wait_for(reader.readexactly(len(REPLY)), 2), REPLY)
                self.assertEqual(output.read_bytes(), before)
            finally:
                writer.close()
                await writer.wait_closed()

    async def test_partial_reply_deadline_flushes_without_claiming_the_hold(self):
        continue_reply = asyncio.Event()
        completed = asyncio.Event()

        async def backend(reader, writer):
            try:
                await reader.readexactly(len(REQUEST))
                writer.write(REPLY[:11])
                await writer.drain()
                await continue_reply.wait()
                writer.write(REPLY[11:])
                await writer.drain()
                await reader.read()
            finally:
                writer.close()
                await writer.wait_closed()
                completed.set()

        upstream = await self.listener(backend)
        with tempfile.TemporaryDirectory() as folder:
            output = Path(folder) / "hold.json"
            hold = SingleHold("partial", 1200, output)
            port = await self.listener(F1Relay(LOOPBACK, (LOOPBACK, upstream), CHARACTER, hold).connect)
            reader, writer = await asyncio.open_connection(LOOPBACK, port)
            try:
                writer.write(REQUEST)
                self.assertEqual(await asyncio.wait_for(reader.readexactly(11), 0.7), REPLY[:11])
                continue_reply.set()
                self.assertEqual(await asyncio.wait_for(reader.readexactly(len(REPLY) - 11), 0.7), REPLY[11:])
                self.assertFalse(hold.claimed)
                self.assertFalse(output.exists())
            finally:
                continue_reply.set()
                writer.close()
                await writer.wait_closed()
                await asyncio.wait_for(completed.wait(), 2)

    async def test_one_success_is_held_and_forwarded_with_unchanged_bytes(self):
        requests = []
        completed = asyncio.Event()

        async def backend(reader, writer):
            try:
                requests.append(await reader.readexactly(len(FA_REQUEST)))
                writer.write(FA_TERMINAL)
                await writer.drain()
                requests.append(await reader.readexactly(len(REQUEST)))
                writer.write(REPLY[:11])
                await writer.drain()
                await asyncio.sleep(0.02)
                writer.write(REPLY[11:] + FA_TERMINAL)
                await writer.drain()
                requests.append(await reader.readexactly(len(REQUEST)))
                writer.write(REPLY)
                await writer.drain()
                await reader.read()
            finally:
                writer.close()
                await writer.wait_closed()
                completed.set()

        upstream = await self.listener(backend)
        with tempfile.TemporaryDirectory() as folder:
            output = Path(folder) / "hold.json"
            hold = SingleHold("loopback", 1200, output)
            relay = F1Relay(LOOPBACK, (LOOPBACK, upstream), CHARACTER, hold)
            port = await self.listener(relay.connect)
            reader, writer = await asyncio.open_connection(LOOPBACK, port)
            try:
                writer.write(FA_REQUEST)
                self.assertEqual(await asyncio.wait_for(reader.readexactly(len(FA_TERMINAL)), 2), FA_TERMINAL)
                writer.write(REQUEST[:4])
                await writer.drain()
                writer.write(REQUEST[4:])
                with self.assertRaises(TimeoutError):
                    await asyncio.wait_for(reader.readexactly(1), 0.15)
                self.assertEqual(
                    await asyncio.wait_for(reader.readexactly(len(REPLY) + len(FA_TERMINAL)), 2), REPLY + FA_TERMINAL
                )
                receipt = Hold(**json.loads(output.read_text(encoding="utf-8")))
                ticks = tuple(receipt.start_ns + offset * MS for offset in (-2200, -1200, -200, 800, 1800, 2800))
                result = delay_result(Capture("loopback", "original", "a" * 64, 0, ticks), receipt)
                self.assertEqual(result.state, "cadence_preserved")
                self.assertGreaterEqual(result.hold_ms, 1150)
                self.assertLessEqual(result.hold_ms, 1400)
                before = monotonic_ns()
                writer.write(REQUEST)
                self.assertEqual(await asyncio.wait_for(reader.readexactly(len(REPLY)), 0.5), REPLY)
                self.assertLess(monotonic_ns() - before, 500 * MS)
                self.assertEqual(receipt, Hold(**json.loads(output.read_text(encoding="utf-8"))))
                self.assertEqual(requests, [FA_REQUEST, REQUEST, REQUEST])
            finally:
                writer.close()
                await writer.wait_closed()
                await asyncio.wait_for(completed.wait(), 2)


if __name__ == "__main__":
    unittest.main()
