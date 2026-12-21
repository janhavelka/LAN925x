#include "Measurement.h"

#include <cstdio>

int main() {
    if (!example::runExample()) {
        return 1;
    }
    std::printf("LAN925x %s: 112-byte measurement ready\n", lan925x::VERSION);
    return 0;
}
