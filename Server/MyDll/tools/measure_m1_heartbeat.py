import argparse
import hashlib
import json
import re
import socket
import sys
from bisect import bisect_left, bisect_right
from dataclasses import asdict, dataclass, replace
from ipaddress import IPv4Address
from pathlib import Path
from time import monotonic, monotonic_ns

ARMS = ("original", "candidate")
NS_PER_MS = 1_000_000
MIN_BASELINE_TICKS = 6
MIN_REPETITIONS = 2
MIN_GAP_MS, MAX_GAP_MS = 900, 1100
MIN_HOLD_MS, MAX_HOLD_MS = 1150, 1400
MAX_RECOVERY_MS = 200
MAX_CAPTURE_SECONDS = 120
FOCUS_MARGIN_MS = 5000

# Repack gs_protocol.h:894 and GameMain.cpp:1356–1384.
SERVER_INFO_HEADER = b"\xc1\x10\x01"
SERVER_INFO_SIZE = 16
SERVER_CODE_OFFSET = 4
SERVER_CODE_BYTES = 2


@dataclass(frozen=True)
class Capture:
    run_id: str
    arm: str
    dll_sha256: str
    server_code: int
    ticks_ns: tuple[int, ...]


@dataclass(frozen=True)
class Hold:
    run_id: str
    start_ns: int
    release_ns: int


@dataclass(frozen=True)
class DelayResult:
    run_id: str
    state: str
    hold_ms: float
    enclosed_ticks: int
    longest_gap_ms: float | None


@dataclass(frozen=True)
class ArmResult:
    baseline: dict[str, str | int | float]
    trials: list[DelayResult]


def is_server_info(packet: bytes, server_code: int) -> bool:
    end = SERVER_CODE_OFFSET + SERVER_CODE_BYTES
    return (
        len(packet) == SERVER_INFO_SIZE
        and packet.startswith(SERVER_INFO_HEADER)
        and int.from_bytes(packet[SERVER_CODE_OFFSET:end], "little") == server_code
    )


def capture_heartbeats(
    listener: socket.socket, guest: IPv4Address, forward_to: tuple[str, int], server_code: int, seconds: float
) -> tuple[int, ...]:
    peer_ip = str(guest)
    deadline = monotonic() + seconds
    ticks = []
    while (remaining := deadline - monotonic()) > 0:
        listener.settimeout(remaining)
        try:
            packet, peer = listener.recvfrom(SERVER_INFO_SIZE + 1)
        except TimeoutError:
            break
        timestamp = monotonic_ns()
        if peer[0] == peer_ip and peer != forward_to and is_server_info(packet, server_code):
            listener.sendto(packet, forward_to)
            ticks.append(timestamp)
    return tuple(ticks)


def gaps_ms(ticks_ns: tuple[int, ...]) -> tuple[float, ...]:
    return tuple((right - left) / NS_PER_MS for left, right in zip(ticks_ns, ticks_ns[1:]))


def normal_gaps(gaps: tuple[float, ...]) -> bool:
    return bool(gaps) and all(MIN_GAP_MS <= gap <= MAX_GAP_MS for gap in gaps)


def baseline(capture: Capture) -> dict[str, str | int | float]:
    gaps = gaps_ms(capture.ticks_ns)
    if len(capture.ticks_ns) < MIN_BASELINE_TICKS or not normal_gaps(gaps):
        raise ValueError(f"{capture.run_id}: unstable baseline; need six or more ticks with 900–1100 ms gaps")
    return {"run_id": capture.run_id, "arm": capture.arm, "dll_sha256": capture.dll_sha256,
             "ticks": len(capture.ticks_ns), "min_gap_ms": min(gaps), "max_gap_ms": max(gaps)}


def focus_on_f1(capture: Capture, hold: Hold) -> Capture:
    if capture.run_id != hold.run_id:
        raise ValueError("F1 and heartbeat capture must have the same run ID")
    if not all(type(t) is int for t in (hold.start_ns, hold.release_ns)) or not 0 <= hold.start_ns <= hold.release_ns:
        raise ValueError("F1 needs ordered monotonic nanosecond timestamps")
    margin = FOCUS_MARGIN_MS * NS_PER_MS
    ticks = capture.ticks_ns
    first = bisect_right(ticks, hold.start_ns - margin) - 1
    last = bisect_left(ticks, hold.release_ns + margin)
    if first < 0 or last == len(ticks):
        raise ValueError(f"{capture.run_id}: full trace does not bracket the preregistered F1 window")
    return replace(capture, ticks_ns=ticks[first:last + 1])


