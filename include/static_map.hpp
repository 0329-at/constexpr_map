#pragma once

// static_map: a single compile-time-only associative container.
//
// Public API:
//   #include "oui_data.hpp"      // inline constexpr auto OuiData = std::to_array<...>({...});
//   #include <static_map.hpp>
//   inline constexpr auto OuiMap = static_map::make__map<OuiData>();  // or make_map
//   inline constexpr auto M = static_map::make_map<Key, T>({k0, v0}, {k1, v1});  // 1..16 pairs
//
// The map layout is generated entirely during constant evaluation and embedded as a constexpr
// object. There is no runtime construction, no mutable interface and no second container type.

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <iterator>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string_view>
#include <type_traits>
#include <utility>

#define STATIC_MAP_VERSION_MAJOR 1
#define STATIC_MAP_VERSION_MINOR 0
#define STATIC_MAP_VERSION_PATCH 0

#if defined(_MSVC_LANG)
#define STATIC_MAP_CPLUSPLUS _MSVC_LANG
#else
#define STATIC_MAP_CPLUSPLUS __cplusplus
#endif

#if STATIC_MAP_CPLUSPLUS < 202302L
#error "static_map requires C++26 or later"
#endif

namespace static_map {

// Default pre-hash policy. Integral and enum keys use their value; std::string_view keys use
// FNV-1a over their bytes. For any other key type, provide a custom Hash functor:
//
//   static_map::make_map<MyData, MyHash>()
//
// A custom Hash must be constexpr-callable from a const object and return std::uint64_t.
template<class Key>
struct hash {
    static_assert(std::is_integral_v<Key> || std::is_enum_v<Key>,
                  "static_map::hash<Key>: provide a custom constexpr Hash functor returning "
                  "std::uint64_t");

    constexpr std::uint64_t operator()(Key key) const noexcept {
        if constexpr (std::is_enum_v<Key>) {
            return static_cast<std::uint64_t>(static_cast<std::underlying_type_t<Key>>(key));
        } else {
            return static_cast<std::uint64_t>(key);
        }
    }
};

template<>
struct hash<std::string_view> {
    constexpr std::uint64_t operator()(std::string_view key) const noexcept {
        std::uint64_t value = 14695981039346656037ULL;
        for (const char character : key) {
            value ^= static_cast<unsigned char>(character);
            value *= 1099511628211ULL;
        }
        return value;
    }
};

namespace detail {

constexpr std::uint64_t mix64(std::uint64_t value) noexcept {
    value ^= value >> 30;
    value *= 0xbf58476d1ce4e5b9ULL;
    value ^= value >> 27;
    value *= 0x94d049bb133111ebULL;
    value ^= value >> 31;
    return value;
}

// Recognises the user data declaration:
//   inline constexpr auto OuiData =
//       std::to_array<std::pair<Key, T>>({ ... });
// which has type std::array<std::pair<Key, T>, N>.
template<class Data>
struct data_traits;

template<class Key, class T, std::size_t N>
struct data_traits<std::array<std::pair<Key, T>, N>> {
    using key_type = Key;
    using mapped_type = T;
    using value_type = std::pair<Key, T>;
    static constexpr std::size_t size = N;
};

template<const auto& Data>
using data_traits_t = data_traits<std::remove_cvref_t<decltype(Data)>>;

template<const auto& Data>
using data_key_t = typename data_traits_t<Data>::key_type;

template<const auto& Data>
using data_mapped_t = typename data_traits_t<Data>::mapped_type;

template<const auto& Data>
inline constexpr std::size_t data_size_v = data_traits_t<Data>::size;

}  // namespace detail

// The one and only container type of this library: an immutable compile-time map.
//
// Layout:
//   - slots_: exactly N full value_type slots (no optional, no empty slot, no occupancy flag);
//   - masks_: one 32-bit XOR mask per bucket, B = bit_ceil(ceil(N / 2)) buckets;
//   - seed_:   the primary hash seed selected during constant evaluation.
//
// Lookup:
//   mixed  = mix64(hash(key) + seed_)
//   bucket = low32(mixed) & (B - 1)
//   mask   = masks_[bucket]
//   slot   = (high32(mixed) XOR mask) % N
//   entry  = slots_[slot]
//   found  = equal_(entry.first, key)
//
// The hash maps the N keys bijectively onto [0, N): it is a minimal perfect hash for the key set.
template<class Key, class T, std::size_t N, class Hash = hash<Key>,
         class KeyEqual = std::equal_to<Key>>
class map {
public:
    using key_type = Key;
    using mapped_type = T;
    using value_type = std::pair<Key, T>;
    using size_type = std::size_t;
    using difference_type = std::ptrdiff_t;
    using hasher = Hash;
    using key_equal = KeyEqual;

