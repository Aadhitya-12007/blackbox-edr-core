"""Black-box tests against the compiled host CLI and the independent Python reader."""

from concurrent.futures import ThreadPoolExecutor
import json
import os
from pathlib import Path
import socket
import subprocess
import sys
import xml.etree.ElementTree as ET

import pytest

ROOT = Path(__file__).resolve().parents[1]
DEFAULT = ROOT / "build" / ("edr.exe" if os.name == "nt" else "edr")
HOST = Path(os.environ.get("EDR_BIN", DEFAULT)).resolve()
PYTHON = (sys.executable, ROOT / "tools" / "forensic_cli.py")


def run(*args, ok=True):
    result = subprocess.run(args, timeout=20, capture_output=True, text=True)
    if ok:
        assert result.returncode == 0, result.stderr
    else:
        assert result.returncode in (1, 2), result
        assert "Traceback" not in result.stderr
    return result


@pytest.fixture
def record(tmp_path):
    output = tmp_path / "event.edr"
    run(HOST, "demo", output)
    return output


def test_cross_language_summary(record):
    assert record.stat().st_size == 916
    assert "crc=ok sequence=2" in run(HOST, "verify", record).stdout
    summary = json.loads(run(*PYTHON, "inspect", record).stdout)
    assert summary["axis_range_mg"]["x"] == [-1800, 4100]
    assert summary["sequence"] == 2
    assert summary["peak_index"] == summary["trigger_index"] == 99
    assert summary["peak_g"] == pytest.approx(4.28719)
    assert summary["peak_ms"] == 0


@pytest.mark.parametrize("flag,value,sequence", [
    ("--cut-after", "0", 1), ("--cut-after", "253", 1),
    ("--cut-after", "915", 1), ("--cut-after", "916", 2),
    ("--flip-bit", "0", 1), ("--flip-bit", "7327", 1),
])
def test_fault_recovery(tmp_path, flag, value, sequence):
    output = tmp_path / "recovered.edr"
    run(HOST, "demo", output, flag, value)
    assert json.loads(run(*PYTHON, "inspect", output).stdout)["sequence"] == sequence


@pytest.mark.parametrize("option,value", [
    ("--cut-after", "-1"), ("--cut-after", "917"), ("--flip-bit", "7328"),
    ("--flip-bit", "1.2"), ("--unknown", "5"),
])
def test_invalid_fault_leaves_no_output(tmp_path, option, value):
    output = tmp_path / "bad.edr"
    run(HOST, "demo", output, option, value, ok=False)
    assert not output.exists()


@pytest.mark.parametrize("damage", ["short", "extra", "one_bit"])
def test_damage_is_rejected_by_both_readers(record, damage):
    data = bytearray(record.read_bytes())
    if damage == "short":
        data.pop()
    elif damage == "extra":
        data.append(0)
    else:
        data[173] ^= 0x80
    record.write_bytes(data)
    run(HOST, "verify", record, ok=False)
    run(*PYTHON, "inspect", record, ok=False)
    assert not run(*PYTHON, "replay", record, ok=False).stdout


def test_csv_threshold_and_timing(tmp_path):
    csv = tmp_path / "drive.csv"
    output = tmp_path / "captured.edr"
    csv.write_text("x_mg,y_mg,z_mg\n" + "0,0,1000\n" * 100 +
                   "-1500,2000,0\n-1500,2000,1\n" + "0,12,1000\n" * 50)
    run(HOST, "capture", csv, output, "--rate", "200")
    frames = [json.loads(line) for line in run(*PYTHON, "replay", output).stdout.splitlines()]
    assert len(frames) == 150
    assert frames[0]["time_ms"] == -495
    assert frames[98]["z_mg"] == 0
    assert frames[99] == {"index": 99, "sequence": 1, "time_ms": 0, "trigger": True,
                          "x_mg": -1500, "y_mg": 2000, "z_mg": 1}
    assert frames[-1]["time_ms"] == 250
    assert sum(frame["trigger"] for frame in frames) == 1


@pytest.mark.parametrize("row", ["0,1", "1,2,3,4", "32768,0,0", "1,2,a", "0,0,1000"])
def test_invalid_or_short_csv(tmp_path, row):
    csv = tmp_path / "input.csv"
    output = tmp_path / "missing.edr"
    csv.write_text(row)
    result = run(HOST, "capture", csv, output, ok=False)
    assert ("complete capture" if row == "0,0,1000" else "CSV row 1") in result.stderr
    assert not output.exists()


def test_waveform_and_exclusive_output(record, tmp_path):
    path = tmp_path / "plot.svg"
    run(*PYTHON, "waveform", record, path)
    root = ET.parse(path).getroot()
    traces = root.findall(".//{http://www.w3.org/2000/svg}polyline")
    assert len(traces) == 3
    assert all(len(trace.get("points").split()) == 150 for trace in traces)
    assert "Trigger" in "".join(root.itertext())
    original = record.read_bytes()
    run(HOST, "demo", record, "--flip-bit", "1", ok=False)
    run(*PYTHON, "waveform", record, record, ok=False)
    assert record.read_bytes() == original


@pytest.mark.parametrize("args", [("--speed", "nan"), ("--speed", "-1"), ("--port", "1883")])
def test_bad_replay_arguments(record, args):
    assert not run(*PYTHON, "replay", record, *args, ok=False).stdout


def read_packet(stream):
    """Read one MQTT control byte and its variable-length payload from loopback."""
    header = stream.read(1)
    assert header, "publisher disconnected"
    length = 0
    for shift in range(0, 28, 7):
        octet = stream.read(1)[0]
        length |= (octet & 0x7f) << shift
        if not octet & 0x80:
            payload = stream.read(length)
            assert len(payload) == length
            return header[0], payload
    raise AssertionError("invalid MQTT packet length")


def receive_frames(listener):
    # Minimal local MQTT 3.1.1 test peer. Only CONNECT and QoS 1 PUBLISH are needed.
    connection, _ = listener.accept()
    with connection, connection.makefile("rb") as stream:
        connection.settimeout(8)
        assert read_packet(stream)[0] == 0x10
        connection.sendall(b"\x20\x02\x00\x00")
        frames = []
        for _ in range(150):
            header, data = read_packet(stream)
            assert header == 0x32
            end = 2 + int.from_bytes(data[:2], "big")
            assert data[2:end] == b"blackbox/edr/samples"
            frames.append(json.loads(data[end + 2:]))
            connection.sendall(b"\x40\x02" + data[end:end + 2])
        assert read_packet(stream)[0] == 0xe0
        return frames


def test_local_mqtt_matches_json_lines(record):
    expected = [json.loads(line) for line in run(*PYTHON, "replay", record).stdout.splitlines()]
    with socket.socket() as listener, ThreadPoolExecutor(max_workers=1) as pool:
        listener.settimeout(8)
        listener.bind(("127.0.0.1", 0))
        listener.listen(1)
        port = str(listener.getsockname()[1])
        receiver = pool.submit(receive_frames, listener)
        sent = run(*PYTHON, "replay", record, "--mqtt", "--port", port, "--speed", "100")
        assert sent.stdout == ""
        assert receiver.result(timeout=10) == expected
