// SPDX-License-Identifier: LicenseRef-MITNC-1.1
// Copyright (c) 2026 Mewfeuille

#include <static_map.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <map>
#include <ranges>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

#include "test_framework.hpp"

// ---- user data and the exact intended API ----

inline constexpr auto OuiData = std::to_array<std::pair<std::int32_t, std::string_view>>({
    {0x000000u, "XEROX CORPORATION"},
    {0x000001u, "XEROX CORPORATION"},
    {0x000002u, "XEROX CORPORATION"},
    {0x000003u, "XEROX CORPORATION"},
});

// Array-call form: works for both generated-header variables and inline temporaries.
inline constexpr auto OuiMap = static_map::make_map(OuiData);

using oui_map_type = std::remove_cv_t<decltype(OuiMap)>;
static_assert(std::same_as<oui_map_type,
                           static_map::map<std::int32_t, std::string_view, 4>>);
static_assert(static_map::map<std::int32_t, std::string_view, 4>::size() == 4);
static_assert(OuiMap.size() == 4);
static_assert(OuiMap.table_size() == 4);
static_assert(OuiMap.bucket_count() == 2);
static_assert(!OuiMap.empty());
static_assert(!std::is_copy_constructible_v<oui_map_type>);
static_assert(!std::is_move_constructible_v<oui_map_type>);
static_assert(!std::is_copy_assignable_v<oui_map_type>);
static_assert(!std::is_move_assignable_v<oui_map_type>);
static_assert(std::random_access_iterator<oui_map_type::const_iterator>);
static_assert(std::ranges::random_access_range<const oui_map_type>);
static_assert(std::same_as<oui_map_type::iterator, oui_map_type::const_iterator>);
static_assert(std::same_as<decltype(*OuiMap.begin()),
                           const std::pair<std::int32_t, std::string_view>&>);

static_assert(OuiMap.at(0x000000) == "XEROX CORPORATION");
static_assert(OuiMap.at(0x000001) == "XEROX CORPORATION");
static_assert(OuiMap.at(0x000002) == "XEROX CORPORATION");
static_assert(OuiMap.at(0x000003) == "XEROX CORPORATION");
static_assert(OuiMap.at_unchecked(0x000002) == "XEROX CORPORATION");
static_assert(OuiMap.find(0x000001) != OuiMap.end());
static_assert(OuiMap.find(0x000001)->first == 0x000001);
static_assert(OuiMap.find(0x000004) == OuiMap.end());
static_assert(OuiMap.contains(0x000003));
static_assert(!OuiMap.contains(0x123456));
static_assert(!OuiMap.contains(-1));
static_assert(OuiMap.count(0x000000) == 1);
static_assert(OuiMap.count(0x000004) == 0);
static_assert(OuiMap.seed() != 0);
static_assert(OuiMap.hash_function()(0x000002) == static_map::hash<std::int32_t>{}(0x000002));
static_assert(OuiMap.key_eq()(1, 1));

// Input order does not change logical equality.
inline constexpr auto OuiDataReordered = std::to_array<std::pair<std::int32_t, std::string_view>>({
    {0x000003u, "XEROX CORPORATION"},
    {0x000001u, "XEROX CORPORATION"},
    {0x000000u, "XEROX CORPORATION"},
    {0x000002u, "XEROX CORPORATION"},
});
inline constexpr auto OuiMapReordered = static_map::make_map(OuiDataReordered);
static_assert(OuiMap == OuiMapReordered);

inline constexpr auto OuiDataDifferent = std::to_array<std::pair<std::int32_t, std::string_view>>({
    {0x000000u, "XEROX CORPORATION"},
    {0x000001u, "XEROX CORPORATION"},
    {0x000002u, "XEROX CORPORATION"},
    {0x000003u, "CISCO SYSTEMS, INC."},
});
static_assert(OuiMap != static_map::make_map(OuiDataDifferent));

// ---- direct inline data overloads (std::array argument, N deduced) ----

inline constexpr auto DirectArrayData = std::to_array<std::pair<std::int32_t, std::string_view>>({
    {0x000100u, "DIRECT A"},
    {0x000101u, "DIRECT B"},
    {0x000102u, "DIRECT C"},
});