def write_focused_capture(args: argparse.Namespace) -> dict[str, object]:
    full = load_capture(args.capture)
    hold = Hold(**json.loads(args.f1.read_text(encoding="utf-8")))
    focused = focus_on_f1(full, hold)
    with args.output.open("x", encoding="utf-8") as stream:
        json.dump({"schema": "m1-heartbeat-v1", **asdict(focused)}, stream)
        stream.write("\n")
    return {"run_id": focused.run_id, "margin_ms": FOCUS_MARGIN_MS, "raw_ticks": len(full.ticks_ns),
            "focused_ticks": len(focused.ticks_ns), "output": str(args.output)}


def delay_result(capture: Capture, hold: Hold) -> DelayResult:
    if capture.run_id != hold.run_id:
        raise ValueError("hold and heartbeat capture must have the same run ID")
    if not all(type(t) is int for t in (hold.start_ns, hold.release_ns)) or not 0 <= hold.start_ns < hold.release_ns:
        raise ValueError("hold needs ordered monotonic nanosecond timestamps")
    before = tuple(t for t in capture.ticks_ns if t < hold.start_ns)
    during = tuple(t for t in capture.ticks_ns if hold.start_ns <= t < hold.release_ns)
    after = tuple(t for t in capture.ticks_ns if hold.release_ns <= t)
    hold_ms = (hold.release_ns - hold.start_ns) / NS_PER_MS
    crossing = gaps_ms(before[-1:] + during + after[:1])
    state = "inconclusive"
    if MIN_HOLD_MS <= hold_ms <= MAX_HOLD_MS and normal_gaps(gaps_ms(before)) and normal_gaps(gaps_ms(after)):
        if during and normal_gaps(crossing):
            state = "cadence_preserved"
        elif not during and (hold.start_ns - before[-1]) / NS_PER_MS <= MAX_GAP_MS:
            recovery_ms = (after[0] - hold.release_ns) / NS_PER_MS
            if recovery_ms <= MAX_RECOVERY_MS:
                state = "paused_until_release"
    return DelayResult(capture.run_id, state, hold_ms, len(during), max(crossing, default=None))


def verdict(original: list[str], candidate: list[str]) -> str:
    if min(len(original), len(candidate)) < MIN_REPETITIONS or set(original) != {"cadence_preserved"}:
        return "inconclusive"
    if set(candidate) == {"paused_until_release"}:
        return "candidate_progress_blocked"
    if set(candidate) == {"cadence_preserved"}:
        return "blocking_not_observed"
    return "inconclusive"


def load_capture(path: Path) -> Capture:
    raw = json.loads(path.read_text(encoding="utf-8"))
    if raw.pop("schema") != "m1-heartbeat-v1":
        raise ValueError(f"{path}: unrecognized heartbeat schema")
    raw["ticks_ns"] = tuple(raw["ticks_ns"])
    capture = Capture(**raw)
    if not capture.run_id or capture.arm not in ARMS or not re.fullmatch(r"[a-f0-9]{64}", capture.dll_sha256):
        raise ValueError(f"{path}: missing run identity or DLL pin")
    if not 0 <= capture.server_code <= 0xFFFF or any(type(t) is not int or t < 0 for t in capture.ticks_ns):
        raise ValueError(f"{path}: invalid server code or timestamp")
    if tuple(sorted(set(capture.ticks_ns))) != capture.ticks_ns:
        raise ValueError(f"{path}: ticks must be strictly increasing")
    return capture


def grade_arm(control: Capture, arm: str, trials: list[list[Path]], seen: set[str]) -> ArmResult:
    if control.arm != arm or control.run_id in seen:
        raise ValueError(f"expected a fresh {arm} baseline")
    seen.add(control.run_id)
    baseline_result = baseline(control)
    results = []
    for capture_path, hold_path in trials:
        capture = load_capture(capture_path)
        hold = Hold(**json.loads(hold_path.read_text(encoding="utf-8")))
        observed = (capture.arm, capture.dll_sha256, capture.server_code)
        if capture.run_id in seen or observed != (control.arm, control.dll_sha256, control.server_code):
            raise ValueError(f"{capture.run_id}: repeated run ID or different arm, DLL hash, or server code")
        seen.add(capture.run_id)
        results.append(delay_result(capture, hold))
    return ArmResult(baseline_result, results)


