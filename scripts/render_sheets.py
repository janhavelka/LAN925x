"""Rebuild both A4 reference sheets with Python 3 and ReportLab 4.4.10."""

from pathlib import Path

from reportlab.lib.colors import HexColor
from reportlab.lib.pagesizes import A4
from reportlab.pdfbase.pdfmetrics import stringWidth
from reportlab.pdfgen.canvas import Canvas

OUT = Path(__file__).resolve().parents[1] / "docs" / "reference"
URL = "github.com/janhavelka/LAN925x/tree/main/docs/reference"
W, H = A4
L, R = 36, W - 36
SPAN = R - L
INK, TEAL, GREY = "#102D43", "#006E69", "#425D6B"
LINE, PALE, WASH, WHITE = "#ADBDC4", "#EFF4F6", "#DEF3EF", "#FFFFFF"
BODY, BOLD, MONO = "Helvetica", "Helvetica-Bold", "Courier-Bold"


class Sheet:
    """A4 drawing helpers. Vertical coordinates are distances from the top."""

    def __init__(self, filename, category, title, lead):
        self.pdf = Canvas(str(OUT / filename), pagesize=A4, invariant=1, pageCompression=1)
        self.pdf.setTitle(f"LAN925x | {title}")
        self.pdf.setAuthor("LAN925x project")
        self.pdf.setSubject(lead)
        mark = self.pdf.beginPath()
        mark.moveTo(L, H - 37)
        for x, y in [(7, 37), (7, 28), (16, 28), (16, 37), (23, 37),
                     (23, 28), (32, 28), (32, 37), (39, 37)]:
            mark.lineTo(L + x, H - y)
        self.pdf.setLineWidth(1.7)
        self.pdf.setStrokeColor(HexColor(TEAL))
        self.pdf.drawPath(mark)
        self.text(L + 48, 36, "LAN925x   /   EtherCAT", 11.5, BOLD)
        self.text(R, 36, category, 9.5, BOLD, TEAL, "right")
        self.text(L, 76, title, 26, BOLD)
        self.text(L, 99, lead, 10.6, BODY, GREY)

    def text(self, x, y, value, size=10, font=BODY, color=INK, align="left", limit=None):
        width = stringWidth(value, font, size)
        left = x - width * {"left": 0, "center": 0.5, "right": 1}[align]
        if left < L - 0.1 or left + width > R + 0.1 or (limit and width > limit):
            raise ValueError(f"Oversize line ({width:.1f} pt): {value}")
        self.pdf.setFont(font, size)
        self.pdf.setFillColor(HexColor(color))
        self.pdf.drawString(left, H - y, value)

    def line(self, y, start=L, end=R, color=LINE, weight=0.6):
        self.pdf.setStrokeColor(HexColor(color))
        self.pdf.setLineWidth(weight)
        self.pdf.line(start, H - y, end, H - y)

    def band(self, x, y, width, height, color):
        self.pdf.setFillColor(HexColor(color))
        self.pdf.rect(x, H - y - height, width, height, stroke=0, fill=1)

    def finish(self):
        self.line(765, color=TEAL, weight=1)
        self.text(L, 782, "SOURCES", 8.5, BOLD, TEAL)
        self.text(L + 57, 782, "DS00001909A   /   DS00003421B   /   DS00003422B   /   "
                  "DS00003614B   /   AN3621   /   ETG.2200", 8.5, BODY, GREY)
        self.text(L, 801, URL, 9, BOLD, TEAL)
        self.pdf.linkURL("https://" + URL, (L, H - 805, L + stringWidth(URL, BOLD, 9), H - 791))
        self.pdf.showPage()
        self.pdf.save()