    static constexpr size_type table_size_value = N;
    static constexpr size_type bucket_count_value = N == 0 ? 1 : std::bit_ceil((N + 1) / 2);
    static constexpr size_type max_attempts = 32;
    // An unlucky primary seed can make two keys in one bucket congruent modulo N for every
    // mask; the cap lets the builder abandon that seed quickly and retry the next one.
    static constexpr size_type max_mask_trials = N < 64 ? 64 : 4096;

    static_assert(std::is_copy_constructible_v<value_type>,
                  "static_map requires copy-constructible Key and T");
    static_assert(N <= static_cast<size_type>(std::numeric_limits<std::uint32_t>::max()),
                  "static_map supports at most UINT32_MAX entries");
    static_assert(bucket_count_value <=
                      static_cast<size_type>(std::numeric_limits<std::uint32_t>::max()),
                  "static_map bucket count exceeds 32-bit indices");

private:
    struct slot {
        union {
            char dummy_;
            value_type value;
        };

        constexpr slot() noexcept : dummy_() {}
        constexpr ~slot() {}
    };

    static constexpr std::uint64_t base_seed = 0x9e3779b97f4a7c15ULL;
    static constexpr std::uint64_t mask_trial_constant = 0xd6e8feb86659fd93ULL;
    static constexpr std::size_t used_words = (N + 63) / 64;

    std::array<std::uint32_t, bucket_count_value> masks_{};
    std::array<slot, N> slots_{};
    [[no_unique_address]] hasher hash_{};
    [[no_unique_address]] key_equal equal_{};
    std::uint64_t seed_ = 0;

    constexpr value_type* ptr_at(size_type index) noexcept {
        return std::addressof(slots_[index].value);
    }

    constexpr const value_type* ptr_at(size_type index) const noexcept {
        return std::addressof(slots_[index].value);
    }

    static constexpr std::uint64_t mix(std::uint64_t prehash, std::uint64_t seed) noexcept {
        return detail::mix64(prehash + seed);
    }

    static constexpr size_type bucket_of(std::uint64_t mixed) noexcept {
        return static_cast<size_type>(static_cast<std::uint32_t>(mixed) &
                                      static_cast<std::uint32_t>(bucket_count_value - 1));
    }

    static constexpr size_type slot_of(std::uint32_t high_hash,
                                       std::uint32_t mask) noexcept {
        if constexpr (N == 0) {
            return 0;
        } else {
            return static_cast<size_type>(
                static_cast<std::uint64_t>(high_hash ^ mask) %
                static_cast<std::uint64_t>(table_size_value));
        }
    }

    static constexpr std::uint32_t candidate_mask(std::uint64_t seed, std::uint32_t bucket,
                                                 std::uint32_t trial) noexcept {
        return static_cast<std::uint32_t>(
            detail::mix64(seed ^ mask_trial_constant ^
                          (static_cast<std::uint64_t>(bucket) << 32) ^
                          static_cast<std::uint64_t>(trial)));
    }

    static constexpr bool is_used(const std::array<std::uint64_t, used_words>& used,
                                  size_type slot) noexcept {
        return ((used[slot >> 6] >> (slot & 63U)) & 1ULL) != 0;
    }

    static constexpr void mark_used(std::array<std::uint64_t, used_words>& used,
                                    size_type slot) noexcept {
        used[slot >> 6] |= 1ULL << (slot & 63U);
    }

