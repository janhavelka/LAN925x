#include "LAN925x/Controller.h"
#if (defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI) || \
    (defined(LAN925X_ENABLE_BECKHOFF_SPI) && LAN925X_ENABLE_BECKHOFF_SPI)
#include "PramEngine.h"
#endif

namespace lan925x {

#if defined(LAN925X_ENABLE_UPPER_FIFO_WINDOW) && LAN925X_ENABLE_UPPER_FIFO_WINDOW
namespace detail {
std::size_t extendedFifoLimit(Device device) noexcept;
}
#endif

bool fitsFifoWindow(Device device, FifoWindow window, std::size_t address,
                    std::size_t length) noexcept {
    std::size_t limit{};
    if (window == FifoWindow::Lower && capabilities(device)) limit = 0x2000;
#if defined(LAN925X_ENABLE_UPPER_FIFO_WINDOW) && LAN925X_ENABLE_UPPER_FIFO_WINDOW
    if (window == FifoWindow::ExtendedUnverified) limit = detail::extendedFifoLimit(device);
#endif
    return address >= 0x1000 && address < limit && length && length <= limit - address;
}

namespace {
bool contained(const SpiProfile& profile, FifoWindow range, std::size_t start, std::size_t length,
               RamSpan span) noexcept {
    if (!span.length || span.address < start) return false;
#if (defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI) || \
    (defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS) || \
    (defined(LAN925X_ENABLE_BECKHOFF_SPI) && LAN925X_ENABLE_BECKHOFF_SPI)
    if (detail::directMapped(profile.pdi)) {
        // The FIFO extension has no meaning here. Section 11.13.2 maps
        // all 8 KiB regardless of compatibility FIFO support.
        if (range != FifoWindow::Lower || start < 0x1000 || start >= 0x3000 ||
            length > 0x3000 - start) return false;
    } else
#endif
    {
        if (!fitsFifoWindow(profile.device, range, start, length)) return false;
    }
    const auto offset = span.address - start;
    return offset < length && span.length <= length - offset;
}

bool canFrame(const SpiProfile& profile, std::size_t maxBytes, FifoWindow range,
              SmDirection direction, RamSpan span, bool parallelDirect) noexcept {
    const auto& b = span.storage;
    const bool read = direction == SmDirection::PdiRead && b.destination && !b.source;
    const bool write = direction == SmDirection::PdiWrite && b.source && !b.destination;
    if ((!read && !write) || span.length > b.capacity) return false;
    if (parallelDirect) return true;
#if defined(LAN925X_ENABLE_BECKHOFF_SPI) && LAN925X_ENABLE_BECKHOFF_SPI
    if (detail::beckhoff(profile.pdi))
        return detail::planBeckhoffSpan(maxBytes, span.address, span.length, write) != 0;
#endif
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
    if (profile.pdi == SpiPdi::Direct)
        return detail::planDirectSpan(profile, maxBytes, span).commands != 0;
#endif
    // One credit proves that a whole DWORD fits. Real bursts need fresh credits.
    return planWindowBurst(profile, range, read ? FifoDirection::Read : FifoDirection::Write,
                           span.address, span.length, 0, 1, maxBytes).has_value();
}
} // namespace

bool Controller::planScratch(ScratchWindow window, RamSpan span) noexcept {
    // A remap reported by the observer can assign this region to a manager.
    const auto epoch = mappingEpoch_;
    bool parallelDirect = false;
#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
    if (const auto* bus = parallelBinding(); bus && bus->direct()) {
        parallelDirect = true;
        if (!bus->supportsCore(span.address, span.length)) return false;
    }
#endif
    return contained(profile_, window.range, window.start, window.length, span) &&
           state() == AccessState::Ready && epoch == mappingEpoch_ &&
           canFrame(profile_, port_.maxBytes, window.range, window.direction, span, parallelDirect);
}

std::optional<ImageWindow> Controller::planSpan(ImageWindow window, RamSpan span,
                                                CoreEffect outcome) noexcept {
    const auto& image = window.image_;
    bool parallelDirect = false;
#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
    if (const auto* bus = parallelBinding(); bus && bus->direct()) {
        parallelDirect = true;
        if (!bus->supportsCore(span.address, span.length)) return {};
    }
#endif
    if (!contained(profile_, window.range_, image.start, image.length, span) ||
        window.uncertain_ || outcome > CoreEffect::Completed) return {};
    const bool first = span.address == image.start;
    if (!first && (window.opened_ != CoreEffect::Completed ||
                   window.closed_ != CoreEffect::None || span.address < window.next_)) return {};
    if (!mappingValid(window.token_, image) ||
        !canFrame(profile_, port_.maxBytes, window.range_, image.direction, span, parallelDirect)) return {};
    if (outcome == CoreEffect::None) return window;

    if (first) {
        window.opened_ = outcome;
        window.closed_ = CoreEffect::None;
    }
    window.uncertain_ = outcome == CoreEffect::Possible;
    window.next_ = span.address + span.length;
    if (window.next_ == image.start + image.length) window.closed_ = outcome;
    return window;
}

std::optional<ImageWindow> Controller::planImage(ImageWindow window, RamBuffer storage,
                                                 CoreEffect outcome) noexcept {
    return planSpan(window, {window.image_.start, window.image_.length, storage}, outcome);
}

} // namespace lan925x