// Explicit Key/T; N deduced from the std::array argument.
inline constexpr auto DirectMapExplicit =
    static_map::make_map<std::int32_t, std::string_view>(DirectArrayData);
inline constexpr auto DirectMapExplicitUnified =
    static_map::make_map<std::int32_t, std::string_view>(OuiData);
static_assert(DirectMapExplicitUnified == OuiMap);
static_assert(DirectMapExplicit.size() == 3);
static_assert(DirectMapExplicit.at(0x000100) == "DIRECT A");
static_assert(DirectMapExplicit.at_unchecked(0x000102) == "DIRECT C");
static_assert(!DirectMapExplicit.contains(0x000103));

// No explicit template arguments; Key/T/N all deduced from the array.
inline constexpr auto DirectMapDeduced = static_map::make_map(
    std::to_array<std::pair<std::int32_t, std::string_view>>({
        {0x000200u, "DEDUCED A"},
        {0x000201u, "DEDUCED B"},
    }));
static_assert(DirectMapDeduced.size() == 2);
static_assert(DirectMapDeduced.at(0x000201) == "DEDUCED B");

// Inline temporary array with explicit Key/T.
inline constexpr auto DirectMapTemporary = static_map::make_map<std::int32_t, std::string_view>(
    std::to_array<std::pair<std::int32_t, std::string_view>>({
        {0x000300u, "TEMP A"},
        {0x000301u, "TEMP B"},
    }));
static_assert(DirectMapTemporary.size() == 2);
static_assert(DirectMapTemporary.at(0x000300) == "TEMP A");

// ---- inline braced-list overloads (single initializer-list argument, no arity cap) ----

inline constexpr auto BracedListMap = static_map::make_map<std::int32_t, std::string_view>(
    {{32, "xxx"}, {2, "x"}});
using braced_list_map_type = std::remove_cv_t<decltype(BracedListMap)>;
static_assert(std::same_as<braced_list_map_type,
                           static_map::map<std::int32_t, std::string_view, 2>>);
static_assert(BracedListMap.size() == 2);
static_assert(BracedListMap.at(32) == "xxx");
static_assert(BracedListMap.at(2) == "x");
static_assert(BracedListMap.at_unchecked(2) == "x");
static_assert(BracedListMap.contains(32));
static_assert(!BracedListMap.contains(3));
static_assert(BracedListMap.find(2) != BracedListMap.end());

inline constexpr auto BracedListSingle = static_map::make_map<int, int>({{7, 70}});
static_assert(BracedListSingle.size() == 1);
static_assert(BracedListSingle.at(7) == 70);
static_assert(!BracedListSingle.contains(8));

inline constexpr auto BracedListTwenty = static_map::make_map<int, int>(
    {{0, 100}, {1, 101}, {2, 102}, {3, 103}, {4, 104}, {5, 105}, {6, 106}, {7, 107},
     {8, 108}, {9, 109}, {10, 110}, {11, 111}, {12, 112}, {13, 113}, {14, 114},
     {15, 115}, {16, 116}, {17, 117}, {18, 118}, {19, 119}});
static_assert(BracedListTwenty.size() == 20);
constexpr bool braced_list_twenty_is_complete() {
    for (int key = 0; key < 20; ++key) {
        if (BracedListTwenty.at(key) != 100 + key ||
            BracedListTwenty.at_unchecked(key) != 100 + key ||
            !BracedListTwenty.contains(key) || BracedListTwenty.count(key) != 1) {
            return false;
        }
    }
    return !BracedListTwenty.contains(20);
}
static_assert(braced_list_twenty_is_complete());

constexpr bool iteration_is_complete() {
    bool seen[4] = {};
    int count = 0;
    for (const auto& [key, value] : OuiMap) {
        if (key < 0 || key >= 4) {
            return false;
        }
        const auto index = static_cast<std::size_t>(key);
        if (seen[index]) {
            return false;
        }
        if (value != "XEROX CORPORATION") {
            return false;
        }
        seen[index] = true;
        ++count;
    }
    return count == 4 && seen[0] && seen[1] && seen[2] && seen[3];
}
static_assert(iteration_is_complete());

