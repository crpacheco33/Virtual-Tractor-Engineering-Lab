#include "vtel/storage_path.hpp"

#include <sys/stat.h>

namespace vtel {

bool storage_path_is_forbidden(const std::string& path) {
    if (path.empty()) {
        return true;
    }
    if (path.rfind("/dev/", 0) == 0) {
        return true;
    }
    if (path.find("nvme") != std::string::npos) {
        return true;
    }
    struct stat info {};
    if (stat(path.c_str(), &info) == 0 && (S_ISBLK(info.st_mode) || S_ISCHR(info.st_mode))) {
        return true;
    }
    return false;
}

std::string storage_path_reject_reason(const std::string& path) {
    if (storage_path_is_forbidden(path)) {
        return "storage path is a device or system disk and is rejected";
    }
    return {};
}

}  // namespace vtel
