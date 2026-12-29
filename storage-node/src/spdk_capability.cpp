#include "vtel/spdk_capability.hpp"

#include "vtel/json_util.hpp"

#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <unistd.h>

namespace vtel {
namespace {

bool command_exists(const char* name) {
    const std::string command = std::string("command -v ") + name + " >/dev/null 2>&1";
    return std::system(command.c_str()) == 0;
}

std::uint64_t hugepages_total() {
    std::ifstream in("/proc/meminfo");
    std::string key;
    std::uint64_t value = 0;
    std::string unit;
    while (in >> key >> value >> unit) {
        if (key == "HugePages_Total:") {
            return value;
        }
    }
    return 0;
}

}  // namespace

SpdkCapability probe_spdk_capability() {
    SpdkCapability capability;
    const bool spdk = command_exists("spdk_tgt") || access("/usr/local/include/spdk/nvme.h", R_OK) == 0 ||
                      access("/usr/include/spdk/nvme.h", R_OK) == 0;
    capability.spdk_available = spdk;
    capability.qemu_available = command_exists("qemu-system-x86_64");
    const std::uint64_t pages = hugepages_total();
    capability.hugepages_available = pages > 0;
    capability.system_nvme_present = access("/dev/nvme0n1", F_OK) == 0;
    capability.hugepage_reason = capability.hugepages_available
                                     ? "hugepages are present but are not bound by this laboratory"
                                     : "HugePages_Total is 0; SPDK experiments stay skipped";
    if (!capability.spdk_available) {
        capability.spdk_reason = "SPDK headers and spdk_tgt are not installed on this host";
        capability.spdk_status = "skipped";
    } else {
        capability.spdk_reason = "SPDK is present but the default laboratory still uses SQLite; isolated NVMe is required";
        capability.spdk_status = "available-not-default";
    }
    if (!capability.qemu_available) {
        capability.qemu_reason = "qemu-system-x86_64 is not installed on this host";
        capability.qemu_status = "skipped";
    } else {
        capability.qemu_reason = "QEMU is present; isolated NVMe lab still refuses /dev/nvme* system disks";
        capability.qemu_status = "available-not-run";
    }
    if (capability.system_nvme_present) {
        capability.nvme_policy = "system NVMe /dev/nvme0n1 is present and is never opened";
    }
    return capability;
}

std::string spdk_capability_json(const SpdkCapability& capability) {
    std::ostringstream out;
    out << '{'
        << "\"sqlite_backend\":\"" << json_escape(capability.sqlite_backend) << "\","
        << "\"spdk_available\":" << (capability.spdk_available ? "true" : "false") << ','
        << "\"spdk_status\":\"" << json_escape(capability.spdk_status) << "\","
        << "\"spdk_reason\":\"" << json_escape(capability.spdk_reason) << "\","
        << "\"qemu_available\":" << (capability.qemu_available ? "true" : "false") << ','
        << "\"qemu_status\":\"" << json_escape(capability.qemu_status) << "\","
        << "\"qemu_reason\":\"" << json_escape(capability.qemu_reason) << "\","
        << "\"hugepages_available\":" << (capability.hugepages_available ? "true" : "false") << ','
        << "\"hugepage_reason\":\"" << json_escape(capability.hugepage_reason) << "\","
        << "\"system_nvme_present\":" << (capability.system_nvme_present ? "true" : "false") << ','
        << "\"nvme_policy\":\"" << json_escape(capability.nvme_policy) << "\""
        << '}';
    return out.str();
}

}  // namespace vtel
