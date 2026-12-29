// SPDX-License-Identifier: LicenseRef-MITNC-1.1
// Copyright (c) 2026 Mewfeuille

#include <static_map.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <map>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#ifndef STATIC_MAP_SCALE_N
#define STATIC_MAP_SCALE_N 100000
#endif

namespace {

volatile std::uint64_t benchmark_sink = 0;

constexpr std::size_t table_keys = STATIC_MAP_SCALE_N;

constexpr int key_for(std::size_t index) noexcept {
    return static_cast<int>(index * 2 + 1);
}

constexpr std::string_view vendor_for(std::size_t index) noexcept {
    constexpr std::string_view vendors[] = {
        "XEROX CORPORATION", "CISCO SYSTEMS, INC.", "INTEL CORPORATION",
        "HUAWEI TECHNOLOGIES CO., LTD."};
    return vendors[index % 4];
}

consteval auto make_oui_like_data() {
    std::array<std::pair<std::int32_t, std::string_view>, table_keys> entries{};
    for (std::size_t index = 0; index < table_keys; ++index) {
        entries[index] = {static_cast<std::int32_t>(key_for(index)), vendor_for(index)};
    }
    return entries;
}

inline constexpr auto ScaleData = make_oui_like_data();
inline constexpr auto ScaleMap = static_map::make_map(ScaleData);
static_assert(ScaleMap.size() == table_keys);
static_assert(ScaleMap.contains(key_for(table_keys - 1)));
static_assert(ScaleMap.at(key_for(12345)) == vendor_for(12345));

std::uint64_t next_random(std::uint64_t& state) {
    state ^= state << 13;
    state ^= state >> 7;
    state ^= state << 17;
    return state;
}

std::vector<int> make_queries(std::size_t count, bool hits, std::uint64_t seed) {
    std::vector<int> queries(count);
    std::uint64_t state = seed;
    for (std::size_t index = 0; index < count; ++index) {
        const std::size_t key_index = static_cast<std::size_t>(
            next_random(state) % static_cast<std::uint64_t>(table_keys));
        queries[index] = hits ? key_for(key_index) : static_cast<int>(key_index * 2);
    }
    return queries;
}

using clock_type = std::chrono::steady_clock;

template<class Lookup>
double bench_lookup(const std::vector<int>& queries, Lookup lookup, int trials) {
    std::uint64_t warmup = 0;
    for (int pass = 0; pass < 8; ++pass) {
        for (const int key : queries) {
            warmup += static_cast<unsigned char>(lookup(key).size());
        }
    }
    benchmark_sink = warmup;

    double best_ns = 1e100;
    for (int trial = 0; trial < trials; ++trial) {
        const auto start = clock_type::now();
        std::uint64_t sum = 0;
        for (const int key : queries) {
            const std::string_view value = lookup(key);
            sum += !value.empty()
                       ? static_cast<std::uint64_t>(value.size()) +
                             static_cast<unsigned char>(value.front())
                       : 1ULL;
        }
        const auto finish = clock_type::now();
        benchmark_sink = sum;
        const double elapsed_ns =
            std::chrono::duration<double, std::nano>(finish - start).count();
        best_ns = std::min(best_ns, elapsed_ns / static_cast<double>(queries.size()));
    }
    return best_ns;
}

void print_row(const char* name, double hit, double miss) {
    std::printf("%-34s %12.2f %12.2f\n", name, hit, miss);
}

}  // namespace

int main() {
    constexpr std::size_t query_count = 262144;
    const auto hits = make_queries(query_count, true, 0x123456789abcdef1ULL);
    const auto misses = make_queries(query_count, false, 0xfedcba9876543210ULL);

    std::unordered_map<int, std::string_view> unordered;
    std::map<int, std::string_view> std_map;
    unordered.reserve(table_keys * 2);
    for (std::size_t index = 0; index < table_keys; ++index) {
        const int key = key_for(index);
        unordered.emplace(key, vendor_for(index));
        std_map.emplace(key, vendor_for(index));
    }

    const auto static_find = [](int key) -> std::string_view {
        const auto it = ScaleMap.find(key);
        return it == ScaleMap.end() ? std::string_view{} : it->second;
    };
    const auto static_unchecked = [](int key) -> std::string_view {
        return ScaleMap.at_unchecked(key);
    };
    const auto unordered_find = [&unordered](int key) -> std::string_view {
        const auto it = unordered.find(key);
        return it == unordered.end() ? std::string_view{} : it->second;
    };
    const auto map_find = [&std_map](int key) -> std::string_view {
        const auto it = std_map.find(key);
        return it == std_map.end() ? std::string_view{} : it->second;
    };

    std::printf("static_map scale probe: N = %zu, bucket_count = %zu, table_size = %zu, "
                "sizeof = %zu bytes\n",
                table_keys, ScaleMap.bucket_count(), ScaleMap.table_size(), sizeof(ScaleMap));
    std::printf("value_type = pair<int32_t, string_view>, minimum of 7 trials, "
                "%zu random queries per column\n",
                query_count);
    std::printf("%-34s %12s %12s\n", "container", "hit ns/op", "miss ns/op");
    print_row("static_map::map",
              bench_lookup(hits, static_find, 7), bench_lookup(misses, static_find, 7));
    std::printf("%-34s %12.2f %12s\n", "static_map::at_unchecked",
                bench_lookup(hits, static_unchecked, 7), "-");
    print_row("std::unordered_map",
              bench_lookup(hits, unordered_find, 7), bench_lookup(misses, unordered_find, 7));
    print_row("std::map",
              bench_lookup(hits, map_find, 7), bench_lookup(misses, map_find, 7));
    return 0;
}