constexpr bool iterator_operations_work() {
    if (std::ranges::distance(OuiMap.begin(), OuiMap.end()) != 4) {
        return false;
    }
    if ((OuiMap.end() - OuiMap.begin()) != 4) {
        return false;
    }
    if (std::ranges::size(OuiMap) != 4 || std::ranges::empty(OuiMap)) {
        return false;
    }
    if (!((OuiMap.begin() <=> OuiMap.end()) < 0)) {
        return false;
    }
    auto it = OuiMap.begin();
    it += 2;
    if (it - OuiMap.begin() != 2 || it[1] != *(it + 1) || 2 + OuiMap.begin() != it) {
        return false;
    }
    --it;
    if (it != OuiMap.begin() + 1) {
        return false;
    }
    auto reverse = std::reverse_iterator<oui_map_type::const_iterator>(OuiMap.end());
    if (reverse->second != "XEROX CORPORATION") {
        return false;
    }
    auto found = std::ranges::find_if(OuiMap, [](const auto& entry) {
        return entry.first == 0x000002;
    });
    return found != OuiMap.end() && found->second == "XEROX CORPORATION";
}
static_assert(iterator_operations_work());

// ---- empty / single / small tables ----

inline constexpr std::array<std::pair<int, int>, 0> EmptyData{};
inline constexpr auto EmptyMap = static_map::make_map(EmptyData);
static_assert(std::ranges::size(EmptyMap) == 0);
static_assert(std::ranges::empty(EmptyMap));
static_assert(EmptyMap.empty());
static_assert(EmptyMap.size() == 0);
static_assert(EmptyMap.table_size() == 0);
static_assert(EmptyMap.begin() == EmptyMap.end());
static_assert(!EmptyMap.contains(0));
static_assert(EmptyMap.find(0) == EmptyMap.end());
static_assert(EmptyMap == static_map::make_map(EmptyData));

inline constexpr std::array<std::pair<int, int>, 1> SingleData{{{7, 70}}};
inline constexpr auto SingleMap = static_map::make_map(SingleData);
static_assert(SingleMap.size() == 1);
static_assert(SingleMap.at(7) == 70);
static_assert(SingleMap.at_unchecked(7) == 70);
static_assert(!SingleMap.contains(8));
static_assert(SingleMap.begin()->first == 7);

inline constexpr std::array<std::pair<int, int>, 2> TwoData{{{1, 11}, {2, 22}}};
inline constexpr auto TwoMap = static_map::make_map(TwoData);
static_assert(TwoMap.size() == 2);
static_assert(TwoMap.at(1) == 11 && TwoMap.at(2) == 22);
static_assert(!TwoMap.contains(3));

// ---- string keys and enum keys ----

inline constexpr auto StringData = std::to_array<std::pair<std::string_view, int>>({
    {"alpha", 1}, {"beta", 2}, {"gamma", 3}, {"delta", 4}, {"epsilon", 5}});
inline constexpr auto StringMap = static_map::make_map(StringData);
static_assert(StringMap.size() == 5);
static_assert(StringMap.at("alpha") == 1);
static_assert(StringMap.at(std::string_view{"epsilon"}) == 5);
static_assert(StringMap.at_unchecked("gamma") == 3);
static_assert(StringMap.contains("beta"));
static_assert(!StringMap.contains("zeta"));
static_assert(!StringMap.contains("alp"));
static_assert(StringMap.find("delta")->second == 4);

enum class color : std::uint8_t { red = 1, green = 2, blue = 3 };
inline constexpr std::array<std::pair<color, int>, 3> ColorData{{{color::red, 0xff0000},
    {color::green, 0x00ff00}, {color::blue, 0x0000ff}}};
inline constexpr auto ColorMap = static_map::make_map(ColorData);
static_assert(ColorMap.at(color::green) == 0x00ff00);
static_assert(!ColorMap.contains(static_cast<color>(9)));

// ---- custom key, hash and equality ----

struct custom_key {
    int value;

    friend constexpr bool operator==(const custom_key&, const custom_key&) = default;
};

struct custom_key_hash {
    constexpr std::uint64_t operator()(const custom_key& key) const noexcept {
        return static_cast<std::uint64_t>(key.value) * 0x9e3779b97f4a7c15ULL;
    }
};

inline constexpr std::array<std::pair<custom_key, int>, 3> CustomData{{{custom_key{11}, 110},
    {custom_key{22}, 220}, {custom_key{33}, 330}}};
