# BlackBox EDR Core

A C++17 automotive event data recorder that runs on a laptop. Capture an impact, interrupt a simulated flash write, then inspect the surviving record with Python. The demo uses synthetic acceleration data and runs without a board, sensor or MQTT broker.

The [BlackBox-EDR hardware project](https://github.com/Aadhitya-12007/BlackBox-EDR) runs on the STM32F407 board.

## Try a power cut

Use a C++17 compiler, CMake 3.20 or newer and Python 3.10 or newer. From a Linux, macOS or WSL shell, run

```sh
git clone https://github.com/Aadhitya-12007/blackbox-edr-core.git
cd blackbox-edr-core
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure

./build/edr demo normal.edr
./build/edr demo interrupted.edr --cut-after 915
./build/edr verify interrupted.edr
python3 tools/forensic_cli.py inspect normal.edr
python3 tools/forensic_cli.py waveform normal.edr normal.svg
```

Open `normal.svg` in a browser to see all three acceleration axes. Each demo attempts two writes and exports the latest valid record after restart. Choose fresh output filenames on repeat runs. Both CLIs protect existing files from overwrites.

| Second write | Expected result | Why |
| --- | --- | --- |
| Normal | Sequence 2 | Both records pass validation |
| `--cut-after 915` | Sequence 1 | The final marker byte is missing |
| `--cut-after 916` | Sequence 2 | All 916 bytes were written |
| `--flip-bit 800` | Sequence 1 | One bit in the second record changed |

**Windows** users can run the build commands in Visual Studio Developer PowerShell with Ninja installed. Add `-G Ninja` to the configure command, use `.\build\edr.exe` for the executable and `python` for Python. With the Visual Studio generator, build with `--config Release`, test with `-C Release` and use `.\build\Release\edr.exe`.

## Capture your own sample stream

```sh
./build/edr capture drive.csv event.edr --rate 100
python3 tools/forensic_cli.py inspect event.edr
python3 tools/forensic_cli.py replay event.edr > frames.jsonl
```

Supply three comma-separated integers per row in X, Y, Z order, each from −32768 to 32767 milli-g. The header `x_mg,y_mg,z_mg` is optional. The rate defaults to 100 Hz.

The detector needs 99 earlier samples. It triggers when the acceleration magnitude first exceeds 2.5 g, including gravity. It then collects 50 more samples and freezes the window. The CLI writes the first complete window and exits. A short stream or a missing trigger returns an error.

The [record format and recovery guide](docs/record-format.md) covers byte offsets, the state machine, timing assumptions and replay fields.

## Replay over MQTT

JSON Lines is the default output. For MQTT, start a broker on `127.0.0.1` and subscribe to `blackbox/edr/samples`. Install the optional client in a virtual environment and run

```sh
python3 -m pip install "paho-mqtt>=2.1,<3"
python3 tools/forensic_cli.py replay normal.edr --mqtt --port 1883 --speed 1
```

Each message carries a sample index, time relative to the trigger, three axes, the sequence number and a trigger flag. Use `--speed 1` for original timing or omit it for immediate replay. MQTT is opt-in and limited to loopback.

## Test and develop

CMake looks for GoogleTest 1.14 or newer and otherwise downloads a checksum-pinned release into the build directory. Use `-DBUILD_TESTING=OFF` to build the host CLI offline. Inspection, plotting and JSON replay use only the Python standard library.

```sh
python3 -m venv .venv
. .venv/bin/activate
python -m pip install -r requirements-dev.txt
python -m pytest -q tests
```

On Windows, activate with `.\.venv\Scripts\Activate.ps1`. For a different build location set `EDR_BIN` to the path of the compiled executable. The integration tests use a temporary loopback MQTT peer.

To run the sanitizer build on Linux with Clang or GCC, use

```sh
cmake -S . -B build-san -DEDR_SANITIZE=ON -DCMAKE_BUILD_TYPE=Debug
cmake --build build-san --parallel
ctest --test-dir build-san --output-on-failure
EDR_BIN="$PWD/build-san/edr" python -m pytest -q tests
```

[Host tests](https://github.com/Aadhitya-12007/blackbox-edr-core/actions/workflows/host-tests.yml) run on Linux with AddressSanitizer and UndefinedBehaviorSanitizer. MSVC supports the AddressSanitizer option with `RelWithDebInfo`. Tests cover all 7,328 single-bit changes in a representative record and every byte boundary of an interrupted append.

| Directory | Contents |
| --- | --- |
| [include/edr](include/edr) | Ring buffer, impact detector, record and flash interfaces |
| [src](src) | Binary codec, two-sector journal, SPI NOR simulator and host CLI |
| [tools](tools) | Python decoder, SVG plotter and telemetry replay |
| [tests](tests) | GoogleTest unit tests and pytest integration tests |

## Roadmap

- Simulate power loss during sector erase.
- Track flash wear across repeated events.
- Extend the journal to configurable sector counts.
- Add a file-backed flash image for recovery across processes.
- Test timestamp jitter and dropped samples.
- Compare trigger behavior with and without gravity compensation.

## Scope and license

This is an experimental host simulator. The BEDR v1 format is defined here. Compatibility with physical recorders has not been established. CRC-32/MPEG-2 detects accidental corruption and provides no authentication.

This standalone implementation was developed from a written feature brief with AI assistance from OpenAI Codex. It contains no imported board firmware, vendor SDK or starter-kit history. Dependencies are installed separately.

[MIT license](LICENSE) © 2026 Aadhitya-12007.
