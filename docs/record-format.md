# BEDR record format, version 1

A file contains exactly one 916-byte record. Every multi-byte field is little-endian. Integer fields have no alignment padding. The wire format is independent of the host compiler's struct layout.

| Byte offset | Bytes | Encoding | Meaning |
| ---: | ---: | --- | --- |
| 0 | 4 | ASCII | `BEDR`, also the journal commit marker |
| 4 | 1 | uint8 | Version, always 1 |
| 5 | 1 | uint8 | Trigger index, always 99 |
| 6 | 2 | uint16 | Samples per second, 1 to 65535 |
| 8 | 4 | uint32 | Sequence number |
| 12 | 900 | 150 × 3 × int16 | Chronological X, Y, Z in milli-g |
| 912 | 4 | uint32 | CRC-32/MPEG-2 of bytes 0 through 911 |

Sample `i` starts at byte `12 + 6*i`. Its time in milliseconds relative to the trigger is `1000*(i - 99)/rate_hz`. At 100 Hz, samples 0 and 149 fall at −990 ms and +500 ms. There is no wall-clock timestamp or vehicle identifier.

## Capture rules

1. **Armed.** Keep a fixed ring of the latest 150 samples. Ignore early shocks until 99 earlier samples are available. Starting at sample 100, trigger when `x² + y² + z² > 2500²` in milli-g units. The detector includes gravity and uses 64-bit arithmetic.
2. **Capturing.** Keep the next 50 samples. Further shocks do not move the trigger.
3. **Ready.** Freeze the complete window until `reset()`. Reset clears the history and returns the detector to its warm-up period.

The reader checks the envelope, rate and checksum. It does not infer a real collision or attempt to detect a forged signal.

## Integrity check

The [CRC catalogue entry for CRC-32/MPEG-2](https://reveng.sourceforge.io/crc-catalogue/17plus.htm#crc.cat.crc-32-mpeg-2) specifies polynomial `0x04C11DB7`, initial register `0xFFFFFFFF`, no input or output reflection and final XOR `0`. ASCII `123456789` gives `0x0376E6E7`. Python's default `zlib.crc32` uses a different convention.

CRC detects accidental corruption. Anyone who changes the data can recompute it. This format provides no authentication or proof of origin.

## Recovery after a power cut

The simulated device has two 4 KiB sectors and 256-byte pages. Only the first 916 bytes of each sector hold a record. Programming can only clear bits. An erase restores the sector to `0xFF`.

The journal validates both sectors and chooses the greatest valid sequence number. Appending requires a strictly greater number. Sequence rollover is unsupported. The writer erases the other sector, leaving the current valid slot untouched.

| Program command | Sector offsets, inclusive | Bytes |
| --- | --- | ---: |
| 1 | 4–255 | 252 |
| 2 | 256–511 | 256 |
| 3 | 512–767 | 256 |
| 4 | 768–915 | 148 |
| 5 | 0–3 | 4 |

The last command writes `BEDR`. None of its four bytes is `0xFF`, so a partially written marker cannot match. A restart scans both sectors again, with no in-memory index needed.

`cut_after(N)` allows N programmed bytes across commands and fails before the next byte. It excludes erases. At N = 916 the entire record fits. A power cycle clears the remaining fault budget and preserves the memory contents and elapsed virtual time.

The default model charges 45,000 µs per sector erase and 700 µs per issued page program, including an interrupted command. A complete append costs 48,500 µs. Reads take zero virtual time. The simulator models atomic erases and byte-level interruption of programming. It omits wear, bus timing and electrical behavior.

## Replay

The Python CLI emits one JSON object per sample in chronological order. Each MQTT payload has the same schema. For the second demo event, sample 99 is

```json
{"sequence":2,"index":99,"time_ms":0.0,"trigger":true,"x_mg":4100,"y_mg":-600,"z_mg":1100}
```

MQTT uses the local IPv4 loopback interface, topic `blackbox/edr/samples`, QoS 1 and no retained messages. A subscriber should tolerate duplicates. Within one replay, `sequence` and `index` identify a frame. A new demo starts its sequence numbers over.
