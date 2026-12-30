"""Emit compile-only declarations from validated compatibility profiles."""


def board_header(bundle):
    p = bundle["profile"]
    if "option" in p:
        return options_header(bundle)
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

def option_flags(profile):
    from campaign_options import definition
    case, _, pdi, _ = definition(profile)
    if not profile["adapter"].startswith("s3-"):
        return ["LAN925X_NO_DRIVER=ON"]
    features = []
    if pdi == 130:
        features.append("DIRECT_SPI")
    if pdi == 5:
        features.append("BECKHOFF_SPI")
    if profile["adapter"] == "s3-hbi":
        features.append("PARALLEL_BUS")
    if case == 75:
        features.append("PHY_MAINTENANCE")
    if case == 76:
        features.append("EEPROM_WRITE")
    if case == 77:
        features.extend(("POWER", "WAKE", "PHY_MMD"))
    if case == 79:
        features.append("DIRECT_RATES")
    if case == 80:
        features.append("MULTI_LANE")
    if case == 83:
        features.append("EEPROM_EMULATION")
    bench = ["LAN925X_BENCH_FRAME=ON"] if case == 82 and "bench" in profile["approvals"] else []
    return ["LAN925X_EXERCISER=ON", "LAN925X_CAMPAIGN=ON", "LAN925X_OPTION_CAMPAIGN=ON",
            *bench, *(f"LAN925X_ENABLE_{feature}=ON" for feature in features)]


def options_header(bundle):
    from campaign_options import LANES, definition
    p = bundle["profile"]
    if not p["adapter"].startswith("s3-"):
        return "// External acquisition. Build with LAN925X_NO_DRIVER=ON.\n"
    case, part, pdi, selection = definition(p)
    opt, pins = p["option"], p["pins"]
    image = bytes.fromhex(p["image"])
    fmt = lambda values: ", ".join(str(v) for v in values)
    hbi = p["adapter"] == "s3-hbi"
    lines = [
        "// Private table and image. Synthetic declarations are compile-only.",
        f'#define LAN925X_OPTION_HBI {int(hbi)}',
        f'#define LAN925X_OPTION_LANES {int(case == 80)}',
        f'#define LAN925X_OPTION_EMULATION {int(case == 83)}',
        f'constexpr char campaignSeal[] = "{bundle["seal"]}";',
    ]
    for flag in option_flags(p):
        macro = flag.split("=")[0]
        lines.extend([f"#if !{macro}", f'#error "Optional campaign requires {macro}"', "#endif"])
    image_bytes = image if case == 83 else image[:16]
    lines.append("constexpr std::uint8_t optionImage[]{")
    for start in range(0, len(image_bytes), 16):
        lines.append("    " + fmt(image_bytes[start:start+16]) + ",")
    lines.append("};")
    width = "std::nullopt" if case == 83 else str(p["address_bytes"])
    config = "std::nullopt" if hbi or part == 9252 else str(image[2])
    emulation = ", " + selection if case == 83 else ""
    lines.append(f'constexpr lan925x::StartupBoard optionStartup'
                 f'{{{p["silicon"]}, {p["chip_mode"]}, {width}, {config}{emulation}}};')
    if hbi:
        bits = 16 if pdi & 1 else 8
        data = fmt(pins.get(f"ad{i}", -1) for i in range(16))
        control = fmt(pins[k] for k in ("cs", "rd", "wr", "ale-low", "ale-high"))
        be = fmt(pins.get(k, -1) for k in ("be0", "be1"))
        wait = {"fixed": "Fixed", "push-pull": "PushPull", "open-drain": "OpenDrain"}.get(selection, "Fixed")
        lines.extend([
            'constexpr bringup::ParallelBoard optionBoard{',
            f'    {{{{{data}}}, {control}, {{{be}}}, {pins.get("wait", -1)}}},',
            f'    {{lan925x::Device::Lan{part}, {pdi}, {p["chip_mode"]}, {bits},'
            ' lan925x::ParallelAddressing::DualLatch,',
            '     lan925x::ParallelStrobes::ReadWrite, lan925x::ParallelOrder::Little,',
            f'     false, false, false, false, false, lan925x::ParallelWait::{wait},'
            f' {str(wait == "PushPull").lower()}, false, false, false, {str("be0" in pins).lower()}}},',
            f'    {p["design"]}, optionStartup}};'])
    else:
        spi = {128: "Compatibility", 130: "Direct", 5: "Beckhoff"}[pdi]
        lines.extend([
            'const auto optionSpi = [] {' if case in (79, 82) or pdi == 5 else 'constexpr auto optionSpi = [] {',
            f'    bringup::Board b{{{{lan925x::Device::Lan{part}, lan925x::SpiPdi::{spi}, {p["design"]}, {p["mode"]},',
            f'                      {p["hz"]}, {p["ceiling_hz"]}, true}},',
            '                      ' + fmt(pins[k] for k in ("sck", "mosi", "miso", "cs")) + '};'])
        if pdi == 5:
            lines.append(f'    b.beckhoff = lan925x::BeckhoffPortSettings{{{p["mode"]}, false,'
                         f' {str(bool(image[2] & 16)).lower()}, 1000}};')
        if case == 79:
            if selection == "long":
                lines.insert(lines.index('const auto optionSpi = [] {'),
                             "static std::uint8_t optionTx[512], optionRx[512];")
                lines.append('    b.profile.longFrames = lan925x::DirectBuffers{optionTx,optionRx,sizeof optionTx};')
            if selection in ("setcfg", "higher"):
                lines.append('    b.profile.setConfig = true;' if selection == "setcfg"
                             else '    b.profile.higherDirectClock = true;')
            if selection in ("pause", "waitack"):
                mode = "WaitAck" if selection == "waitack" else "Pause"
                pin = "LowOpenDrain" if selection == "waitack" else "None"
                lines.append(f'    b.waitAck = {pins.get("wait", -1)};')
                lines.append(f'    b.profile.directWait = lan925x::DirectWait::{mode};')
                lines.append(f'    b.profile.segments = S3Port::segments(lan925x::WaitPin::{pin}, 8);')
        lines.extend(['    return b;', '}();'])
        if case == 80:
            lines.append(f'constexpr bringup::LaneBoard optionBoard{{optionSpi, {pins["sio2"]}, {pins["sio3"]},'
                         f' lan925x::LaneFormat::{LANES[selection]}, optionStartup}};')
        else:
            lines.append('const auto optionBoard = optionSpi;')
    route = {"irq": 1, "errled": 2, "waitack": 3, "sync0": 4, "sync1": 5}.get(selection, 0) if case == 77 else 0
    original = int.from_bytes(image[opt["word"]*2:opt["word"]*2+2], "little")
    lines.extend([
        'constexpr bringup::options::Settings optionSettings{',
        f'    {p["firmware"]}u, {p["straps"]}, {len(image)//2}, {opt["word"]}, {original}, {opt["replacement"]},',
        f'    lan925x::PinPackage::{p["package"]}, {route}, 0, optionImage}};',
        'constexpr bringup::Trial campaignTrials[]{',
    ])
    for trial in bundle["requests"]:
        if trial.get("blocked") or trial["action"] != "Option":
            lines.append("    {},")
        else:
            lines.append("    {bringup::Action::Option, " + fmt(trial["args"]) + "},")
    lines.extend(["};", ""])
    return "\n".join(lines)
