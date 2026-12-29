# Contributing to LAN925x

Use a complete checkout, Python 3.10+ and a C++17 compiler. The checks
below use CMake 3.20+. Use `python` on Windows if that is the interpreter
name. For a multi-configuration generator add `--config Release` to the
build command and `-C Release` to CTest.

```sh
python3 scripts/check_repository.py
python3 tests/test_repository.py
python3 scripts/check_promptset.py --next
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_STANDARD=17 -DCMAKE_CXX_EXTENSIONS=OFF -DLAN925X_BUILD_TESTS=ON -DLAN925X_BUILD_EXAMPLES=ON
cmake --build build --parallel 2
ctest --test-dir build --output-on-failure --no-tests=error
./build/lan925x_budget
git diff --check
```

The example should report 592 B and 640 B used on the LAN9253. The host
suite checks each public header, all part selections, arithmetic overflow,
capacity boundaries and simulated measurement handoff. Run the
[external clients](examples/README.md) when changing the API or build.
See [CI](.github/workflows/ci.yml) for the strict compiler flags and Clang
sanitizer run. Repeat the host suite with `-DLAN925X_ENABLE_ALL=ON`.
Declare future `LAN925X_ENABLE_<NAME>` options before feature collection
in the root CMake file. This prefix is reserved for library features.
The switch overrides individual choices for the build without rewriting
their cache values. Generate the public API locally with `doxygen Doxyfile`.

## Standalone acceptance

Use GCC, GNU nm, Ninja and CMake/CTest 3.21+ for the
[standalone check](scripts/check_standalone.py). Give each configuration
a separate fresh directory. Run these sequentially so compilation does
not compete with the time-limited replay tests.

```sh
python3 scripts/check_standalone.py host build/release
python3 scripts/check_standalone.py host build/options --all
python3 scripts/check_standalone.py host build/ubsan --all --sanitize
python3 scripts/check_standalone.py packages ../standalone-packages --idf-python /path/to/idf/python
python3 scripts/check_standalone.py packages ../standalone-options --all --idf-python /path/to/idf/python
```

The host runs compile each public header alone and run the complete
suite, including the two-controller faults and simulated console.
`--all` enables all library options and console maintenance for this check.
`--sanitize` selects Debug with trapping UBSan. Each run compares
`results.xml` with the [inventory](docs/reference/chip-inventory.json).
Filter `coverage.csv` by part and status. The default profile marks
optional rows `open`. The all-feature run resolves them using the named
tests or records a board, peer or silicon exclusion disposition. A register
with every bit reserved counts as excluded on that part.
The all-feature `coverage.csv` lists applicable operations and bench case
numbers. The [handoff](docs/reports/prompt_64.md#bench-measurements)
describes the measurement question for each case.
Release also checks the unstripped archive for unexpected code, imports
and writable storage. Review unfamiliar compiler helpers and weak or GNU
unique objects before changing the allowlist.

The packages command needs the packers below. Use an output directory
outside the checkout. The IDF interpreter defaults to the current Python.
Both extractions build the exported CMake target and the direct source
consumer. Use `--generator "MinGW Makefiles"` on Windows if needed.
Compiler dependencies must include the extracted library sources,
public headers and consumer entry point and stay outside the checkout.
A separate [client](tests/standalone_client.cpp) checks the
workspace sizes and startup with no port, including Beckhoff SPI with `--all`.
Its disabled build
receives no library headers or objects. These are host checks only.

## Metadata and packages

Maintain the package version in `library.json`. Match it in
`idf_component.yml`, the README and the changelog, then run
`python3 scripts/generate_version.py`. Check in the resulting header.
Consumers compile without Python or a Git checkout. Keep
[the source list](cmake/LAN925xSources.cmake) and both export lists current.

The following optional checks need PlatformIO Core and the ESP-IDF Python
environment respectively. Each creates a new directory. The script runs the
packer on a temporary copy containing deliberately unlisted files and checks
the archive against the intended inventory before writing the extracted files.
On Windows with managed PlatformIO use [`scripts\pio.cmd`](scripts/pio.cmd)
in place of `pio`. The package check prefers the same managed executable
when installed. Keep different PlatformIO Core versions in separate tool
directories to avoid replacing each other's build tools.

```sh
python3 scripts/check_package.py platformio build-pio
pio run -d build-pio/examples/consumer -e native
build-pio/examples/consumer/.pio/build/native/program

# In the activated ESP-IDF v6.1.1 environment
python scripts/check_package.py esp-idf build-component
python scripts/build_idf_examples.py build-component build-idf-apps
```

Add ESP32-S3 configurations to [the build list](scripts/build_idf_examples.py).
It copies the packaged consumer and checkout-only [bring-up app](examples/esp_idf_bringup/README.md)
to separate trees and links each against the verified component.
Use a fresh short output path on Windows.

The [verification record](docs/verification.md) separates offline calculations,
target compilation and evidence from a physical device.

For reference changes, follow the [PDF index](docs/reference/README.md).
Keep a Microchip PDF's ID, URL, edition and usage note together in the
manifest and index. Check the original diagrams and verify the optional
cache with `python3 scripts/fetch_references.py --verify` after downloading
the collection. Link external GitHub source files at a full commit SHA.
The repository check validates local headings, source pin format and PDF
page bounds offline. Review the external content separately.

For hardware evidence, use [the verification plan](docs/verification.md).
Describe the part, mode, affected contract, checks and remaining gaps with
each contribution. Keep the public support matrix and changelog in sync.
