# Contributing to LAN925x

Use a complete checkout, Python 3.10+ and a C++17 compiler. The checks
below use CMake 3.20+. Use `python` on Windows if that is the interpreter
name. For a multi-configuration generator add `--config Release` to the
build command and `-C Release` to CTest.

```sh
python3 scripts/check_repository.py
python3 scripts/check_promptset.py --next
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DLAN925X_BUILD_TESTS=ON -DLAN925X_BUILD_EXAMPLES=ON
cmake --build build --parallel 2
ctest --test-dir build --output-on-failure --no-tests=error
./build/lan925x_budget
git diff --check
```

The example should report 592 B and 640 B used on the LAN9253. The host
suite tests each model, invalid profiles, arithmetic overflow and exact
capacity boundaries. Add regressions for changed behavior and check package
allowlists when public headers or sources change. A successful host build
does not exercise the MCU or wiring.

For reference changes, follow the [PDF index](docs/reference/README.md).
For hardware evidence, use [the verification plan](docs/verification.md).
Describe the part, mode, affected contract, checks and remaining gaps with
each contribution. Keep the public support matrix and changelog in sync.