def compare(args: argparse.Namespace) -> dict[str, object]:
    original, candidate = load_capture(args.original_base), load_capture(args.candidate_base)
    if original.server_code != candidate.server_code or original.dll_sha256 == candidate.dll_sha256:
        raise ValueError("A/B needs the same server code and two different DLL hashes")
    seen: set[str] = set()
    left = grade_arm(original, "original", args.original_delay, seen)
    right = grade_arm(candidate, "candidate", args.candidate_delay, seen)
    outcome = verdict([trial.state for trial in left.trials], [trial.state for trial in right.trials])
    return {"timing_verdict": outcome, "original": asdict(left), "candidate": asdict(right)}


def record(args: argparse.Namespace) -> dict[str, object]:
    for ip in (args.bind, args.guest):
        if not ip.is_private or ip.is_unspecified or ip.is_multicast:
            raise ValueError("recording requires explicit private IPv4 addresses")
    listen, forward_to = (str(args.bind), args.listen), (str(args.guest), args.forward)
    if listen == forward_to or not all(1024 <= port <= 65535 for _, port in (listen, forward_to)):
        raise ValueError("listen and forward endpoints must be different, non-privileged UDP ports")
    if not 1 <= args.seconds <= MAX_CAPTURE_SECONDS or not 0 <= args.server_code <= 0xFFFF or not args.run_id:
        raise ValueError("invalid seconds, run ID, or server code")
    digest = hashlib.sha256(args.dll_readback.read_bytes()).hexdigest()
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as listener:
        listener.bind(listen)
        with args.output.open("x", encoding="utf-8") as stream:
            print(json.dumps({"status": "ready", "run_id": args.run_id}), file=sys.stderr, flush=True)
            ticks = capture_heartbeats(listener, args.guest, forward_to, args.server_code, args.seconds)
            capture = Capture(args.run_id, args.arm, digest, args.server_code, ticks)
            json.dump({"schema": "m1-heartbeat-v1", **asdict(capture)}, stream)
            stream.write("\n")
    return {"run_id": args.run_id, "dll_sha256": digest, "ticks": len(ticks), "output": str(args.output)}


def main() -> int:
    parser = argparse.ArgumentParser(description="Record and compare isolated M1 GameServer heartbeat timing.")
    commands = parser.add_subparsers(dest="command", required=True)
    recorder = commands.add_parser("record")
    recorder.add_argument("--bind", required=True, type=IPv4Address)
    recorder.add_argument("--guest", required=True, type=IPv4Address)
    for name in ("listen", "forward", "seconds"):
        recorder.add_argument(f"--{name}", required=True, type=int)
    recorder.add_argument("--server-code", required=True, type=lambda value: int(value, 0))
    recorder.add_argument("--arm", required=True, choices=ARMS)
    recorder.add_argument("--run-id", required=True)
    recorder.add_argument("--dll-readback", required=True, type=Path)
    recorder.add_argument("--output", required=True, type=Path)
    commands.add_parser("check-baseline").add_argument("capture", type=Path)
    focus = commands.add_parser("focus", help="Keep every gap intersecting the fixed ±5 s F1 window.")
    focus.add_argument("capture", type=Path)
    focus.add_argument("f1", type=Path)
    focus.add_argument("output", type=Path)
    grader = commands.add_parser("compare")
    for arm in ARMS:
        grader.add_argument(f"--{arm}-base", required=True, type=Path)
        grader.add_argument(f"--{arm}-delay", required=True, nargs=2, action="append", type=Path,
                            metavar=("CAPTURE", "HOLD"))
    args = parser.parse_args()
    try:
        if args.command == "record":
            result = record(args)
        elif args.command == "check-baseline":
            result = baseline(load_capture(args.capture))
        elif args.command == "focus":
            result = write_focused_capture(args)
        else:
            result = compare(args)
    except (OSError, ValueError, TypeError, KeyError, AttributeError) as exc:
        parser.exit(2, f"error: {exc}\n")
    print(json.dumps(result, indent=2))
    return 3 if result.get("timing_verdict") == "inconclusive" else 0


if __name__ == "__main__":
    raise SystemExit(main())