    constexpr bool try_build(const std::array<value_type, N>& entries,
                             const std::array<std::uint64_t, N>& prehashes,
                             std::uint64_t seed, bool check_duplicates,
                             std::array<std::uint32_t, bucket_count_value>& masks) const {
        if constexpr (N == 0) {
            return true;
        } else {
            std::array<std::uint32_t, N> high_hashes{};
            std::array<std::uint32_t, N> bucket_of_key{};
            std::array<std::uint32_t, bucket_count_value> counts{};

            for (size_type index = 0; index < N; ++index) {
                const std::uint64_t mixed = mix(prehashes[index], seed);
                const std::uint32_t bucket = static_cast<std::uint32_t>(bucket_of(mixed));
                bucket_of_key[index] = bucket;
                high_hashes[index] = static_cast<std::uint32_t>(mixed >> 32);
                ++counts[bucket];
            }

            std::array<std::uint32_t, bucket_count_value + 1> offsets{};
            for (size_type bucket = 0; bucket < bucket_count_value; ++bucket) {
                offsets[bucket + 1] = offsets[bucket] + counts[bucket];
            }

            std::array<std::uint32_t, N> keys_by_bucket{};
            std::array<std::uint32_t, bucket_count_value> cursor{};
            for (size_type bucket = 0; bucket < bucket_count_value; ++bucket) {
                cursor[bucket] = offsets[bucket];
            }
            for (size_type index = 0; index < N; ++index) {
                keys_by_bucket[cursor[bucket_of_key[index]]++] = static_cast<std::uint32_t>(index);
            }

            if (check_duplicates) {
                for (size_type bucket = 0; bucket < bucket_count_value; ++bucket) {
                    const std::uint32_t begin = offsets[bucket];
                    const std::uint32_t length = counts[bucket];
                    for (std::uint32_t first = 0; first < length; ++first) {
                        for (std::uint32_t second = first + 1; second < length; ++second) {
                            if (static_cast<bool>(
                                    equal_(entries[keys_by_bucket[begin + first]].first,
                                           entries[keys_by_bucket[begin + second]].first))) {
                                throw std::invalid_argument(
                                    "static_map: duplicate keys are not allowed");
                            }
                        }
                    }
                }
            }

            // For power-of-two N, (h1 XOR mask) % N depends only on the low log2(N) bits of h1.
            // Keys in the same bucket sharing those bits can never be separated by a mask.
            if constexpr ((N & (N - 1)) == 0) {
                for (size_type bucket = 0; bucket < bucket_count_value; ++bucket) {
                    const std::uint32_t begin = offsets[bucket];
                    const std::uint32_t length = counts[bucket];
                    for (std::uint32_t first = 0; first < length; ++first) {
                        for (std::uint32_t second = first + 1; second < length; ++second) {
                            if (((high_hashes[keys_by_bucket[begin + first]] ^
                                  high_hashes[keys_by_bucket[begin + second]]) &
                                 static_cast<std::uint32_t>(N - 1)) == 0) {
                                return false;
                            }
                        }
                    }
                }
            }

            // Order non-empty buckets by decreasing size via counting distribution.
            std::array<std::uint32_t, N + 1> size_frequency{};
            for (size_type bucket = 0; bucket < bucket_count_value; ++bucket) {
                ++size_frequency[counts[bucket]];
            }
            std::array<std::uint32_t, N + 1> next_position{};
            std::uint32_t position = 0;
            for (size_type size = N; size > 0; --size) {
                next_position[size] = position;
                position += size_frequency[size];
            }
            const std::uint32_t non_empty_buckets = position;
            std::array<std::uint32_t, bucket_count_value> bucket_order{};
            for (size_type bucket = 0; bucket < bucket_count_value; ++bucket) {
                const std::uint32_t length = counts[bucket];
                if (length != 0) {
                    bucket_order[next_position[length]++] = static_cast<std::uint32_t>(bucket);
                }
            }

            std::array<std::uint64_t, used_words> used{};
            std::array<std::uint32_t, N> candidate_slots{};
            size_type free_hint = 0;

            for (size_type order_index = 0; order_index < non_empty_buckets; ++order_index) {
                const std::uint32_t bucket = bucket_order[order_index];
                const std::uint32_t length = counts[bucket];
                const std::uint32_t begin = offsets[bucket];

                // A single-key bucket goes directly to any free slot: choosing
                // mask = high_hash XOR slot makes (high_hash XOR mask) % N == slot.
                if (length == 1) {
                    while (free_hint < N && is_used(used, free_hint)) {
                        ++free_hint;
                    }
                    if (free_hint >= N) {
                        return false;
                    }
                    const std::uint32_t key_index = keys_by_bucket[begin];
                    masks[bucket] = high_hashes[key_index] ^ static_cast<std::uint32_t>(free_hint);
                    mark_used(used, free_hint);
                    continue;
                }

                bool placed = false;
                for (size_type trial = 0; trial < max_mask_trials; ++trial) {
                    const std::uint32_t mask =
                        candidate_mask(seed, bucket, static_cast<std::uint32_t>(trial));
                    bool valid = true;
                    std::uint32_t placed_count = 0;

                    for (std::uint32_t key_position = 0; key_position < length; ++key_position) {
                        const std::uint32_t key_index = keys_by_bucket[begin + key_position];
                        const size_type slot = slot_of(high_hashes[key_index], mask);
                        if (is_used(used, slot)) {
                            valid = false;
                            break;
                        }
                        for (std::uint32_t previous = 0; previous < placed_count; ++previous) {
                            if (candidate_slots[previous] == static_cast<std::uint32_t>(slot)) {
                                valid = false;
                                break;
                            }
                        }
                        if (!valid) {
                            break;
                        }
                        candidate_slots[placed_count++] = static_cast<std::uint32_t>(slot);
                    }

                    if (valid) {
                        masks[bucket] = mask;
                        for (std::uint32_t key_position = 0; key_position < length;
                             ++key_position) {
                            mark_used(used, candidate_slots[key_position]);
                        }
                        placed = true;
                        break;
                    }
                }

                if (!placed) {
                    return false;
                }
            }
            return true;
        }
    }

