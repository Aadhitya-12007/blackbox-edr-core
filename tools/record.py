"""Read the fixed-size BEDR v1 envelope without depending on the C++ library."""

from dataclasses import dataclass
from math import hypot
from pathlib import Path
from struct import Struct

HEADER = Struct("<4sBBHI")
SAMPLE = Struct("<hhh")
CHECK = Struct("<I")
COUNT = 150
SIZE = HEADER.size + COUNT * SAMPLE.size + CHECK.size


def crc32_mpeg2(data: bytes) -> int:
    crc = 0xFFFFFFFF
    for byte in data:
        crc ^= byte << 24
        for _ in range(8):
            high = crc & 0x80000000
            crc = (crc << 1) & 0xFFFFFFFF
            if high:
                crc ^= 0x04C11DB7
    return crc


@dataclass(frozen=True)
class Record:
    sequence: int
    rate_hz: int
    trigger: int
    samples: tuple[tuple[int, int, int], ...]

    def time_ms(self, index: int) -> float:
        return (index - self.trigger) * 1000 / self.rate_hz

    def summary(self) -> dict:
        magnitudes = [hypot(*sample) / 1000 for sample in self.samples]
        peak = magnitudes.index(max(magnitudes))
        return {
            "sequence": self.sequence,
            "rate_hz": self.rate_hz,
            "samples": len(self.samples),
            "trigger_index": self.trigger,
            "peak_index": peak,
            "peak_g": round(magnitudes[peak], 6),
            "peak_ms": round(self.time_ms(peak), 6),
            "axis_range_mg": {
                name: [min(axis), max(axis)]
                for name, axis in zip("xyz", zip(*self.samples))
            },
        }

    def frames(self):
        for i, (x, y, z) in enumerate(self.samples):
            yield {
                "sequence": self.sequence,
                "index": i,
                "time_ms": round(self.time_ms(i), 6),
                "trigger": i == self.trigger,
                "x_mg": x,
                "y_mg": y,
                "z_mg": z,
            }


def read_record(path: Path) -> Record:
    with path.open("rb") as stream:
        raw = stream.read(SIZE + 1)
    if len(raw) != SIZE:
        raise ValueError(f"expected exactly {SIZE} bytes")
    payload = raw[:-CHECK.size]
    if crc32_mpeg2(payload) != CHECK.unpack_from(raw, len(payload))[0]:
        raise ValueError("CRC mismatch")
    magic, version, trigger, rate, sequence = HEADER.unpack_from(payload)
    if (magic, version, trigger) != (b"BEDR", 1, 99) or rate == 0:
        raise ValueError("invalid or unsupported BEDR header")
    samples = tuple(SAMPLE.iter_unpack(payload[HEADER.size:]))
    return Record(sequence, rate, trigger, samples)
