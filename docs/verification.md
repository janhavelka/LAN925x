# Verification and qualification

| Evidence | Status in this baseline |
| --- | --- |
| Part resource profiles and four-block memory calculations | Implemented and covered by [host tests](../tests/test_foundation.cpp). |
| Native host example | [Source](../examples/host/budget.cpp) with expected 592 B and 640 B results. |
| ESP-IDF and PlatformIO manifests | Package metadata. A packaged library alone establishes no board support. |
| SPI, reset, CSR, FIFO, direct access, IRQ and distributed clock services | Planned in the [ordered stages](prompts/README.md). |
| Physical LAN9252, LAN9253 or LAN9254 | No board qualified. No measured cycle rate or timing guarantee. |
| Independent master, stack, device profile and conformance | Open. No product identity allocated here. |

## Host and target checks

Use [contributor commands](../CONTRIBUTING.md). Check each model including
unknown IDs, multiplication and addition overflow, asymmetric mailboxes,
padding, exact fit, a one-byte overrun and the example change of device.
For the transport add a fake clock and transaction recorder. Cover all address
alignments, illegal crossings, length 0, 1, 3, 4, 63, 64, 65, 127 and 128,
short transfers, zero credits, a stuck busy bit, duplicate IRQ, missed edges,
timeouts after partial writes, reset during a transfer and stale completions.
Test a bad mode before the first write. Verify CS boundaries and full MOSI
contents using [the read vectors](spi.md).

For an ESP-IDF build record SDK revision, target, toolchain, board definition
and enabled peripherals. Build a minimal consumer separately from the tests.
Host builds, SDK builds and measurements have separate evidence.

## Physical run

Use an isolated, authorized test fixture with benign I/O. Print the
[worksheet](reference/LAN925x-bring-up.pdf). Record order code, silicon and
board revisions, power, clock, reset, straps, master, stack, firmware revision,
EEPROM image and matching ESI identification. Define pass limits in advance.

1. Scope power, clock, CS and reset. Verify BYTE_TEST, READY and ID_REV in
   order, then inspect EEPROM status, part capabilities and configured PDI.
2. Exchange distinct patterns in both directions. Check known byte order,
   directions, working counters, actual lengths and object dictionary values.
   Exercise Init, Pre-Op, Safe-Op and Op. Test a mismatched ESI and rejected
   mapping. Compare an independent master's reading with the original samples.
3. Record IRQ-to-CS delay, transfer completion, SYNC-to-data-ready delay,
   sampling interval, worst sample age and clock error. Repeat at peak load
   with concurrent acquisition, logging and long mailbox traffic. Include
   cycle count and the maximum, not just the mean.
4. Trigger link interruption, upstream loss, clock loss, watchdog expiry and
   resets under controlled conditions. Check downstream continuity, stale
   command rejection, gap indication and correct reinitialization. Confirm
   that no old image is replayed. Capture recovery latency.
5. Keep traces and fixture identity with the report. Record uncertainty,
   exceptions and untested modes. A successful exchange with one master is
   interoperability evidence for that setup only. Formal conformance is separate.
