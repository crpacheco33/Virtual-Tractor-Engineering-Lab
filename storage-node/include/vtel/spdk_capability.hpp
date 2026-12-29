#pragma once

#include <string>

namespace vtel {

struct SpdkCapability {
    bool spdk_available = false;
    bool qemu_available = false;
    bool hugepages_available = false;
    bool system_nvme_present = false;
    std::string sqlite_backend = "sqlite";
    std::string spdk_status = "skipped";
    std::string qemu_status = "skipped";
    std::string nvme_policy = "system disks are refused";
    std::string spdk_reason;
    std::string qemu_reason;
    std::string hugepage_reason;
};

SpdkCapability probe_spdk_capability();
std::string spdk_capability_json(const SpdkCapability& capability);

}  // namespace vtel
