#include "LAN925x/LAN925x.h"

#include <cstdio>
#include <limits>

namespace {
using namespace lan925x;

int failures = 0;
void check(bool condition, const char* message) {
    if (!condition) {
        std::fprintf(stderr, "FAIL: %s\n", message);
        ++failures;
    }
}

constexpr auto maxSize = (std::numeric_limits<std::size_t>::max)();

void checkProfiles() {
    // Enumerate the full underlying domain to catch accidental default profiles.
    for (unsigned i = 0; i <= 255; ++i) {
        const auto device = static_cast<Device>(i);
        const auto* part = capabilities(device);
        if (device != Device::Lan9252 && device != Device::Lan9253 &&
            device != Device::Lan9254) {
            check(part == nullptr, "unrecognized device");
            auto b = ramBudget(device, {128, 128, 16, 96});
            check(!b.fits() && b.status == BudgetStatus::UnknownDevice &&
                      b.requiredBytes == 0 && b.remainingBytes == 0 && b.syncManagersUsed == 0,
                  "unknown device cannot inherit a RAM budget");
            continue;
        }
        check(part && part->integratedPhys == 2, "integrated PHY count");
        if (!part) {
            continue;
        }
        if (device == Device::Lan9252) {
            check(part->processRamBytes == 4096 && part->syncManagers == 4 &&
                      part->fmmus == 3 && !part->directSpi && !part->eepromEmulation,
                  "LAN9252 profile");
        } else {
            check(part->processRamBytes == 8192 && part->syncManagers == 8 &&
                      part->fmmus == 8 && part->directSpi && part->eepromEmulation,
                  "LAN9253 and LAN9254 profiles");
        }
    }
}

void checkImages() {
    std::size_t bytes = 1;
    check(processImageBytes(8, 4, 3, 0, bytes) && bytes == 96, "packed image");
    check(processImageBytes(8, 4, 3, 16, bytes) && bytes == 112, "image with header");
    check(processImageBytes(maxSize, maxSize, 0, 9, bytes) && bytes == 9, "empty payload");
    check(processImageBytes(0, 4, 3, 0, bytes) && bytes == 0, "empty image");
    check(processImageBytes(maxSize, 1, 1, 0, bytes) && bytes == maxSize, "exact size limit");
    check(!processImageBytes(maxSize, 2, 1, 0, bytes) && bytes == 0, "sample count overflow");
    bytes = 123;
    check(!processImageBytes(1, maxSize, 3, 0, bytes) && bytes == 0, "payload overflow");
    bytes = 123;
    check(!processImageBytes(1, 1, maxSize, 1, bytes) && bytes == 0, "header overflow");
}

void checkBudgets() {
    check(!RamBudget{}.fits(), "default result fails closed");
    const Device devices[] = {Device::Lan9252, Device::Lan9253, Device::Lan9254};
    for (const auto device : devices) {
        const std::size_t capacity = device == Device::Lan9252 ? 4096 : 8192;
        auto b = ramBudget(device, {});
        check(b.fits() && b.requiredBytes == 0 && b.remainingBytes == capacity &&
                  b.syncManagersUsed == 0, "empty budget");
        b = ramBudget(device, {128, 128, 16, 96});
        check(b.fits() && b.requiredBytes == 592 && b.remainingBytes == capacity - 592 &&
                  b.syncManagersUsed == 4, "packed sensor example");
        b = ramBudget(device, {128, 128, 16, 112});
        check(b.fits() && b.requiredBytes == 640 && b.remainingBytes == capacity - 640 &&
                  b.syncManagersUsed == 4, "header repeated in all three buffers");
        b = ramBudget(device, {0, 0, 0, 1, 7});
        check(b.fits() && b.requiredBytes == 10 && b.syncManagersUsed == 1,
              "input only with fixed padding");
        b = ramBudget(device, {7, 11, 0, 0});
        check(b.fits() && b.requiredBytes == 18 && b.syncManagersUsed == 2,
              "asymmetric single-buffered mailboxes");
        b = ramBudget(device, {0, 0, 100, 0});
        check(b.fits() && b.requiredBytes == 300 && b.syncManagersUsed == 1,
              "output only");
        b = ramBudget(device, {128, 128, 16, 96, capacity - 592});
        check(b.fits() && b.remainingBytes == 0 && b.requiredBytes == capacity, "exact fit");
        b = ramBudget(device, {128, 128, 16, 96, capacity - 591});
        check(!b.fits() && b.status == BudgetStatus::OverCapacity &&
                  b.requiredBytes == capacity + 1 && b.remainingBytes == 0 &&
                  b.syncManagersUsed == 4, "one byte over capacity");
    }

    // Keep the sizing boundaries in docs/device-support.md reproducible.
    check(ramBudget(Device::Lan9252, {128, 128, 16, 1264}).remainingBytes == 0 &&
              ramBudget(Device::Lan9252, {128, 128, 16, 1264}).fits(),
          "1264-byte input uses 4096 bytes");
    const auto over4k = ramBudget(Device::Lan9252, {128, 128, 16, 1265});
    check(over4k.status == BudgetStatus::OverCapacity && over4k.requiredBytes == 4099,
          "1265-byte input exceeds 4 KiB");
    const Device larger[] = {Device::Lan9253, Device::Lan9254};
    for (const auto device : larger) {
        const auto limit = ramBudget(device, {128, 128, 16, 2629});
        check(limit.fits() && limit.remainingBytes == 1 &&
                  !ramBudget(device, {128, 128, 16, 2630}).fits(),
              "2629-byte input is the limit for this 8 KiB layout");
    }
    auto b = ramBudget(Device::Lan9252, {maxSize, 0, 0, 0});
    check(b.status == BudgetStatus::OverCapacity && b.requiredBytes == maxSize,
          "large representable request");
    const RamRequest overflowCases[] = {
        {maxSize, 1, 0, 0}, {1, 0, 0, 0, maxSize}, {0, 0, maxSize, 0},
        {0, 0, 0, maxSize / 3 + 1}, {maxSize - 2, 0, 0, 1}
    };
    for (const auto& request : overflowCases) {
        b = ramBudget(Device::Lan9254, request);
        check(!b.fits() && b.status == BudgetStatus::Overflow &&
                  b.requiredBytes == 0 && b.remainingBytes == 0 && b.syncManagersUsed == 0,
              "arithmetic overflow returns no partial totals");
    }
}
} // namespace

int main() {
    checkProfiles();
    checkImages();
    checkBudgets();
    return failures == 0 ? 0 : 1;
}
