// SPDX-License-Identifier: MIT
// What this computer has, see machine.h.

#include "profile/machine.h"

#include "profile/files.h"
#include "profile/text.h"

#include <unistd.h>

std::vector<int> coreList(std::string_view text) {
    std::vector<int> cores;
    for (const std::string &range : split(text, ',')) {
        const size_t dash = range.find('-');
        const auto first = wholeNumber(std::string_view(range).substr(0, dash));
        const auto last = dash == std::string::npos
                              ? first
                              : wholeNumber(std::string_view(range).substr(dash + 1));
        if (!first || !last || *first < 0 || *last - *first > 4096)
            return {};
        for (int core = *first; core <= *last; ++core)
            cores.push_back(core);
    }
    return cores;
}

std::vector<int> fastCores(const std::string &devices) {
    // the kernel makes these two only for Intel processors with both kinds of cores
    const auto fast = readFile(devices + "/cpu_core/cpus");
    const auto slow = readFile(devices + "/cpu_atom/cpus");
    if (!fast || !slow || coreList(*slow).empty())
        return {};
    return coreList(*fast);
}

std::string programPath(const std::string &name, const std::string &path) {
    for (const std::string &folder : split(path, ':')) {
        std::string file = folder + "/" + name;
        if (access(file.c_str(), X_OK) == 0)
            return file;
    }
    return {};
}
