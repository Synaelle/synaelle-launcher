// SPDX-License-Identifier: MIT
// Which game a launcher is starting. Steam and Heroic say so, which is why
// one and the same line works for all of their games.

#pragma once

#include <functional>
#include <string>
#include <vector>

/** Looks up an environment variable, empty when it is not set. */
using Environment = std::function<std::string(const std::string &)>;

/** The profile key of a Steam game. */
std::string steamKey(const std::string &appId);

/** The profile key of the game being started, empty when nothing tells. */
std::string launchedGame(const Environment &environment, const std::vector<std::string> &command);
