"""Emit compile-only declarations from validated compatibility profiles."""


def board_header(bundle):
    p = bundle["profile"]
    pins = p["pins"]
    image = bytes.fromhex(p["image"])
    limits = p["limits"]
    spi_config = "" if p["part"] == 9252 else f", {image[2]}"
    irq = "OpenDrainLow" if "irq" in p["approvals"] else "Disabled"
    lines = [
        "// Private trial table. Synthetic declarations are compile-only.",
        f'constexpr char campaignSeal[] = "{bundle["seal"]}";',
        "constexpr bringup::Fixture fixtureConfig{",
        f'    {{{{lan925x::Device::Lan{p["part"]}, lan925x::SpiPdi::Compatibility, {p["design"]}, 0,',
        f'      {p["hz"]}, {p["ceiling_hz"]}, true}}, {pins["sck"]}, {pins["mosi"]}, {pins["miso"]}, {pins["cs"]}}},',
        f'    {{{p["silicon"]}, {p["chip_mode"]}, {p["address_bytes"]}{spi_config}}},',
        f'    {p["firmware"]}u, {len(image)//2}, {{{pins["irq"]}, false}}, '
        f'{{{pins["sync"]}, {str(p["sync_active_high"]).lower()}}},',
        f"    true, false, false, false, false, true, lan925x::IrqPin::{irq}, 3, {p['straps']}}};",
        "constexpr bringup::Settings campaignSettings{",
        f'    lan925x::PinPackage::{p["package"]}, {image[6]}, {image[7]},',
        f'    {limits["samples"]}, {limits["period_us"]}, {limits["deadline_us"]},',
        f'    {limits["period_us"] * limits["bus_load_pct"] // 100}, '
        f'{limits["period_us"] * limits["cpu_load_pct"] // 100}}};',
        "constexpr bringup::Trial campaignTrials[]{",
    ]
    for trial in bundle["requests"]:
        if trial.get("blocked") or trial["action"] == "External":
            lines.append("    {},")
        else:
            args = "".join(f", {value}" for value in trial["args"])
            lines.append(f'    {{bringup::Action::{trial["action"]}{args}}},')
    lines.append("};")
    for action, flag in (("Launch", "BENCH_FRAME"), ("Extension", "BENCH_FRAME"),
                         ("IrqClock", "ENABLE_IRQ_CLOCK_TEST"), ("Start", "ENABLE_SYNC_START"),
                         ("clock-0920", "ENABLE_CLOCK_CONTROLS"), ("Alias", "ENABLE_UPPER_FIFO_WINDOW")):
        if any(not t.get("blocked") and action in (t["action"], t["name"]) for t in bundle["requests"]):
            lines.extend([f"#if !LAN925X_{flag}", f'#error "{action} needs LAN925X_{flag}"', "#endif"])
    lines.append("")
    return "\n".join(lines)
