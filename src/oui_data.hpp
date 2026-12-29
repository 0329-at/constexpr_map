// SPDX-License-Identifier: LicenseRef-MITNC-1.1
// Copyright (c) 2026 Mewfeuille

#pragma once

#include <array>
#include <cstdint>
#include <string_view>
#include <utility>

// User-generated data header. In a real project this file is produced by your own tooling
// (CSV/registry conversion, build script, etc.); static_map does not care how it is created.
inline constexpr auto OuiData = std::to_array<std::pair<std::int32_t, std::string_view>>({
    {0x000000u, "XEROX CORPORATION"},
    {0x000001u, "XEROX CORPORATION"},
    {0x000002u, "XEROX CORPORATION"},
    {0x000003u, "XEROX CORPORATION"},
    {0x00000Cu, "CISCO SYSTEMS, INC."},
    {0x00000Eu, "FUJITSU LIMITED"},
    {0x00000Fu, "NEXT, INC."},
    {0x000010u, "SYTEK INC."},
});