    constexpr void build(const std::array<value_type, N>& entries) {
        if constexpr (N == 0) {
            seed_ = base_seed;
            return;
        } else {
            std::array<std::uint64_t, N> prehashes{};
            for (size_type index = 0; index < N; ++index) {
                prehashes[index] = static_cast<std::uint64_t>(hash_(entries[index].first));
            }

            for (size_type attempt = 0; attempt < max_attempts; ++attempt) {
                const std::uint64_t seed =
                    base_seed + static_cast<std::uint64_t>(attempt) * 0x9e3779b97f4a7c15ULL;
                std::array<std::uint32_t, bucket_count_value> masks{};
                if (!try_build(entries, prehashes, seed, attempt == 0, masks)) {
                    continue;
                }

                masks_ = masks;
                seed_ = seed;
                for (size_type index = 0; index < N; ++index) {
                    const std::uint64_t mixed = mix(prehashes[index], seed_);
                    const size_type bucket = bucket_of(mixed);
                    const size_type slot = slot_of(static_cast<std::uint32_t>(mixed >> 32),
                                                   masks_[bucket]);
                    std::construct_at(ptr_at(slot), entries[index]);
                }
                return;
            }

            throw std::runtime_error(
                "static_map: failed to build a perfect hash table within 32 seed "
                "attempts; provide a better custom Hash functor");
        }
    }

public:
    class const_iterator {
        friend class map;

        const map* owner_ = nullptr;
        size_type index_ = 0;

        constexpr const_iterator(const map* owner, size_type index) noexcept
            : owner_(owner), index_(index) {}

    public:
        using iterator_concept = std::random_access_iterator_tag;
        using iterator_category = std::random_access_iterator_tag;
        using value_type = typename map::value_type;
        using difference_type = typename map::difference_type;
        using reference = const value_type&;
        using pointer = const value_type*;

        constexpr const_iterator() noexcept = default;

        constexpr reference operator*() const noexcept {
            return *owner_->ptr_at(index_);
        }

        constexpr pointer operator->() const noexcept {
            return owner_->ptr_at(index_);
        }

        constexpr reference operator[](difference_type offset) const noexcept {
            return *(*this + offset);
        }

        constexpr const_iterator& operator++() noexcept {
            ++index_;
            return *this;
        }

        constexpr const_iterator operator++(int) noexcept {
            auto copy = *this;
            ++*this;
            return copy;
        }

        constexpr const_iterator& operator--() noexcept {
            --index_;
            return *this;
        }

        constexpr const_iterator operator--(int) noexcept {
            auto copy = *this;
            --*this;
            return copy;
        }

        constexpr const_iterator& operator+=(difference_type offset) noexcept {
            index_ = static_cast<size_type>(static_cast<difference_type>(index_) + offset);
            return *this;
        }

        constexpr const_iterator& operator-=(difference_type offset) noexcept {
            return *this += -offset;
        }

