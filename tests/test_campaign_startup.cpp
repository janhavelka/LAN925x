// Fake ESP-IDF 6.1.1 main task (components/freertos/app_startup.c).
#include <cstdio>

extern "C" void app_main();
const char* campaignSeal{};

int main(int argc, char** argv) {
    if (argc != 2) return 1;
    campaignSeal = argv[1];
    app_main();
    std::puts("I (0) main_task: Returned from app_main()");
}
