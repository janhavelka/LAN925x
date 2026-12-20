# LAN925x implementation plan

[Start or resume](START_HERE.md) · [Common rules](COMMON.md) · [Progress](PROGRESS.md) · [Reports](../reports/index.md)

[SEQUENCE.json](SEQUENCE.json) orders the work. The portable capability and
RAM helpers predate this plan. Each stage adds its own evidence.

| Stage | Objective | Depends on |
| --- | --- | --- |
| [1](1_profile-audit.md) | Verify silicon profiles and host interfaces | None |
| [2](2_spi-discovery.md) | Add bounded SPI transport and read-only discovery | 1 |
| [3](3_csr-access.md) | Implement indirect EtherCAT register access | 2 |
| [4](4_pram-fifo.md) | Transfer complete images through the process RAM FIFOs | 3 |
| [5](5_direct-spi.md) | Verify direct SPI access on LAN9253 and LAN9254 | 4 |
| [6](6_events-dc.md) | Handle interrupts and Distributed Clocks | 3, 4 |
| [7](7_esp-idf.md) | Exercise the driver through an ESP-IDF example | 4, 6 |
| [8](8_bench.md) | Measure startup, data integrity and recovery on hardware | 7 |
| [9](9_interoperability.md) | Check cyclic exchange with an independent master | 8 |

Stages 6 and 7 can proceed on compatibility mode while stage 5 is blocked.
A direct-mode bench run needs stage 5 as well as the normal bench prerequisites.