inline constexpr auto CustomMap = static_map::make_map<custom_key, int, custom_key_hash>(CustomData);
static_assert(CustomMap.at(custom_key{22}) == 220);
static_assert(CustomMap.at_unchecked(custom_key{33}) == 330);
static_assert(CustomMap.contains(custom_key{11}));
static_assert(!CustomMap.contains(custom_key{44}));

struct custom_equal {
    constexpr bool operator()(const custom_key& lhs, const custom_key& rhs) const noexcept {
        return lhs.value == rhs.value;
    }
};

inline constexpr auto CustomMapWithEqual =
    static_map::make_map<custom_key, int, custom_key_hash, custom_equal>(CustomData);
static_assert(CustomMapWithEqual.at(custom_key{11}) == 110);

inline constexpr auto DirectCustomMap = static_map::make_map<custom_key, int>(
    std::to_array<std::pair<custom_key, int>>({{custom_key{5}, 50}, {custom_key{6}, 60}}),
    custom_key_hash{});
static_assert(DirectCustomMap.size() == 2);
static_assert(DirectCustomMap.at(custom_key{6}) == 60);
static_assert(!DirectCustomMap.contains(custom_key{7}));

inline constexpr auto DirectCustomBracedMap =
    static_map::make_map<custom_key, int, custom_key_hash, custom_equal>(
        {{custom_key{5}, 50}, {custom_key{6}, 60}});
static_assert(DirectCustomBracedMap.size() == 2);
static_assert(DirectCustomBracedMap.at(custom_key{6}) == 60);
static_assert(!DirectCustomBracedMap.contains(custom_key{7}));

inline constexpr auto DirectCustomBracedMapArgs =
    static_map::make_map<custom_key, int>(
        {{custom_key{5}, 50}, {custom_key{6}, 60}}, custom_key_hash{}, custom_equal{});
static_assert(DirectCustomBracedMapArgs == DirectCustomBracedMap);


// ---- non-default-constructible key/value and stateful policies ----

struct no_default_key {
    int value;
    constexpr explicit no_default_key(int v) : value(v) {}
    friend constexpr bool operator==(const no_default_key&, const no_default_key&) = default;
};

struct no_default_hash {
    constexpr std::uint64_t operator()(const no_default_key& key) const noexcept {
        return static_cast<std::uint64_t>(key.value) * 0x9e3779b97f4a7c15ULL;
    }
};

struct no_default_value {
    int value;
    constexpr explicit no_default_value(int v) : value(v) {}
};

inline constexpr auto NoDefaultBraced =
    static_map::make_map<no_default_key, no_default_value, no_default_hash>(
        {{no_default_key{1}, no_default_value{10}},
         {no_default_key{2}, no_default_value{20}}});
static_assert(NoDefaultBraced.size() == 2);
static_assert(NoDefaultBraced.at(no_default_key{2}).value == 20);

inline constexpr auto NoDefaultArrayData =
    std::to_array<std::pair<no_default_key, no_default_value>>(
        {{no_default_key{3}, no_default_value{30}}, {no_default_key{4}, no_default_value{40}}});
inline constexpr auto NoDefaultArray =
    static_map::make_map<no_default_key, no_default_value, no_default_hash>(NoDefaultArrayData);
static_assert(NoDefaultArray.size() == 2);
static_assert(NoDefaultArray.at(no_default_key{4}).value == 40);

struct stateful_hash {
    int bias;
    constexpr explicit stateful_hash(int b) : bias(b) {}
    constexpr std::uint64_t operator()(int key) const noexcept {
        return static_cast<std::uint64_t>(key + bias);
    }
};

struct stateful_equal {
    int bias;
    constexpr explicit stateful_equal(int b) : bias(b) {}
    constexpr bool operator()(int lhs, int rhs) const noexcept {
        return lhs + bias == rhs + bias;
    }
};

inline constexpr auto StatefulBraced = static_map::make_map<int, int>(
    {{1, 10}, {2, 20}}, stateful_hash{3}, stateful_equal{4});
static_assert(StatefulBraced.size() == 2);
static_assert(StatefulBraced.at(2) == 20);
static_assert(StatefulBraced.hash_function().bias == 3);
static_assert(StatefulBraced.key_eq().bias == 4);

