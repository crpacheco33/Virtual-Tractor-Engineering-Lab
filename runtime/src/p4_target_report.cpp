#include "vtel/freertos_engine_target.hpp"

#include <cstdlib>
#include <iostream>
#include <string>

namespace {

bool command_exists(const char* name) {
    const std::string command = std::string("command -v ") + name + " >/dev/null 2>&1";
    return std::system(command.c_str()) == 0;
}

}  // namespace

int main(int argc, char** argv) {
    const bool qemu = argc > 1 && std::string(argv[1]) == "--qemu";
    if (qemu) {
        if (!command_exists("qemu-system-arm") || !command_exists("arm-none-eabi-gcc")) {
            std::cout << "SKIP qemu-cortex-m: qemu-system-arm and arm-none-eabi-gcc are unavailable\n";
            return 77;
        }
        std::cout << "qemu-cortex-m tools are present but this milestone does not claim a verified board image\n";
        return 77;
    }

    vtel::FreertosEngineTarget::instance();
    std::cout << "target=" << vtel::FreertosEngineTarget::instance().target_name() << '\n';
    std::cout << "freertos_kernel=V11.3.3\n";
    std::cout << "host=linux-posix\n";
    std::cout << "qemu_cortex_m=skipped\n";
    return 0;
}
