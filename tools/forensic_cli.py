"""Inspect BEDR files, draw waveforms and replay the recorded stream."""

import argparse
from contextlib import contextmanager, nullcontext
import json
import math
from pathlib import Path
import sys
import threading
import time

from record import read_record
from waveform import waveform

TOPIC = "blackbox/edr/samples"


@contextmanager
def local_publisher(port: int):
    try:
        import paho.mqtt.client as mqtt
    except ImportError as exc:
        raise RuntimeError("install paho-mqtt 2.x to enable --mqtt") from exc

    connected = threading.Event()
    client = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2, reconnect_on_failure=False)
    client.connect_timeout = 5

    def on_connect(_client, _userdata, _flags, reason, _properties):
        if not reason.is_failure:
            connected.set()

    def send(payload):
        info = client.publish(TOPIC, payload, qos=1, retain=False)
        if info.rc != mqtt.MQTT_ERR_SUCCESS:
            raise RuntimeError(mqtt.error_string(info.rc))
        info.wait_for_publish(timeout=5)
        if not info.is_published():
            raise TimeoutError("MQTT acknowledgement timed out")

    client.on_connect = on_connect
    client.connect("127.0.0.1", port, keepalive=30)
    client.loop_start()
    try:
        if not connected.wait(timeout=5):
            raise TimeoutError("local broker did not accept the connection")
        yield send
    finally:
        client.disconnect()
        client.loop_stop()


def replay(record, args):
    destination = local_publisher(args.port) if args.mqtt else nullcontext(print)
    with destination as send:
        start = time.monotonic()
        for frame in record.frames():
            if args.speed:
                target = start + (frame["index"] / record.rate_hz) / args.speed
                time.sleep(max(0, target - time.monotonic()))
            send(json.dumps(frame, separators=(",", ":")))


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    for name, help_text in [
        ("inspect", "validate and summarize a record as JSON"),
        ("waveform", "draw a three-axis SVG waveform"),
        ("replay", "write JSON Lines to stdout or publish to a local MQTT broker"),
    ]:
        command = commands.add_parser(name, help=help_text)
        command.add_argument("input", type=Path)
        if name == "waveform":
            command.add_argument("output", type=Path)
        if name == "replay":
            command.add_argument("--mqtt", action="store_true", help=f"publish to {TOPIC} on loopback")
            command.add_argument("--port", type=int, help="MQTT port (default 1883)")
            command.add_argument("--speed", type=float, default=0,
                                 help="playback multiplier, 0 for immediate output, 1 for real time")
    args = parser.parse_args(argv)
    if args.command == "replay":
        if not math.isfinite(args.speed) or args.speed < 0:
            parser.error("--speed must be finite and nonnegative")
        if args.port is not None and (not args.mqtt or not 1 <= args.port <= 65535):
            parser.error("--port requires --mqtt and a port in 1..65535")
        args.port = args.port or 1883
    try:
        record = read_record(args.input)
        if args.command == "inspect":
            print(json.dumps(record.summary(), indent=2))
        elif args.command == "waveform":
            with args.output.open("x", encoding="utf-8") as output:
                output.write(waveform(record))
        else:
            replay(record, args)
    except (OSError, ValueError, RuntimeError, OverflowError) as error:
        print(f"edr: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
