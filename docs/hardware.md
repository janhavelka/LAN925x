# Two-port measurement node

Begin with an ESP32-S3 host and a LAN9253-I/R4X, or an existing LAN9252I/ML
evaluation design. Both devices have two integrated 100BASE-TX transceivers.
The ESC handles EtherCAT frames as they pass through. The host can exchange
data entirely over SPI without an Ethernet MAC, RMII or an IP stack.

## Connections to reserve

| Route | MCU direction | Board decision |
| --- | --- | --- |
| SCK, MOSI, CS#, MISO | Three outputs, one input | Dedicated CS, idle bias and verified boot states. Keep chip select active across all phases. |
| IRQ | Input | Check polarity and drive type. Record events in the ISR and service them in the SPI owner. |
| SYNC0 / LATCH0 | Usually input for SYNC0 | Route to timer capture or a qualified conversion trigger. |
| RST# | Output if controlled | Define a valid reset at power-up, MCU reboot and brownout. |
| SYNC1 / LATCH1 | Depends on route | Use SYNC1 for another event or feed an external data-ready edge to LATCH1 on the ESC. |
| WAIT_ACK | Optional input on 53/54 | Check pin sharing and host support. Fixed worst-case timing is the alternative. |
| SIO2 and SIO3 | Bidirectional, optional | Needed for quad transfers in addition to the two serial data pins. |

Budget seven MCU signals for four-wire SPI, IRQ, SYNC0 and controlled reset.
An ADC-to-ESC latch route can bypass the MCU. A second MCU timing input adds
a pin. Leave pin numbers, rail selection, pin sharing and enabled peripherals
to the board design. Verify 3.3 V compatibility under the chosen I/O supply.
Prefer separate SPI hosts for a precision ADC and the ESC. If sharing is
necessary, measure worst-case bus occupancy including long DMA transactions.

## Circuit checklist

1. Check the exact package, exposed pad, rail modes, regulator components,
   decoupling and sequencing against the [matching checklist](reference/README.md).
   Review straps at reset release, including LED loading and shared signals.
2. Select a 25 MHz clock source and check its tolerances, load and startup.
   Route separate IN and OUT pairs through suitable magnetics. Review ESD,
   shield termination, isolation, pair geometry and analog noise coupling.
   Use separate module power unless an explicitly designed power scheme exists.
3. Fit a dedicated I²C serial EEPROM for the initial board. Check E2PSIZE
   for the actual memory family and addressing. Provision a matching SII
   (SubDevice Information Interface) image including identity, PDI and port
   configuration. Verify the checksum and readback after a cold reset.
   Keep the master-side ESI XML aligned with the actual image and firmware.
   A sensor calibration EEPROM serves a different function.
4. For a third copper connection select a compatible MII mode, PHY, clocking
   and routing. A board with a single connector cannot pass a line through.
   Test the downstream effect of resetting or powering off the module.
5. For LAN9252 to LAN9253 migration review AN3621 tables 1 and 2, especially
   pin 10. A copper LAN9252 design can tie the old fiber input to ground.
   Enabling WAIT_ACK there could cause contention. Do a net-by-net review.

## Clock and capture

Two primary pins select SYNC outputs or LATCH inputs. For example, use
SYNC0 to schedule a measurement and LATCH1 for an ADC data-ready edge.
Confirm both functions in the EEPROM and selected mux. The data sheets list
15 ns maximum SYNC output jitter and 15 ns minimum spacing between latch
events under their specified conditions. Neither value establishes absolute
clock alignment, sustained capture rate or sample accuracy.

If another edge arrives before firmware reads a latch, validate the latch
mode and event loss behavior. Measure clock alignment, trigger latency, filter
delay and sample age separately. An ADC with a digital filter may produce
a later data-ready edge for a measurement spanning multiple periods.

See DS00001909A §12.2, DS00003421B and DS00003422B §11.2. For alternate
latch routing compare tables 11-1 and 3-1. In particular, LAN9254's alternate
routing descriptions need cross-checking against the selected pin functions.
Do not assume simultaneous alternate latches, both sync outputs and IRQ.

[Print lab sheet](reference/LAN925x-bring-up.pdf) · [Verification plan](verification.md)