        friend constexpr const_iterator operator+(const_iterator it,
                                                  difference_type offset) noexcept {
            it += offset;
            return it;
        }

        friend constexpr const_iterator operator+(difference_type offset,
                                                  const_iterator it) noexcept {
            it += offset;
            return it;
        }

        friend constexpr const_iterator operator-(const_iterator it,
                                                  difference_type offset) noexcept {
            it -= offset;
            return it;
        }

        friend constexpr difference_type operator-(const const_iterator& lhs,
                                                   const const_iterator& rhs) noexcept {
            return static_cast<difference_type>(lhs.index_) -
                   static_cast<difference_type>(rhs.index_);
        }

        friend constexpr bool operator==(const const_iterator& lhs,
                                         const const_iterator& rhs) noexcept {
            return lhs.index_ == rhs.index_;
        }

        friend constexpr auto operator<=>(const const_iterator& lhs,
                                          const const_iterator& rhs) noexcept {
            return lhs.index_ <=> rhs.index_;
        }
    };

    using iterator = const_iterator;

    // Prefer static_map::make_map<Data>(). This constructor accepts the same std::array data
    // directly and is only usable during constant evaluation.
    consteval explicit map(const std::array<value_type, N>& entries, Hash hash_value = Hash(),
                           KeyEqual equal_value = KeyEqual())
        : masks_{}, slots_{}, hash_(std::move(hash_value)), equal_(std::move(equal_value)),
          seed_(base_seed) {
        build(entries);
    }

    map(const map&) = delete;
    map(map&&) = delete;
    map& operator=(const map&) = delete;
    map& operator=(map&&) = delete;

    constexpr ~map() {
        for (size_type index = 0; index < N; ++index) {
            std::destroy_at(ptr_at(index));
        }
    }

    [[nodiscard]] static constexpr size_type size() noexcept {
        return N;
    }

    [[nodiscard]] static constexpr size_type max_size() noexcept {
        return N;
    }

    [[nodiscard]] static constexpr bool empty() noexcept {
        return N == 0;
    }

    [[nodiscard]] static constexpr size_type table_size() noexcept {
        return table_size_value;
    }

    [[nodiscard]] static constexpr size_type bucket_count() noexcept {
        return bucket_count_value;
    }

    [[nodiscard]] constexpr const_iterator begin() const noexcept {
        return const_iterator(this, 0);
    }

    [[nodiscard]] constexpr const_iterator end() const noexcept {
        return const_iterator(this, N);
    }

    [[nodiscard]] constexpr const_iterator cbegin() const noexcept {
        return begin();
    }

    [[nodiscard]] constexpr const_iterator cend() const noexcept {
        return end();
    }

    [[nodiscard]] constexpr const_iterator find(const key_type& key) const
        noexcept(noexcept(hash_(key)) && noexcept(equal_(key, key))) {
        if constexpr (N == 0) {
            return end();
        } else {
            const std::uint64_t mixed = mix(static_cast<std::uint64_t>(hash_(key)), seed_);
            const std::uint32_t mask = masks_[bucket_of(mixed)];
            const size_type slot = slot_of(static_cast<std::uint32_t>(mixed >> 32), mask);
            const value_type* entry = ptr_at(slot);
            if (!static_cast<bool>(equal_(entry->first, key))) {
                return end();
            }
            return const_iterator(this, slot);
        }
    }

    [[nodiscard]] constexpr bool contains(const key_type& key) const
        noexcept(noexcept(find(key))) {
        return find(key) != end();
    }

    [[nodiscard]] constexpr size_type count(const key_type& key) const
        noexcept(noexcept(find(key))) {
        return find(key) == end() ? 0 : 1;
    }

    constexpr const mapped_type& at(const key_type& key) const {
        const auto it = find(key);
        if (it == end()) {
            throw std::out_of_range("static_map::map::at: key not found");
        }
        return it->second;
    }

    // Precondition: key is present in the map. Skips the key comparison; the table is full, so
    // only the mask load and the entry load remain.
    constexpr const mapped_type& at_unchecked(const key_type& key) const
        noexcept(noexcept(hash_(key))) {
        if constexpr (N == 0) {
            std::unreachable();
        } else {
            const std::uint64_t mixed = mix(static_cast<std::uint64_t>(hash_(key)), seed_);
            const std::uint32_t mask = masks_[bucket_of(mixed)];
            const size_type slot = slot_of(static_cast<std::uint32_t>(mixed >> 32), mask);
            return ptr_at(slot)->second;
        }
    }