inline constexpr auto StatefulArrayData = std::to_array<std::pair<int, int>>({{5, 50}, {6, 60}});
inline constexpr auto StatefulArray = static_map::make_map<int, int>(
    StatefulArrayData, stateful_hash{3}, stateful_equal{4});
static_assert(StatefulArray.at(6) == 60);
static_assert(StatefulArray.hash_function().bias == 3);
static_assert(StatefulArray.key_eq().bias == 4);

// ---- compile-time diagnostics ----

inline constexpr std::array<std::pair<int, int>, 3> DuplicateData{{{1, 10}, {2, 20}, {1, 30}}};

consteval bool rejects_duplicate_keys() {
    try {
        auto bad = static_map::make_map(DuplicateData);
        return bad.size() == 0;
    } catch (const std::invalid_argument&) {
        return true;
    }
}
static_assert(rejects_duplicate_keys());

consteval bool rejects_duplicate_pair_keys() {
    try {
        auto bad = static_map::make_map<int, int>({{1, 10}, {1, 20}});
        return bad.size() == 0;
    } catch (const std::invalid_argument&) {
        return true;
    }
}
static_assert(rejects_duplicate_pair_keys());

struct constant_hash {
    constexpr std::uint64_t operator()(int) const noexcept {
        return 42;
    }
};

inline constexpr std::array<std::pair<int, int>, 2> ConstantHashData{{{1, 10}, {2, 20}}};

consteval bool rejects_unplaceable_hash() {
    try {
        auto bad = static_map::make_map(ConstantHashData, constant_hash{});
        return bad.size() == 0;
    } catch (const std::runtime_error&) {
        return true;
    }
}
static_assert(rejects_unplaceable_hash());

// ---- generated 256-entry table (power-of-two size) ----

constexpr int generated_key(std::size_t index) noexcept {
    return static_cast<int>(index * 2 + 1);
}

constexpr int generated_value(std::size_t index) noexcept {
    return static_cast<int>(index * 3 + 1);
}

template<std::size_t N>
consteval auto make_generated_data() {
    std::array<std::pair<int, int>, N> entries{};
    for (std::size_t index = 0; index < N; ++index) {
        entries[index] = {generated_key(index), generated_value(index)};
    }
    return entries;
}

inline constexpr auto GeneratedData = make_generated_data<256>();
inline constexpr auto GeneratedMap = static_map::make_map(GeneratedData);
static_assert(GeneratedMap.size() == 256);
static_assert(GeneratedMap.table_size() == 256);
static_assert(GeneratedMap.bucket_count() == 128);

constexpr bool generated_table_is_complete() {
    for (std::size_t index = 0; index < 256; ++index) {
        const int key = generated_key(index);
        const int value = generated_value(index);
        if (GeneratedMap.at(key) != value || GeneratedMap.at_unchecked(key) != value ||
            !GeneratedMap.contains(key) || GeneratedMap.count(key) != 1) {
            return false;
        }
    }
    for (int missing = 0; missing < 512; missing += 2) {
        if (GeneratedMap.contains(missing)) {
            return false;
        }
    }
    return true;
}
static_assert(generated_table_is_complete());

// ---- adaptive mask directory for sizes just above powers of two ----

static_assert(static_map::map<int, int, 65536>::bucket_count() == 32768);
static_assert(static_map::map<int, int, 65537>::bucket_count() == 32768);
static_assert(static_map::map<int, int, 98303>::bucket_count() == 32768);
static_assert(static_map::map<int, int, 98304>::bucket_count() == 65536);

consteval auto make_adaptive_data() {
    std::array<std::pair<int, int>, 4097> entries{};
    for (std::size_t index = 0; index < entries.size(); ++index) {
        entries[index] = {static_cast<int>(index), static_cast<int>(index * 5 + 7)};
    }
    return entries;
}
inline constexpr auto AdaptiveData = make_adaptive_data();
inline constexpr auto AdaptiveMap = static_map::make_map(AdaptiveData);
static_assert(AdaptiveMap.size() == 4097);
static_assert(AdaptiveMap.bucket_count() == 2048);
static_assert(AdaptiveMap.at(0) == 7);
static_assert(AdaptiveMap.at(4096) == 4096 * 5 + 7);
static_assert(AdaptiveMap.contains(2048));
static_assert(!AdaptiveMap.contains(-1));