def selection():
    s = Sheet("LAN925x-selection.pdf", "DESIGN REFERENCE", "Choosing an EtherCAT controller",
              "All three parts can connect a host MCU to a two-port 100BASE-TX line over SPI.")
    cols = (295, 398, 503)
    s.band(L, 119, SPAN, 25, INK)
    s.text(L + 10, 136, "Hardware capability", 10, BOLD, WHITE)
    for x, model in zip(cols, ("LAN9252", "LAN9253", "LAN9254")):
        s.text(x, 136, model, 10, BOLD, WHITE, "center")
    rows = (
        ("Process RAM", "4 KiB", "8 KiB", "8 KiB"),
        ("SyncManagers / FMMUs", "4 / 3", "8 / 8", "8 / 8"),
        ("Integrated PHYs + optional MII port", "2 + 1", "2 + 1", "2 + 1"),
        ("Distributed Clocks", "64-bit", "64-bit", "64-bit"),
        ("Direct EtherCAT memory access via SPI", "No", "Yes", "Yes"),
        ("Host emulation of configuration EEPROM", "No", "Yes", "Yes"),
        ("Digital I/O mode, maximum pins", "16", "16", "32"),
        ("100BASE-FX optical link support", "Yes", "No", "No"),
        ("Package options", "QFN64 / TQFP64", "QFN64", "TQFP80"),
    )
    for i, (name, *values) in enumerate(rows):
        y = 144 + 22 * i
        if not i % 2:
            s.band(L, y, SPAN, 22, PALE)
        s.text(L + 10, y + 15, name, 9.8, limit=193)
        for x, value in zip(cols, values):
            s.text(x, y + 15, value, 9.6, BOLD, INK, "center", 94)
    s.line(342)
    s.text(L, 362, "A third copper port needs an external PHY. The I/O counts apply in digital I/O mode.", 10, BODY, GREY)
    s.text(L, 377, "Check the selected pin functions and reset straps before reusing a PCB layout.", 10, BODY, GREY)
    s.text(L, 415, "How much RAM does an eight-channel sensor need?", 15, BOLD)
    s.text(L, 438, "At 4 kS/s per channel and a 1 ms bus cycle, each channel produces four packed 24-bit values.")
    s.text(L, 455, "8 × 4 × 3 B = 96 B of samples. Add 16 B of metadata for a 112 B input block per cycle.", 10, BOLD)
    s.text(L, 479, "PROCESS RAM ALLOCATION", 8.7, BOLD, TEAL)
    s.text(R, 479, "640 B total", 11, BOLD, INK, "right")
    # Segment widths are proportional to allocated bytes, including buffering.
    x = L
    for length, label, fill in [(256, "256 B", INK), (48, "48 B", GREY), (336, "336 B", TEAL)]:
        width = SPAN * length / 640
        s.band(x, 489, width - 1, 25, fill)
        s.text(x + width / 2, 506, label, 10, BOLD, WHITE, "center", width - 6)
        x += width
    for i, (name, allocation, note) in enumerate([
        ("Mailboxes", "2 × 128 B", "One buffer in each direction for configuration messages."),
        ("Cyclic outputs", "3 × 16 B", "Commands sent by the master to the sensor."),
        ("Cyclic inputs", "3 × 112 B", "Samples and metadata sent to the master."),
    ]):
        y = 535 + 19 * i
        s.text(L, y, name, 10, BOLD)
        s.text(L + 98, y, allocation, 10, MONO, TEAL)
        s.text(L + 185, y, note, 9.6)
    s.text(L, 598, "Four SyncManagers protect these buffers. Two FMMUs map the cyclic input and output blocks.", 10)
    s.text(L, 614, "An optional third maps mailbox status. This example excludes gaps, alignment and other allocations.", 10)
    s.text(L, 630, "All three parts have room. Check worst-case SPI service time separately against the cycle deadline.", 10)
    s.band(L, 656, SPAN, 89, WASH)
    s.text(L + 12, 676, "WHEN TO CHOOSE EACH PART", 8.7, BOLD, TEAL)
    for i, (chip, reason) in enumerate([
        ("LAN9252", "Choose it for fiber support or an existing design with indirect SPI access."),
        ("LAN9253", "Choose it for direct SPI access and 8 KiB of process RAM in a 64-pin package."),
        ("LAN9254", "Choose it for 32 direct I/O pins or a parallel bus with separate address and data lines."),
    ]):
        y = 695 + 18 * i
        s.text(L + 12, y, chip, 10, BOLD)
        s.text(L + 82, y, reason, 9.6)
    s.finish()


