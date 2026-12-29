// SPDX-License-Identifier: MIT
// The launcher without its window, for terminals and shortcuts.

#pragma once

#include <QStringList>

/** Runs a command and gives the exit code of the program. */
int runCommand(const QStringList &words);
