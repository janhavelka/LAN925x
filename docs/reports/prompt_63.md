# Prompt 63 — Boot an emulated EEPROM over the other host interfaces

Status: COMPLETE
Revision: 244961c3ffdbb6cf8bdcb230e1fbcbb3112afd78
Output: emulation-modes
Checks: PASS

## Evidence

The independent review checked the implementation at the revision above
against the full diff from `4719cf2dfb7d247926b03866bd99e82765b36307`.
The base includes the independent [prompt 62 review](prompt_62.md) and its
awaiting-answer expiry, per-write busy guards, idle-proof invalidation and
generation-sensitive recovery. The
[configuration codec](prompt_42.md), [parallel direct map](prompt_59.md)
and [Beckhoff transport](prompt_61.md) are the other producer scopes.

### Primary source and defaults review

Checked original DS00003421B pp. 369–371 and DS00003422B pp. 391–393,
tables 13-3/13-4, independently of the production selector and plan
tables. Both parts sample the same values except selector `001`.

| Selector | LAN9253 | LAN9254 | Configuration to boot with |
| --- | --- | --- | --- |
| `000` | `80h` | `80h` | `0150h = 00h`, event/status output and WAIT_ACK off |
| `001` | `95h` indexed 16-bit | `97h` demultiplexed 16-bit | `0150h = 00h`, `0152h = 0000h` |
| `010` | `91h` multiplexed single latch 16-bit | `91h` multiplexed single latch 16-bit | `0150h[2]` from EE_EMUL_ALELO_POL with other bits zero. `0152h = 0000h`. |
| `011` | `93h` multiplexed dual latch 16-bit | `93h` multiplexed dual latch 16-bit | `0150h = 00h`, `0152h = 0000h` |
| `100` | `82h` | `82h` | `0150h = 00h`, reset SPI counts, continuous fixed timing |
| `101` | `05h` | `05h` | `0150h[5]` data-out sample, `[4]` CS polarity, `[1:0]` mode from the four additional straps |
| `110`, `111` | External memory | External memory | Refused by the emulation declaration |

The HBI defaults give separate read and write strobes, active-low CS,
RD and WR, no ALE qualification, and active-low ALE except selector
`010`. WAIT_ACK is initially disabled. The extended default gives
active-low byte enables where available, posted writes and immediate
ACK removal. Fixed waits cover the existing worst-case
inter-cycle, data-release and posted-write bounds. Three-port mode has
shared pins and admits SPI only. Note 44 on pp. 363 and 385 defines
the sampled selector and ALE strap checks after startup.

### Handoff and recovery review

- The caller declares both endpoints and their shared clock and generation.
  The image codec checks all 16 bytes before replying to each half. The
  image must agree with the declared loaded PDI and wiring. It can change
  compatible versus direct addressing within one physical interface.
  CS polarity stays fixed. The caller retains the immutable image across
  both requests. The driver owns the progress and never persists content.
- The last DATA transfer retires with CS inactive. The service observes
  three microsecond ticks, then calls the bounded, no-bus port switch.
  An `80h` CSR launch can complete later than SPI retirement. An explicit
  `80h` boot endpoint supplies `csrTailUs`, an upper bound on this tail. The
  service reserves the tail before admitting the second fragment and adds
  it only after the final CSR launch. This avoids an old-map poll that
  might already address the new interface. The synthetic timing value is
  a fixture input, with no silicon measurement behind it. The new-map
  BYTE_TEST read is the first access after switch. For a compatible-to-
  compatible transition, the service also checks the CSR completion
  through the selected endpoint. The acknowledgement uses the live map.
