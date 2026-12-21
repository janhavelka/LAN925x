# Prompt 2 — Add bounded SPI transport and read-only discovery

Status: COMPLETE
Revision: 8d3be307b6c8ed5cb7ce06c81a04ddee59a7d4b4
Output: discovery
Checks: PASS

## Evidence

The revision is the inspected base. The tested working changes add
[`SpiPort` and `SpiProfile`](../../include/LAN925x/HostProbe.h),
[`hostReadBytes` and `probeHost`](../../src/HostProbe.cpp), [scripted
tests](../../tests/test_host_probe.cpp), [callback and transcript guide](../host-probe.md)
and [clock budget](../spi.md). Source lists, package allowlists and the
offline consumer include the new code.

GCC C++17 Release and Debug suites passed. Tests compare all TX bytes,
including termination, length and dummy bytes. They exercise the five
declared model and PDI combinations, SPI modes 0 and 3, 20 and 40 MHz
examples, the 30 MHz transition and an 80 MHz framing case. They cover
an ignored first CS, stuck input, byte order, finite work, invalid time,
short and late returns, cleanup failure, reset, two separate contexts
and device and revision mismatches. Only host read opcodes are issued.

[Guarded FIFO calculations](../../tests/test_fifo_plan.cpp) also passed.
They are offline sizing checks. No process RAM engine or direct core read
has run. No physical speed or backend wait bound has been demonstrated.
Next, [stage 3](../prompts/3_csr-access.md) must verify the loaded
configuration using guarded CSR read commands before general access.
