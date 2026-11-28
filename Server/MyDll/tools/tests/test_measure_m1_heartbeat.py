import json
import socket
import sys
import tempfile
import threading
import unittest
from dataclasses import asdict
from ipaddress import IPv4Address
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from measure_m1_heartbeat import Capture, Hold, baseline, capture_heartbeats, delay_result, focus_on_f1, grade_arm, verdict

MS = 1_000_000
DLL_A = "a" * 64
DLL_B = "b" * 64
SERVER_CODE = 0x1234
PACKET = bytes.fromhex("c1 10 01 00 34 12 00 00 00 00 00 00 00 00 00 00")


def trace(run, arm, millis):
    return Capture(run, arm, DLL_A if arm == "original" else DLL_B, SERVER_CODE, tuple(t * MS for t in millis))


class HeartbeatTest(unittest.TestCase):
    def test_udp_only_counts_expected_stock_marker_and_forwards_intact(self):
        host = "127.0.0.1"
        with (
            socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as observer,
            socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sender,
            socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as connect_server,
        ):
            observer.bind((host, 0))
            connect_server.bind((host, 0))
            connect_server.settimeout(2)
            sender.sendto(b"\xc1\x10\x01", observer.getsockname())
            sender.sendto(PACKET[:4] + b"\x00\x00" + PACKET[6:], observer.getsockname())
            sender.sendto(PACKET, observer.getsockname())
            result = []
            thread = threading.Thread(
                target=lambda: result.extend(
                    capture_heartbeats(observer, IPv4Address(host), connect_server.getsockname(), SERVER_CODE, 0.15)
                )
            )
            thread.start()
            forwarded, _ = connect_server.recvfrom(1024)
            thread.join(2)
            self.assertEqual(forwarded, PACKET)
            self.assertFalse(thread.is_alive())
            self.assertEqual(len(result), 1)

    def test_baseline_rejects_an_existing_missed_tick(self):
        control = trace("control", "original", [0, 1000, 2000, 4000, 5000, 6000])
        with self.assertRaisesRegex(ValueError, "unstable baseline"):
            baseline(control)

    def test_f1_window_keeps_both_bracketing_ticks(self):
        capture = trace("focus", "candidate", range(0, 18_001, 1000))
        hold = Hold("focus", 7500 * MS, 8700 * MS)
        self.assertEqual(focus_on_f1(capture, hold).ticks_ns, tuple(t * MS for t in range(2000, 14_001, 1000)))

    def test_immediate_f1_baseline_rejects_a_gap_crossing_the_window_boundary(self):
        ticks = [0, 1000, 3000, *range(4000, 16_001, 1000)]
        focused = focus_on_f1(trace("focus", "candidate", ticks), Hold("focus", 7500 * MS, 7500 * MS))
        with self.assertRaisesRegex(ValueError, "unstable baseline"):
            baseline(focused)

    def test_immediate_f1_window_ignores_gaps_that_end_before_it(self):
        ticks = [0, 2000, *range(3000, 21_001, 1000)]
        focused = focus_on_f1(trace("focus", "candidate", ticks), Hold("focus", 12_000 * MS, 12_000 * MS))
        self.assertEqual(baseline(focused)["ticks"], 11)

    def test_f1_window_rejects_a_trace_that_ends_before_the_right_boundary(self):
        capture = trace("focus", "candidate", range(0, 12_001, 1000))
        with self.assertRaisesRegex(ValueError, "does not bracket"):
            focus_on_f1(capture, Hold("focus", 7500 * MS, 7500 * MS))

    def test_f1_window_rejects_another_runs_reply(self):
        capture = trace("focus", "candidate", range(0, 15_001, 1000))
        with self.assertRaisesRegex(ValueError, "same run ID"):
            focus_on_f1(capture, Hold("other", 7500 * MS, 7500 * MS))

    def test_a_tick_during_hold_with_normal_gaps_preserves_cadence(self):
        trial = trace("a1", "original", [0, 1000, 2000, 3000, 4000, 5000])
        self.assertEqual(delay_result(trial, Hold("a1", 2500 * MS, 3700 * MS)).state, "cadence_preserved")

    def test_no_tick_until_reply_with_prompt_recovery_is_a_pause(self):
        trial = trace("b1", "candidate", [0, 1000, 2000, 3701, 4701, 5701])
        self.assertEqual(delay_result(trial, Hold("b1", 2500 * MS, 3700 * MS)).state, "paused_until_release")

    def test_a_delay_without_surrounding_control_is_inconclusive(self):
        trial = trace("b1", "candidate", [2000, 3701])
        self.assertEqual(delay_result(trial, Hold("b1", 2500 * MS, 3700 * MS)).state, "inconclusive")

    def test_foreign_hold_cannot_be_attributed_to_a_capture(self):
        trial = trace("b1", "candidate", [0, 1000, 2000, 3701, 4701, 5701])
        with self.assertRaisesRegex(ValueError, "run ID"):
            delay_result(trial, Hold("b2", 2500 * MS, 3700 * MS))

    def test_delayed_capture_cannot_reuse_baseline_from_another_dll(self):
        control = trace("control", "candidate", [0, 1000, 2000, 3000, 4000, 5000])
        trial = Capture("b1", "candidate", DLL_A, SERVER_CODE, control.ticks_ns)
        with tempfile.TemporaryDirectory() as folder:
            capture_path = Path(folder) / "capture.json"
            hold_path = Path(folder) / "hold.json"
            capture_path.write_text(json.dumps({"schema": "m1-heartbeat-v1", **asdict(trial)}), encoding="utf-8")
            hold_path.write_text(json.dumps(asdict(Hold("b1", 2500 * MS, 3700 * MS))), encoding="utf-8")
            with self.assertRaisesRegex(ValueError, "different arm, DLL hash, or server code"):
                grade_arm(control, "candidate", [[capture_path, hold_path]], set())

    def test_ab_requires_repeated_candidate_only_pause(self):
        self.assertEqual(
            verdict(["cadence_preserved"] * 2, ["paused_until_release"] * 2), "candidate_progress_blocked"
        )

    def test_pause_in_both_arms_is_inconclusive(self):
        self.assertEqual(verdict(["paused_until_release"] * 2, ["paused_until_release"] * 2), "inconclusive")

    def test_one_trial_cannot_decide(self):
        self.assertEqual(verdict(["cadence_preserved"], ["paused_until_release"]), "inconclusive")


if __name__ == "__main__":
    unittest.main()
