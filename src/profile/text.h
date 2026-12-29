// SPDX-License-Identifier: MIT
// Small text helpers shared by the parts that do without Qt.

#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

/** `text` without the blanks around it. */
std::string trimmed(std::string_view text);

/** The parts between each `separator`, empty ones left out. */
std::vector<std::string> split(std::string_view text, char separator);

/** The words of a command line, with quotes and backslashes read as a shell does. */
std::vector<std::string> shellWords(std::string_view text);

/** `word` as a shell would take it back in one piece. */
std::string shellQuoted(const std::string &word);

/** A whole number, or nothing when `text` holds anything else. */
std::optional<int> wholeNumber(std::string_view text);

/** Whether `word` has the form NAME=value of an environment variable. */
bool isVariable(std::string_view word);
