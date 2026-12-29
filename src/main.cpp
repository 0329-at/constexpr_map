// SPDX-License-Identifier: LicenseRef-MITNC-1.1
// Copyright (c) 2026 Mewfeuille

#include <static_map.hpp>

#include <iostream>
#include <string_view>

#include "oui_data.hpp"

// The whole API: one compile-time-only container, generated from user data.
inline constexpr auto OuiMap = static_map::make_map(OuiData);

static_assert(OuiMap.size() == OuiData.size());
static_assert(OuiMap.table_size() == OuiData.size());
static_assert(OuiMap.at(0x000000) == "XEROX CORPORATION");
static_assert(OuiMap.at_unchecked(0x00000C) == "CISCO SYSTEMS, INC.");
static_assert(OuiMap.contains(0x00000F));
static_assert(!OuiMap.contains(0x123456));

int main() {
    std::cout << "OuiMap: " << OuiMap.size() << " entries, " << OuiMap.bucket_count()
              << " buckets, seed=" << OuiMap.seed() << '\n';
    for (const int key : {0x000000, 0x00000C, 0x000010}) {
        const auto it = OuiMap.find(key);
        if (it != OuiMap.end()) {
            std::cout << "  0x" << std::hex << key << std::dec << " -> " << it->second << '\n';
        }
    }
    return OuiMap.at(0x00000F) == "NEXT, INC." ? 0 : 1;
}
