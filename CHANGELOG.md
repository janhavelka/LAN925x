# Change log

## Unreleased · 0.1.0-dev.1

- Added explicit LAN9252, LAN9253 and LAN9254 capability profiles and checked
  C++17 arithmetic for packed samples and buffered process RAM.
- Added a host example, boundary tests, CMake and component metadata.
- Recorded controller selection, board requirements, SPI differences, source
  revisions and a staged implementation and qualification plan.
- Added public version metadata, API documentation, a portable source list
  and offline CMake, PlatformIO and ESP-IDF measurement consumers.
- Separated the planned read-only host probe from ESC configuration checks
  and defined bus ownership, transfer limits and publication on failure.
- Added independent header builds, measurement handoff tests and package checks.
- Audited the plan and decisions against the data sheets: scoped stage 1 to
  the revision policy, assigned the shared result, validation declaration
  and direct timing contract to later stages, limited compatibility CSR
  access below process RAM and recorded additional board source conflicts.
- Expanded the manufacturer and software references with annotated board,
  register, process data, interrupt, clock and ESP32-S3 guides. Added offline
  checks for documentation links, pinned GitHub sources and PDF index entries.
- Added a typed catalog of 122 register selectors and an application-owned
  SPI host probe with exact revision checks, READ and FASTREAD framing,
  deadline and reset handling and separate cleanup errors.
- Added offline compatibility FIFO burst sizing and guarded image tests
  through 4 KiB, including unaligned transfers across byte 256.

No physical profile or end-to-end EtherCAT cycle has been qualified.