// ---- runtime tests ----

TEST_CASE(static_map_runtime_oui_lookup_iteration_and_errors) {
    CHECK_EQ(OuiMap.size(), 4U);
    CHECK_EQ(OuiMap.table_size(), 4U);
    CHECK_EQ(OuiMap.bucket_count(), 2U);
    CHECK_EQ(OuiMap.at(0x000000), std::string_view{"XEROX CORPORATION"});
    CHECK_EQ(OuiMap.at_unchecked(0x000003), std::string_view{"XEROX CORPORATION"});
    CHECK(OuiMap.contains(0x000002));
    CHECK(!OuiMap.contains(0x000004));
    CHECK_EQ(OuiMap.count(0x000001), 1U);
    CHECK_EQ(OuiMap.count(0x000004), 0U);
    CHECK_THROWS_AS(OuiMap.at(0x000004), std::out_of_range);
    CHECK(OuiMap.find(0x000004) == OuiMap.end());
    CHECK(OuiMap.find(0x000003) != OuiMap.end());
    CHECK_EQ(OuiMap.find(0x000003)->second, std::string_view{"XEROX CORPORATION"});

    std::map<int, std::string_view> visited;
    for (const auto& [key, value] : OuiMap) {
        CHECK(visited.emplace(key, value).second);
    }
    CHECK_EQ(visited.size(), 4U);
    CHECK_EQ(visited.at(0x000000), std::string_view{"XEROX CORPORATION"});
    CHECK_EQ(visited.at(0x000003), std::string_view{"XEROX CORPORATION"});

    const auto found = std::ranges::find_if(OuiMap, [](const auto& entry) {
        return entry.first == 0x000002;
    });
    CHECK(found != OuiMap.end());
    CHECK_EQ(found->second, std::string_view{"XEROX CORPORATION"});
    CHECK_EQ(std::ranges::distance(OuiMap), 4);

    auto it = OuiMap.begin();
    it += 2;
    CHECK_EQ(it - OuiMap.begin(), 2);
    CHECK(it[1] == *(it + 1));
    --it;
    CHECK(it == OuiMap.begin() + 1);

    CHECK(OuiMap == OuiMapReordered);
    CHECK(OuiMap != static_map::make_map(OuiDataDifferent));
    CHECK_EQ(OuiMap.seed(), OuiMapReordered.seed());
    CHECK(OuiMap.hash_function()(3) == static_map::hash<std::int32_t>{}(3));
    CHECK(OuiMap.key_eq()(3, 3));
}

TEST_CASE(static_map_runtime_generated_table) {
    for (std::size_t index = 0; index < 256; ++index) {
        const int key = generated_key(index);
        const int value = generated_value(index);
        const auto it = GeneratedMap.find(key);
        CHECK(it != GeneratedMap.end());
        if (it != GeneratedMap.end()) {
            CHECK_EQ(it->first, key);
            CHECK_EQ(it->second, value);
        }
        CHECK_EQ(GeneratedMap.at(key), value);
        CHECK_EQ(GeneratedMap.at_unchecked(key), value);
    }
    for (int missing = 0; missing < 512; missing += 2) {
        CHECK(GeneratedMap.find(missing) == GeneratedMap.end());
        CHECK(!GeneratedMap.contains(missing));
    }

    bool adaptive_ok = true;
    for (std::size_t index = 0; index < 4097; ++index) {
        const int key = static_cast<int>(index);
        const int value = static_cast<int>(index * 5 + 7);
        if (AdaptiveMap.at(key) != value || AdaptiveMap.at_unchecked(key) != value ||
            !AdaptiveMap.contains(key)) {
            adaptive_ok = false;
            break;
        }
    }
    CHECK(adaptive_ok);
    CHECK_EQ(AdaptiveMap.bucket_count(), 2048U);
    CHECK_EQ(AdaptiveMap.size(), 4097U);

    std::map<int, int> visited;
    for (const auto& [key, value] : GeneratedMap) {
        CHECK(visited.emplace(key, value).second);
    }
    CHECK_EQ(visited.size(), 256U);
    for (std::size_t index = 0; index < 256; ++index) {
        const auto it = visited.find(generated_key(index));
        CHECK(it != visited.end());
        if (it != visited.end()) {
            CHECK_EQ(it->second, generated_value(index));
        }
    }
}

