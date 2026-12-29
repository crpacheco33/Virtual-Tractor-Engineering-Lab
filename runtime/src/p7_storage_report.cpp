#include "vtel/node_supervisor.hpp"
#include "vtel/spdk_capability.hpp"
#include "vtel/storage_path.hpp"

#include <iostream>
#include <string>

int main(int argc, char** argv) {
    const std::string mode = argc > 1 ? argv[1] : "";
    const vtel::SpdkCapability capability = vtel::probe_spdk_capability();

    if (mode == "--spdk") {
        if (!capability.spdk_available || !capability.hugepages_available) {
            std::cout << "SKIP spdk: " << capability.spdk_reason << "; " << capability.hugepage_reason << '\n';
            return 77;
        }
        std::cout << "spdk=available-not-default\n";
        return 0;
    }
    if (mode == "--qemu") {
        if (!capability.qemu_available) {
            std::cout << "SKIP qemu-nvme: " << capability.qemu_reason << '\n';
            return 77;
        }
        std::cout << "SKIP qemu-nvme: isolated disposable NVMe image is not configured; system disks are refused\n";
        return 77;
    }
    if (mode == "--nvme-guard") {
        if (vtel::storage_path_is_forbidden("/dev/nvme0n1")) {
            std::cout << "rejected=/dev/nvme0n1\n";
            return 0;
        }
        std::cerr << "system nvme path was not rejected\n";
        return 1;
    }

    const std::string benchmark = vtel::run_sqlite_benchmark_json();
    std::cout << "sqlite_benchmark=" << benchmark << '\n';
    std::cout << "capability=" << vtel::spdk_capability_json(capability) << '\n';
    return 0;
}