def bring_up():
    s = Sheet("LAN925x-bring-up.pdf", "LAB WORKSHEET", "First power-up and timing checks",
              "Use one sheet per hardware and firmware configuration. Attach scope traces and master logs.")

    def field(x, y, end, label):
        s.text(x, y, label, 9.3, BOLD, GREY)
        s.line(y + 2, x + stringWidth(label, BOLD, 9.3) + 6, end)

    field(L, 134, 200, "Board / revision")
    field(214, 134, 404, "Part / silicon revision")
    field(418, 134, R, "Date")
    field(L, 163, 200, "Firmware commit")
    field(214, 163, 404, "Master / version")
    field(418, 163, R, "Cycle period")
    s.text(L, 198, "Bench sequence", 15, BOLD)
    s.text(R, 198, "Check each item after recording evidence.", 9.4, BODY, GREY, "right")
    steps = [
        ("Power, clock and reset",
         "Check supply rails and the 25 MHz clock. Capture reset release and confirm mode straps."),
        ("SPI and host access",
         "Check byte order, wait for READY, then read device ID. Verify chip-select timing."),
        ("Configuration EEPROM",
         "Verify the loaded image, identity and port setup against the device description (ESI XML)."),
        ("Interrupt and cyclic exchange",
         "Check IRQ polarity and clearing. Verify known data in both directions and the working counter."),
        ("Distributed Clocks and sampling",
         "For an ADC, try SYNC0 as a trigger and LATCH1 for data-ready. Verify the pin multiplexing."),
        ("Failure and recovery",
         "Interrupt the link, then reset the controller. Check stale data handling and restart with fresh data."),
    ]
    for i, (name, detail) in enumerate(steps):
        y = 223 + 43 * i
        s.pdf.setStrokeColor(HexColor(TEAL))
        s.pdf.setLineWidth(1)
        s.pdf.rect(L, H - y - 1, 10, 10, stroke=1)
        s.text(L + 21, y, name, 10.5, BOLD)
        s.text(L + 21, y + 15, detail, 9.8, BODY, GREY)
    s.text(L, 493, "Timing record", 15, BOLD)
    s.text(R, 493, "Define acceptance limits before running the test.", 9.4, BODY, GREY, "right")
    columns = (L, 251, 345, 448, R)
    s.band(L, 507, SPAN, 24, INK)
    for x, title in zip(columns, ["Measurement", "Limit", "Observed", "Trace ID"]):
        s.text(x + 8, 523, title, 9.5, BOLD, WHITE)
    metrics = ["SPI clock (MHz)", "IRQ to first chip select (µs)", "Complete SPI update (µs)",
               "SYNC0 to data-ready (µs)", "Maximum sample age at master (µs)"]
    for i, metric in enumerate(metrics):
        y = 531 + 29 * i
        s.text(L + 8, y + 18, metric, 9.7)
        s.line(y + 29)
    for x in columns[1:-1]:
        s.band(x, 531, 0.6, 29 * len(metrics), LINE)
    s.text(L, 694, "Measure under peak load. Record sample count, test duration and clock references in the trace log.", 9.6, BODY, GREY)
    field(L, 720, 258, "Test duration / cycles")
    field(274, 720, R, "Missed deadlines / sequence gaps")
    field(L, 747, R, "Result / follow-up")
    s.finish()


if __name__ == "__main__":
    OUT.mkdir(exist_ok=True, parents=True)
    selection()
    bring_up()
