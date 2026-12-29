// SPDX-License-Identifier: MIT
// What this computer has that a launch depends on.

#pragma once

#include <string>
#include <string_view>
#include <vector>

/** The numbers in a kernel list such as "0-3,8". */
std::vector<int> coreList(std::string_view text);

/** The fast cores of a processor that mixes fast and slow ones, empty on
 * every other processor. `devices` is /sys/devices, elsewhere in the tests. */
std::vector<int> fastCores(const std::string &devices = "/sys/devices");

/** The full path of a program in the folders of `path`, empty when it is in none. */
std::string programPath(const std::string &name, const std::string &path);
