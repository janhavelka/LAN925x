# Prompt 1 — Verify silicon profiles and host interfaces

Status: COMPLETE
Revision: 8d3be307b6c8ed5cb7ce06c81a04ddee59a7d4b4
Output: profile-matrix
Checks: PASS

## Evidence

The revision is the inspected base. The tested working changes add the
[profile matrix and revision policy](../host-probe.md), typed [register
catalog](../reference/register-catalog.md) and [selector tests](../../tests/test_registers.cpp).
The source comparison used the [primary editions](../reference/README.md),
[pin conflicts, reset and EEPROM review](../hardware.md), [part and mode
comparison](../device-support.md) and [implementation survey](../reference/issue-review.md).
The [owner contract](../architecture.md) keeps the board and application separate.

The five supported host combinations use four-wire Microchip SPI, external
EEPROM and default dummy counts. A declaration requires an exact host
revision. No physical silicon revision is selected or qualified. The
scripted matrix pins the low half to `0x1234` and rejects mismatches.
A real profile needs an independently established revision and board limits.
Direct core access and the disputed upper compatibility FIFO range remain closed.

GCC C++17 Release and Debug host tests passed, including profile arithmetic,
indexed register routes, unsupported combinations, effects and a scripted
revision mismatch. The native budget example returned 592 and 640 bytes.
All public headers compiled in isolation. No board, master or external
firmware participated.

The work was published as `57cf49545103709a176a95f40da19b06da3f8b51`.
[Hosted CI run 50837267957](https://github.com/janhavelka/LAN925x/actions/runs/50837267957)
passed GCC and Clang host tests, the PlatformIO and CMake package
consumers and the ESP32-S3 component build for that commit. A later
audit aligned the stage objective with this evidence. The stage defines
the exact-revision policy. Each board identifies its fitted revision
before [fixture admission](../prompts/55_fixture-admission.md).
