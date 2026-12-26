#include "LAN925x/Controller.h"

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
bool contained(Device device, FifoWindow range, std::size_t start, std::size_t length,
               RamSpan span) noexcept {
    if (!fitsFifoWindow(device, range, start, length) ||
        !fitsFifoWindow(device, range, span.address, span.length) ||
        span.address < start) return false;
    const auto offset = span.address - start;
    return offset < length && span.length <= length - offset;
}

bool canFrame(const SpiProfile& profile, std::size_t maxBytes, FifoWindow range,
              SmDirection direction, RamSpan span) noexcept {
    const auto& b = span.storage;
    const bool read = direction == SmDirection::PdiRead && b.destination && !b.source;
    const bool write = direction == SmDirection::PdiWrite && b.source && !b.destination;
    if ((!read && !write) || span.length > b.capacity) return false;
    // One credit proves that a whole DWORD fits. Real bursts need fresh credits.
    return planWindowBurst(profile, range, read ? FifoDirection::Read : FifoDirection::Write,
                           span.address, span.length, 0, 1, maxBytes).has_value();
}
} // namespace

bool Controller::planScratch(ScratchWindow window, RamSpan span) noexcept {
    // A remap reported by the observer can assign this region to a manager.
    const auto epoch = mappingEpoch_;
    return contained(profile_.device, window.range, window.start, window.length, span) &&
           state() == AccessState::Ready && epoch == mappingEpoch_ &&
           canFrame(profile_, port_.maxBytes, window.range, window.direction, span);
}

std::optional<ImageWindow> Controller::planSpan(ImageWindow window, RamSpan span,
                                                CoreEffect outcome) noexcept {
    const auto& image = window.image_;
    if (!contained(profile_.device, window.range_, image.start, image.length, span) ||
        window.uncertain_ || outcome > CoreEffect::Completed) return {};
    const bool first = span.address == image.start;
    if (!first && (window.opened_ != CoreEffect::Completed ||
                   window.closed_ != CoreEffect::None || span.address < window.next_)) return {};
    if (!mappingValid(window.token_, image) ||
        !canFrame(profile_, port_.maxBytes, window.range_, image.direction, span)) return {};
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