TEST_CASE(static_map_runtime_strings_enums_custom_and_small) {
    CHECK_EQ(StringMap.at(std::string_view{"gamma"}), 3);
    CHECK_EQ(StringMap.at_unchecked(std::string_view{"beta"}), 2);
    CHECK(StringMap.contains(std::string_view{"epsilon"}));
    CHECK(!StringMap.contains(std::string_view{"epsilon!"}));
    CHECK(!StringMap.contains(std::string_view{"alph"}));
    CHECK_THROWS_AS(StringMap.at(std::string_view{"missing"}), std::out_of_range);

    std::string dynamic_key = "delta";
    CHECK(StringMap.contains(std::string_view{dynamic_key}));
    CHECK_EQ(StringMap.find(std::string_view{dynamic_key})->second, 4);
    dynamic_key[0] = 'x';
    CHECK(!StringMap.contains(std::string_view{dynamic_key}));

    CHECK_EQ(ColorMap.at(color::red), 0xff0000);
    CHECK_EQ(ColorMap.at_unchecked(color::blue), 0x0000ff);
    CHECK(!ColorMap.contains(color{}));

    CHECK_EQ(CustomMap.at(custom_key{11}), 110);
    CHECK_EQ(CustomMap.at_unchecked(custom_key{33}), 330);
    CHECK(CustomMap.contains(custom_key{22}));
    CHECK(!CustomMap.contains(custom_key{23}));
    CHECK_THROWS_AS(CustomMap.at(custom_key{44}), std::out_of_range);
    CHECK_EQ(CustomMapWithEqual.at(custom_key{11}), 110);

    CHECK_EQ(SingleMap.at(7), 70);
    CHECK_EQ(TwoMap.at(2), 22);
    CHECK_EQ(EmptyMap.find(1), EmptyMap.end());
    CHECK_THROWS_AS(EmptyMap.at(1), std::out_of_range);

    CHECK_EQ(BracedListMap.size(), 2U);
    CHECK_EQ(BracedListMap.at(32), std::string_view{"xxx"});
    CHECK_EQ(BracedListMap.at_unchecked(2), std::string_view{"x"});
    CHECK(BracedListMap.find(2) != BracedListMap.end());
    CHECK(!BracedListMap.contains(3));
    CHECK_THROWS_AS(BracedListMap.at(3), std::out_of_range);
    CHECK_EQ(BracedListSingle.at(7), 70);
    CHECK_EQ(BracedListTwenty.size(), 20U);
    CHECK_EQ(BracedListTwenty.at(19), 119);
    CHECK_EQ(DirectCustomBracedMap.at(custom_key{5}), 50);
    CHECK_EQ(NoDefaultBraced.at(no_default_key{2}).value, 20);
    CHECK_EQ(NoDefaultArray.at(no_default_key{4}).value, 40);
    CHECK_EQ(StatefulBraced.at(2), 20);
    CHECK_EQ(StatefulBraced.hash_function().bias, 3);
    CHECK_EQ(StatefulBraced.key_eq().bias, 4);
    CHECK_EQ(StatefulArray.at(6), 60);
}

TEST_CASE(static_map_runtime_zero_allocation) {
    const std::size_t before = testfw::global_new_calls();
    std::uint64_t sum = 0;
    for (std::size_t index = 0; index < 256; ++index) {
        const int key = generated_key(index);
        sum += static_cast<std::uint64_t>(GeneratedMap.find(key)->second);
        sum += static_cast<std::uint64_t>(GeneratedMap.at_unchecked(key));
    }
    for (const auto& entry : OuiMap) {
        sum += static_cast<std::uint64_t>(entry.second.size());
    }
    for (const auto& entry : StringMap) {
        sum += static_cast<std::uint64_t>(entry.second);
    }
    const std::size_t after = testfw::global_new_calls();
    CHECK(sum != 0);
    CHECK_EQ(after, before);

    bool threw = false;
    try {
        static_cast<void>(OuiMap.at(0x000004));
    } catch (const std::out_of_range&) {
        threw = true;
    }
    CHECK(threw);
}
