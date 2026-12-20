#include "LAN925x/LAN925x.h"

#include <cstdio>

int main() {
    using namespace lan925x;
    // At 4 kHz and a 1 ms cycle, pack four 24-bit values per channel.
    // The second image also includes a 16-byte header in each copy.
    const std::size_t headers[] = {0, 16};
    for (const auto header : headers) {
        RamRequest request{128, 128, 16, 0, 0};
        if (!processImageBytes(8, 4, 3, header, request.inputBytes)) {
            return 1;
        }
        const auto budget = ramBudget(Device::Lan9253, request);
        if (!budget.fits()) {
            return 1;
        }
        std::printf("LAN9253: %zu B input, %zu B used, %zu B free, %u SyncManagers\n",
                    request.inputBytes, budget.requiredBytes, budget.remainingBytes,
                    static_cast<unsigned>(budget.syncManagersUsed));
    }
    return 0;
}
