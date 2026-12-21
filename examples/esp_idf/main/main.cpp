#include "../../consumer/src/Measurement.h"

#include <cstdio>

extern "C" void app_main() {
    std::printf("LAN925x %s: offline measurement %s\n", lan925x::VERSION,
                example::runExample() ? "ready" : "failed");
}
