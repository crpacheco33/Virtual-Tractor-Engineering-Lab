#include "rt_internal.hpp"

#include <limits.h>
#include <string>
#include <unistd.h>

namespace vtel {

std::string find_helper_binary(const std::string& name) {
    char path[PATH_MAX];
    const ssize_t length = readlink("/proc/self/exe", path, sizeof(path) - 1);
    if (length <= 0) {
        return {};
    }
    path[length] = '\0';
    std::string exe(path);
    const auto slash = exe.find_last_of('/');
    if (slash == std::string::npos) {
        return name;
    }
    return exe.substr(0, slash + 1) + name;
}

}  // namespace vtel