    [[nodiscard]] constexpr std::uint64_t seed() const noexcept {
        return seed_;
    }

    [[nodiscard]] constexpr hasher hash_function() const {
        return hash_;
    }

    [[nodiscard]] constexpr key_equal key_eq() const {
        return equal_;
    }

    friend constexpr bool operator==(const map& lhs, const map& rhs) {
        if constexpr (N == 0) {
            return true;
        } else {
            for (const auto& entry : rhs) {
                const auto it = lhs.find(entry.first);
                if (it == lhs.end() || !(it->second == entry.second)) {
                    return false;
                }
            }
            return true;
        }
    }
};

// Creates the compile-time map from a namespace-scope constexpr variable:
//
//   inline constexpr auto OuiData = std::to_array<std::pair<std::int32_t, std::string_view>>({
//       {0x000000u, "XEROX CORPORATION"},
//       ...
//   });
//   inline constexpr auto OuiMap = static_map::make_map<OuiData>();
//
// Optional template arguments allow custom hash/equality policies:
//   static_map::make_map<OuiData, MyHash, MyEqual>();
template<const auto& Data, class Hash = hash<detail::data_key_t<Data>>,
         class KeyEqual = std::equal_to<detail::data_key_t<Data>>>
consteval auto make_map()
    -> map<detail::data_key_t<Data>, detail::data_mapped_t<Data>, detail::data_size_v<Data>,
           Hash, KeyEqual> {
    return map<detail::data_key_t<Data>, detail::data_mapped_t<Data>,
               detail::data_size_v<Data>, Hash, KeyEqual>(Data, Hash{}, KeyEqual{});
}

// Alias matching the make__map spelling used by some call sites; logically identical to
// make_map.
template<const auto& Data, class Hash = hash<detail::data_key_t<Data>>,
         class KeyEqual = std::equal_to<detail::data_key_t<Data>>>
consteval auto make__map()
    -> map<detail::data_key_t<Data>, detail::data_mapped_t<Data>, detail::data_size_v<Data>,
           Hash, KeyEqual> {
    return make_map<Data, Hash, KeyEqual>();
}

// Direct inline-data overloads. N is deduced from the std::array argument:
//
//   inline constexpr auto M = static_map::make_map(
//       std::to_array<std::pair<std::int32_t, std::string_view>>({
//           {0x000000u, "XEROX CORPORATION"},
//           ...
//       }));
//
// or with explicit Key/T:
//
//   inline constexpr auto M =
//       static_map::make_map<std::int32_t, std::string_view>(
//           std::to_array<std::pair<std::int32_t, std::string_view>>({ ... }));
template<class Key, class T, std::size_t N, class Hash = hash<Key>,
         class KeyEqual = std::equal_to<Key>>
consteval auto make_map(std::array<std::pair<Key, T>, N> entries, Hash hash_value = Hash(),
                        KeyEqual equal_value = KeyEqual())
    -> map<Key, T, N, Hash, KeyEqual> {
    return map<Key, T, N, Hash, KeyEqual>(entries, std::move(hash_value),
                                          std::move(equal_value));
}

template<class Key, class T, std::size_t N, class Hash = hash<Key>,
         class KeyEqual = std::equal_to<Key>>
consteval auto make__map(std::array<std::pair<Key, T>, N> entries, Hash hash_value = Hash(),
                         KeyEqual equal_value = KeyEqual())
    -> map<Key, T, N, Hash, KeyEqual> {
    return map<Key, T, N, Hash, KeyEqual>(entries, std::move(hash_value),
                                          std::move(equal_value));
}

// Inline braced-pair overloads. A braced-init-list cannot deduce a template parameter pack, so
// standard C++ cannot accept an arbitrary number of separate brace arguments in one function
// template. These overloads cover 1 through 16 pairs; use the std::array form above for larger
// tables:
//
//   inline constexpr auto M = static_map::make_map<std::int32_t, std::string_view>(
//       {32, "xxx"}, {2, "x"});
//
// Custom policies are supplied as the trailing template arguments:
//   static_map::make_map<Key, T, MyHash, MyEqual>({...}, {...});
namespace detail {
template<class Key, class T, std::size_t N, class Hash, class KeyEqual>
consteval auto make_map_from_entries(std::array<std::pair<Key, T>, N> entries)
    -> map<Key, T, N, Hash, KeyEqual> {
    return map<Key, T, N, Hash, KeyEqual>(entries, Hash{}, KeyEqual{});
}
}  // namespace detail

#define STATIC_MAP_DETAIL_DEFINE_PAIR_OVERLOAD(count, params, ...)                        \
    template<class Key, class T, class Hash = hash<Key>,                                  \
             class KeyEqual = std::equal_to<Key>>                                         \
    consteval auto make_map params -> map<Key, T, count, Hash, KeyEqual> {                \
        return detail::make_map_from_entries<Key, T, count, Hash, KeyEqual>(              \
            std::array<std::pair<Key, T>, count>{{__VA_ARGS__}});                         \
    }                                                                                     \
    template<class Key, class T, class Hash = hash<Key>,                                  \
             class KeyEqual = std::equal_to<Key>>                                         \
    consteval auto make__map params -> map<Key, T, count, Hash, KeyEqual> {               \
        return detail::make_map_from_entries<Key, T, count, Hash, KeyEqual>(              \
            std::array<std::pair<Key, T>, count>{{__VA_ARGS__}});                         \
    }

STATIC_MAP_DETAIL_DEFINE_PAIR_OVERLOAD(
    1, (std::pair<Key, T> p0), p0)
STATIC_MAP_DETAIL_DEFINE_PAIR_OVERLOAD(
    2, (std::pair<Key, T> p0, std::pair<Key, T> p1), p0, p1)
STATIC_MAP_DETAIL_DEFINE_PAIR_OVERLOAD(
    3, (std::pair<Key, T> p0, std::pair<Key, T> p1, std::pair<Key, T> p2), p0, p1, p2)
STATIC_MAP_DETAIL_DEFINE_PAIR_OVERLOAD(
    4, (std::pair<Key, T> p0, std::pair<Key, T> p1, std::pair<Key, T> p2,
        std::pair<Key, T> p3), p0, p1, p2, p3)
STATIC_MAP_DETAIL_DEFINE_PAIR_OVERLOAD(
    5, (std::pair<Key, T> p0, std::pair<Key, T> p1, std::pair<Key, T> p2,
        std::pair<Key, T> p3, std::pair<Key, T> p4), p0, p1, p2, p3, p4)
STATIC_MAP_DETAIL_DEFINE_PAIR_OVERLOAD(
    6, (std::pair<Key, T> p0, std::pair<Key, T> p1, std::pair<Key, T> p2,
        std::pair<Key, T> p3, std::pair<Key, T> p4, std::pair<Key, T> p5), p0, p1, p2, p3, p4,
    p5)
STATIC_MAP_DETAIL_DEFINE_PAIR_OVERLOAD(
    7, (std::pair<Key, T> p0, std::pair<Key, T> p1, std::pair<Key, T> p2,
        std::pair<Key, T> p3, std::pair<Key, T> p4, std::pair<Key, T> p5,
        std::pair<Key, T> p6), p0, p1, p2, p3, p4, p5, p6)
STATIC_MAP_DETAIL_DEFINE_PAIR_OVERLOAD(
    8, (std::pair<Key, T> p0, std::pair<Key, T> p1, std::pair<Key, T> p2,
        std::pair<Key, T> p3, std::pair<Key, T> p4, std::pair<Key, T> p5,
        std::pair<Key, T> p6, std::pair<Key, T> p7), p0, p1, p2, p3, p4, p5, p6, p7)
STATIC_MAP_DETAIL_DEFINE_PAIR_OVERLOAD(
    9, (std::pair<Key, T> p0, std::pair<Key, T> p1, std::pair<Key, T> p2,
        std::pair<Key, T> p3, std::pair<Key, T> p4, std::pair<Key, T> p5,
        std::pair<Key, T> p6, std::pair<Key, T> p7, std::pair<Key, T> p8), p0, p1, p2, p3, p4,
    p5, p6, p7, p8)
STATIC_MAP_DETAIL_DEFINE_PAIR_OVERLOAD(
    10, (std::pair<Key, T> p0, std::pair<Key, T> p1, std::pair<Key, T> p2,
         std::pair<Key, T> p3, std::pair<Key, T> p4, std::pair<Key, T> p5,
         std::pair<Key, T> p6, std::pair<Key, T> p7, std::pair<Key, T> p8,
         std::pair<Key, T> p9), p0, p1, p2, p3, p4, p5, p6, p7, p8, p9)
STATIC_MAP_DETAIL_DEFINE_PAIR_OVERLOAD(
    11, (std::pair<Key, T> p0, std::pair<Key, T> p1, std::pair<Key, T> p2,
         std::pair<Key, T> p3, std::pair<Key, T> p4, std::pair<Key, T> p5,
         std::pair<Key, T> p6, std::pair<Key, T> p7, std::pair<Key, T> p8,
         std::pair<Key, T> p9, std::pair<Key, T> p10), p0, p1, p2, p3, p4, p5, p6, p7, p8, p9,
    p10)
STATIC_MAP_DETAIL_DEFINE_PAIR_OVERLOAD(
    12, (std::pair<Key, T> p0, std::pair<Key, T> p1, std::pair<Key, T> p2,
         std::pair<Key, T> p3, std::pair<Key, T> p4, std::pair<Key, T> p5,
         std::pair<Key, T> p6, std::pair<Key, T> p7, std::pair<Key, T> p8,
         std::pair<Key, T> p9, std::pair<Key, T> p10, std::pair<Key, T> p11), p0, p1, p2, p3, p4,
    p5, p6, p7, p8, p9, p10, p11)
STATIC_MAP_DETAIL_DEFINE_PAIR_OVERLOAD(
    13, (std::pair<Key, T> p0, std::pair<Key, T> p1, std::pair<Key, T> p2,
         std::pair<Key, T> p3, std::pair<Key, T> p4, std::pair<Key, T> p5,
         std::pair<Key, T> p6, std::pair<Key, T> p7, std::pair<Key, T> p8,
         std::pair<Key, T> p9, std::pair<Key, T> p10, std::pair<Key, T> p11,
         std::pair<Key, T> p12), p0, p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12)
STATIC_MAP_DETAIL_DEFINE_PAIR_OVERLOAD(
    14, (std::pair<Key, T> p0, std::pair<Key, T> p1, std::pair<Key, T> p2,
         std::pair<Key, T> p3, std::pair<Key, T> p4, std::pair<Key, T> p5,
         std::pair<Key, T> p6, std::pair<Key, T> p7, std::pair<Key, T> p8,
         std::pair<Key, T> p9, std::pair<Key, T> p10, std::pair<Key, T> p11,
         std::pair<Key, T> p12, std::pair<Key, T> p13), p0, p1, p2, p3, p4, p5, p6, p7, p8, p9,
    p10, p11, p12, p13)
STATIC_MAP_DETAIL_DEFINE_PAIR_OVERLOAD(
    15, (std::pair<Key, T> p0, std::pair<Key, T> p1, std::pair<Key, T> p2,
         std::pair<Key, T> p3, std::pair<Key, T> p4, std::pair<Key, T> p5,
         std::pair<Key, T> p6, std::pair<Key, T> p7, std::pair<Key, T> p8,
         std::pair<Key, T> p9, std::pair<Key, T> p10, std::pair<Key, T> p11,
         std::pair<Key, T> p12, std::pair<Key, T> p13, std::pair<Key, T> p14), p0, p1, p2, p3, p4,
    p5, p6, p7, p8, p9, p10, p11, p12, p13, p14)
STATIC_MAP_DETAIL_DEFINE_PAIR_OVERLOAD(
    16, (std::pair<Key, T> p0, std::pair<Key, T> p1, std::pair<Key, T> p2,
         std::pair<Key, T> p3, std::pair<Key, T> p4, std::pair<Key, T> p5,
         std::pair<Key, T> p6, std::pair<Key, T> p7, std::pair<Key, T> p8,
         std::pair<Key, T> p9, std::pair<Key, T> p10, std::pair<Key, T> p11,
         std::pair<Key, T> p12, std::pair<Key, T> p13, std::pair<Key, T> p14,
         std::pair<Key, T> p15), p0, p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14,
    p15)

#undef STATIC_MAP_DETAIL_DEFINE_PAIR_OVERLOAD

}  // namespace static_map