- The emulation-specific write rights conflict with the general pre-READY
  and EEPROM DATA rules. LAN9253 pp. 57–59, 331–334 and 367 and LAN9254
  pp. 57–59, 353–356 and 389 apply. Qualification in
  [case 83](../prompts/94_case-83-emulation-capture.md) must determine upper DATA
  delivery, the exact transition instant and a physical CSR tail bound.
  Beckhoff framing remains subject to [prompt 61's source gap](prompt_61.md).
- An early check takes no CS. Expiry, reset, short or lost data, a failed
  port switch and unsafe bus release suppress replay. Restore ownership
  and advance generation for uncertain writes. The next generation
  selects boot before any bus access. An HBI release or partial-transfer
  fault blocks port switching until the owner reports an external reset
  and advances the generation. The shared recovery check covers both HBI
  endpoints, including the inactive one. The module retains possible copy
  and acknowledgement effects, outstanding CSR or EEPROM state and
  failed cleanup separately. It acquires no EEPROM or MI claim, starts
  no FIFO or MI engine, opens no process buffer, and retains no async
  transfer. See the [recovery table](../architecture.md#recovery).

### Host vectors

The independent review reproduced two failures on both parts. The
handoff charged the final CSR tail against both writes of the last
fragment, exhausting a valid deadline. A loaded HBI release fault let a
generation change select the boot port while the HBI binding still
required an external reset. The added vectors cover the tight valid
deadline and successful reloading after simulated bus isolation and
external reset.

- The model runs every selector on both parts, including the independent
  indexed and demultiplexed `001` cases, both Microchip SPI map directions,
  a direct-to-compatible HBI transition and a Beckhoff sample and mode
  change. It checks active boot and loaded endpoints, inactive CS at the
  switch, initial and post-reset signatures and fixed HBI waits. Later
  read, write and reload exercise the shared service.
- A wrong PDI type with a corrected CRC, changed CS polarity, checksum
  corruption, three-port HBI and a raw configuration fragment fail
  silently. A generation change after final DATA or a failed switch leaves
  the last acknowledgement unsent. A clock regression between the hold
  check and the switch also suppresses the switch. The short-deadline
  vector reserves the declared `80h` tail bound before admitting the final
  fragment. A later configuration READ with Loading set closes ordinary
  access, as does a RELOAD command. Prompt 62's command, timing, transport
  fault and second-controller vectors remain registered.

### Local verification

- Strict GCC C++17 Release passed 66/66 default, 66/66 emulation-only and
  67/67 all-feature suites. All-feature Debug passed 67/67 with trapping
  UBSan and libstdc++ assertions. Inventory reconciliation uses a
  registered test in every build. The emulation-only build verifies the
  literal selector table and the all-feature build exercises every port.
  The fixture size assertion includes
  the optional endpoint and generation state. The offline console used
  console Python and the local anonymous-pipe adapter. Windows named-pipe
  behavior remains unverified.
- PlatformIO Core and the pinned IDF Component Manager each packed and
  verified 93 files. Both exported-target and source-list consumers and
  the final selector vectors passed from the extracted inputs. The earlier
  default consumer, isolated header and standalone evidence covers the
  unchanged default library inputs. The CMake change since that evidence
  registers the host vector and leaves consumer configuration intact.
  The archive review found no writable storage or unexpected imports.
  The default archive omits the emulation executor. The separate
  PlatformIO native runner retains its earlier evidence from prompt 61.
- The pinned ESP-IDF v6.1.1 toolchain compiled all 56 extracted component
  units and linked the feature-off ESP32-S3 bring-up and the feature-on
  emulation client with a null port. The images and link maps checked the
  feature selection. The builds used retained configuration and linker
  inputs from the pinned SDK. Fresh activation remains unverified because
  the installed wrapper lacks `esp-clangd`, as recorded in prompt 62.
- Repository metadata, 21 repository tests, inventory rejection tests,
  prompt validation, whitespace and 32 cached reference hashes passed.
  The reproduced failures, replay logs, JUnit XML, package extractions
  and target images are under `C:/esp/build/p63/audit`.
  The earlier default consumer and isolation evidence is under
  `C:/esp/build/p63`. Source and vector reviews were performed
  independently in this session. AgentCore owns Git writes and publication.

### Scope

The offline command is `ctest --output-on-failure --no-tests=error -R ^emulation-modes$`
in an all-feature host build. Live console coverage needs the case 83
fixture, image and physical timing bounds. Hosted CI and its compiler,
sanitizer, package and target jobs remain deferred and unverified.
The host model retains the loaded port for runtime reload. Case 83 must
verify that behavior along with the initial handoff.
