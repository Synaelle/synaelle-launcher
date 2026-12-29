// SPDX-License-Identifier: MIT
// The options one by one, to compare a game with the global profile and to
// put a single one back.

#pragma once

#include "profile/profile.h"

#include <array>

struct Field {
    bool (*same)(const Profile &, const Profile &);
    void (*copy)(const Profile &from, Profile &to);
};

template <auto Member>
inline constexpr Field FIELD{
    [](const Profile &a, const Profile &b) { return a.*Member == b.*Member; },
    [](const Profile &from, Profile &to) { to.*Member = from.*Member; },
};

// fastCores is left out on purpose: it helps one game and can slow others
// down, so it never travels between profiles

inline constexpr std::array OPTION_FIELDS{
    &FIELD<&Profile::fpsLimit>,
    &FIELD<&Profile::limitMethod>,
    &FIELD<&Profile::vsync>,
    &FIELD<&Profile::anisotropy>,
    &FIELD<&Profile::gamePerformance>,
    &FIELD<&Profile::wayland>,
    &FIELD<&Profile::hdr>,
    &FIELD<&Profile::dlssUpgrade>,
    &FIELD<&Profile::localShaderCache>,
    &FIELD<&Profile::keepShaderCache>,
    &FIELD<&Profile::discordBridge>,
    &FIELD<&Profile::variables>,
    &FIELD<&Profile::arguments>,
};

inline constexpr std::array HUD_FIELDS{
    &FIELD<&Profile::overlay>,     &FIELD<&Profile::hud>,           &FIELD<&Profile::hudPosition>,
    &FIELD<&Profile::hudTextSize>, &FIELD<&Profile::hudBackground>,
};

/** How many of `fields` are not the same in both. */
template <size_t Count>
int differences(const std::array<const Field *, Count> &fields, const Profile &a,
                const Profile &b) {
    int count = 0;
    for (const Field *field : fields)
        count += field->same(a, b) ? 0 : 1;
    return count;
}

/** Copies every option that may travel between profiles. */
inline void copyOptions(const Profile &from, Profile &to) {
    for (const Field *field : OPTION_FIELDS)
        field->copy(from, to);
    for (const Field *field : HUD_FIELDS)
        field->copy(from, to);
}
