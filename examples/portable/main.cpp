#include "Client.h"
#include "IrqModel.h" // Host stimulus only. The client sees just a SpiPort.

#include <algorithm>
#include <cstdio>

int main() {
    using namespace portable;
    fixture::IrqModel first(fixture::compat52), second(fixture::compat54);
    first.elapsed = second.elapsed = 16;
    first.reset();
    second.reset();
    Bus left, right;
    auto dispatch = [](auto call) { return call(); };
    Client a(left, dispatch, first.port(), Device::Lan9252);
    Client b(right, dispatch, second.port(), Device::Lan9254);
    auto until = [](const auto& model) { return model.bus.nowUs + budgetUs; };
    constexpr auto ok = OperationCode::Success;
    if (a.startup(until(first)).detail.code != ok || b.startup(until(second)).detail.code != ok)
        return 1;

    // An external reset on the first bus leaves the second available.
    first.reset();
    if (!a.notify(OwnerEvent::ExternalReset) ||
        a.readPdi(until(first)).detail.code != OperationCode::NotReady ||
        b.readPdi(until(second)).value != 0x80 || a.startup(until(first)).detail.code != ok)
        return 1;

    // The fixture supplies two enabled, non-overlapping managers and an opaque image.
    fixture::Bytes stimulus(112, 0xA5);
    if (!second.configureBuffer(2, 0x1100, 112, false, true) ||
        !second.configureBuffer(3, 0x1250, 112, false, false) ||
        b.routeEvents(until(second)).detail.code != ok ||
        !second.networkAccess(2, true, 0, stimulus)) return 1;

    const bool wake = second.alInterrupt();
    if (!wake) return 1;
    const auto rx = b.inspect(incoming, until(second));
    if (!rx.token) return 1;
    const auto pass = b.onWake(*rx.token, rx.status.manager->interruptWrite, until(second));
    if (!pass.received || !pass.residual || pass.residual->pending() ||
        !std::equal(stimulus.begin(), stimulus.end(), pass.received->begin())) return 1;

    const auto tx = b.inspect(outgoing, until(second));
    if (!tx.token) return 1;
    Image bytes{};
    bytes.fill(0x5A);
    const auto sent = b.send(*tx.token, bytes, !tx.status.manager->writeOpen, until(second));
    if (sent.detail.code != ok) return 1;
    b.revoke(); // A mock remap between transactions invalidates every copy.
    if (b.send(*tx.token, bytes, true, until(second)).detail.code != OperationCode::InvalidRequest)
        return 1;

    second.systemNs = 0x1234567887654321ULL;
    const auto clock = b.timestamp(until(second));
    if (!clock.sample) return 1;
    const auto diagnostics = b.snapshot(until(second));
    if (diagnostics.detail.code != ok) return 1;
    std::printf("Simulated LAN9252 restart and LAN9254 handoff, %zu bytes each way, "
                "%u diagnostic exchanges\n", sent.hostBytes, unsigned(diagnostics.detail.attempts));
    return 0;
}
