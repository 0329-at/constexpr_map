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

namespace {

volatile std::uint64_t benchmark_sink = 0;

constexpr std::string_view vendor_for(std::size_t index) noexcept {
    constexpr std::string_view vendors[] = {
        "XEROX CORPORATION", "CISCO SYSTEMS, INC.", "INTEL CORPORATION",
        "HUAWEI TECHNOLOGIES CO., LTD."};
    return vendors[index % 4];
}

template<std::size_t N>
consteval auto make_oui_like_data() {
    std::array<std::pair<std::int32_t, std::string_view>, N> entries{};
    for (std::size_t index = 0; index < N; ++index) {
        entries[index] = {static_cast<std::int32_t>(index), vendor_for(index)};
    }
    return entries;
}

inline constexpr auto data_1024 = make_oui_like_data<1024>();
inline constexpr auto data_4096 = make_oui_like_data<4096>();

inline constexpr auto map_1024 = static_map::make_map(data_1024);
inline constexpr auto map_4096 = static_map::make_map(data_4096);

std::uint64_t next_random(std::uint64_t& state) {
    state ^= state << 13;
    state ^= state >> 7;
    state ^= state << 17;
    return state;
}

std::vector<int> make_queries(int key_space, std::size_t count, bool hits, std::uint64_t seed) {
    std::vector<int> queries(count);
    std::uint64_t state = seed;
    for (std::size_t index = 0; index < count; ++index) {
        const int key = static_cast<int>(
            next_random(state) % static_cast<std::uint64_t>(key_space));
        queries[index] = hits ? key : key + key_space;
    }
    return queries;
}

using clock_type = std::chrono::steady_clock;

template<class Lookup>
double bench_lookup(const std::vector<int>& queries, Lookup lookup, int trials) {
    // Untimed warm-up passes: ramp CPU frequency and bring the small tables into cache.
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

template<class StaticMap>
void run_case(const char* label, const StaticMap& table, int key_space) {
    std::unordered_map<int, std::string_view> unordered;
    std::map<int, std::string_view> std_map;
    unordered.reserve(static_cast<std::size_t>(key_space) * 2);
    for (int key = 0; key < key_space; ++key) {
        const std::string_view value = vendor_for(static_cast<std::size_t>(key));
        unordered.emplace(key, value);
        std_map.emplace(key, value);
    }

    constexpr std::size_t query_count = 262144;
    const auto hits = make_queries(key_space, query_count, true, 0x123456789abcdef1ULL);
    const auto misses = make_queries(key_space, query_count, false, 0xfedcba9876543210ULL);

    const auto static_find = [&table](int key) -> std::string_view {
        const auto it = table.find(key);
        return it == table.end() ? std::string_view{} : it->second;
    };
    const auto static_unchecked = [&table](int key) -> std::string_view {
        return table.at_unchecked(key);
    };
    const auto unordered_find = [&unordered](int key) -> std::string_view {
        const auto it = unordered.find(key);
        return it == unordered.end() ? std::string_view{} : it->second;
    };
    const auto map_find = [&std_map](int key) -> std::string_view {
        const auto it = std_map.find(key);
        return it == std_map.end() ? std::string_view{} : it->second;
    };

    std::printf("\n%s (N = %d, sizeof = %zu bytes, buckets = %zu)\n", label, key_space,
                sizeof(table), table.bucket_count());
    std::printf("%-34s %12s %12s\n", "container", "hit ns/op", "miss ns/op");
    std::printf("%-34s %12.2f %12.2f\n", "static_map::map",
                bench_lookup(hits, static_find, 7), bench_lookup(misses, static_find, 7));
    std::printf("%-34s %12.2f %12s\n", "static_map::at_unchecked",
                bench_lookup(hits, static_unchecked, 7), "-");
    std::printf("%-34s %12.2f %12.2f\n", "std::unordered_map",
                bench_lookup(hits, unordered_find, 7), bench_lookup(misses, unordered_find, 7));
    std::printf("%-34s %12.2f %12.2f\n", "std::map",
                bench_lookup(hits, map_find, 7), bench_lookup(misses, map_find, 7));
}

}  // namespace

int main() {
    std::printf("static_map benchmark: value_type = pair<int32_t, string_view>\n");
    std::printf("Random hit/miss queries, 262144 queries, minimum of 7 trials.\n");
    run_case("OUI-like table 1024", map_1024, 1024);
    run_case("OUI-like table 4096", map_4096, 4096);
    return 0;
}
