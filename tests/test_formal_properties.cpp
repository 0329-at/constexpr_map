// SPDX-License-Identifier: LicenseRef-MITNC-1.1
// Copyright (c) 2026 Mewfeuille

#include <static_map.hpp>

#include <array>
#include <cstddef>
#include <type_traits>
#include <utility>

namespace {

template<std::size_t N>
consteval bool verify_small_table() {
    static_assert(N >= 1);
    std::array<std::pair<int, int>, N> entries{};
    for (std::size_t index = 0; index < N; ++index) {
        entries[index] = {static_cast<int>(index * 2 + 1),
                          static_cast<int>(index * 3 + 7)};
    }
    const auto table = static_map::make_map(entries);
    using table_type = std::remove_cv_t<decltype(table)>;

    constexpr std::size_t buckets = table_type::bucket_count();
    if constexpr (buckets == 0 || (buckets & (buckets - 1)) != 0) {
        return false;
    }
    if constexpr (N <= 2) {
        if constexpr (buckets != 1) {
            return false;
        }
    } else if constexpr (2 * N < 3 * buckets || N >= 3 * buckets) {
        return false;
    }
    if (table.size() != N || table.table_size() != N || table.empty()) {
        return false;
    }

    std::array<unsigned char, N> seen{};
    std::size_t count = 0;
    for (const auto& entry : table) {
        if (entry.first <= 0 || (entry.first & 1) == 0) {
            return false;
        }
        const std::size_t index = static_cast<std::size_t>((entry.first - 1) / 2);
        if (index >= N || seen[index] != 0) {
            return false;
        }
        if (entry.first != static_cast<int>(index * 2 + 1) ||
            entry.second != static_cast<int>(index * 3 + 7)) {
            return false;
        }
        if (!table.contains(entry.first) || table.count(entry.first) != 1 ||
            table.find(entry.first) == table.end() ||
            table.at(entry.first) != entry.second ||
            table.at_unchecked(entry.first) != entry.second) {
            return false;
        }
        seen[index] = 1;
        ++count;
    }
    if (count != N) {
        return false;
    }

    for (std::size_t index = 0; index < N; ++index) {
        const int missing = static_cast<int>(index * 2);
        if (table.contains(missing) || table.count(missing) != 0 ||
            table.find(missing) != table.end()) {
            return false;
        }
    }

    if (static_cast<std::size_t>(table.end() - table.begin()) != N) {
        return false;
    }
    if (N >= 2 && (*table.begin()).first == (*(table.begin() + 1)).first) {
        return false;
    }
    return true;
}

template<std::size_t N>
consteval bool verify_small_tables() {
    if constexpr (N == 0) {
        return true;
    } else {
        return verify_small_table<N>() && verify_small_tables<N - 1>();
    }
}

static_assert(verify_small_tables<64>());

}  // namespace
