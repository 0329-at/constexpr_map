# static_map

一个 **C++26、header-only、仅编译期** 的静态映射库。整个库只有一个容器类型 `static_map::map`：没有运行时构造、没有动态分配、没有修改接口，也没有第二套容器或外部生成工具链。

你把数据集写成普通的 C++ 常量数组（例如自己生成的 `oui_data.hpp`），`static_map` 在编译期完成去重、最小完美哈希布局搜索，并把最终布局嵌入 `constexpr` 对象：

```cpp
#include <static_map.hpp>
#include "oui_data.hpp"

inline constexpr auto OuiMap = static_map::make_map(OuiData);
```

少量字面量数据也可以直接写成一个花括号初始化列表：

```cpp
#include <static_map.hpp>
#include <cstdint>
#include <string_view>

inline constexpr auto Small = static_map::make_map<std::int32_t, std::string_view>(
    {{32, "xxx"}, {2, "x"}});

static_assert(Small.size() == 2);
static_assert(Small.at(32) == "xxx");
static_assert(Small.at(2) == "x");
```

当前在 **GCC 16.2.0（MSYS2 UCRT64, Windows x86_64）+ xmake 3.1.3** 上验证；编译器需要支持 C++26、`consteval` 以及常量求值中的 placement new / `std::construct_at`。

## 特性

- **单一容器**：只有 `static_map::map`，不可变、不可拷贝、不可移动。
- **最小完美哈希**：对象中恰好保存 `N` 个完整 `value_type` 槽位，没有空槽、`optional` 或占用位。
- **编译期完成全部工作**：哈希种子选择、重复键检查、桶排序、mask 搜索和槽位构造都在 `consteval` 中完成。
- **快速查询**：一次 64 位混合 + 两次依赖访存（mask 加载、槽位加载）+ 一次键比较；`at_unchecked` 在已知键存在时跳过键比较。
- **随机访问迭代器**：`const_iterator` 返回真实 `const value_type&`，支持 `operator[]`、迭代器相减、`<=>`、`std::reverse_iterator` 和 `std::ranges`。
- **可定制策略**：默认支持整数、枚举和 `std::string_view` 键；其他键可提供自定义 `Hash` / `KeyEqual`。
- **零运行时分配**：对象本身和查找过程均不调用分配器。

## 快速开始

### 1. 批量数据：`make_map(OuiData)`

用户数据通常长这样（`src/oui_data.hpp`）：

```cpp
#pragma once

#include <array>
#include <cstdint>
#include <string_view>
#include <utility>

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
```

```cpp
#include <static_map.hpp>
#include "oui_data.hpp"

inline constexpr auto OuiMap = static_map::make_map(OuiData);

static_assert(OuiMap.size() == OuiData.size());
static_assert(OuiMap.at(0x000000) == "XEROX CORPORATION");
static_assert(OuiMap.at_unchecked(0x00000C) == "CISCO SYSTEMS, INC.");
static_assert(OuiMap.contains(0x00000F));
static_assert(!OuiMap.contains(0x123456));

int main() {
    const auto it = OuiMap.find(0x000001);
    return it != OuiMap.end() ? 0 : 1;
}
```

`make_map(OuiData)` 会从 `std::array` 类型自动推导 `Key`、`T` 和 `N`。数据不必是命名空间变量：

```cpp
inline constexpr auto Direct = static_map::make_map(
    std::to_array<std::pair<std::int32_t, std::string_view>>({
        {0x000100u, "DIRECT A"},
        {0x000101u, "DIRECT B"},
    }));

inline constexpr auto DirectData = std::to_array<std::pair<std::int32_t, std::string_view>>({
    {0x000200u, "EXPLICIT A"},
    {0x000201u, "EXPLICIT B"},
});

inline constexpr auto Explicit =
    static_map::make_map<std::int32_t, std::string_view>(DirectData);  // 显式 Key/T，N 仍自动推导
```

### 2. 少量数据：单个花括号初始化列表

整个 `{{k0, v0}, {k1, v1}, ...}` 是一个实参，不是多个独立实参；这使标准 `[temp.deduct.call]` 对 `P'[N]` 的逐元素推导规则可以推导出 `N`，因此没有固定 arity 上限：

```cpp
inline constexpr auto Small = static_map::make_map<std::int32_t, std::string_view>(
    {{32, "xxx"}, {2, "x"}});
```

- 必须显式给出 `Key` 和 `T`；
- 必须使用单个外层花括号（`make_map<int, int>({1, 2}, {3, 4})` 不是合法调用）；
- 空表请使用 `std::array<std::pair<Key, T>, 0>` 或 `std::to_array` 的空数组形式，不能写成 `make_map<Key, T>({})`。

### 3. 自定义 `Hash` / `KeyEqual`

所有直接重载都采用 `<Key, T, Hash, KeyEqual>` 模板参数顺序，`N` 由实参推导：

```cpp
struct stateful_hash {
    int bias;
    constexpr explicit stateful_hash(int b) : bias(b) {}
    constexpr std::uint64_t operator()(int key) const noexcept {
        return static_cast<std::uint64_t>(key + bias);
    }
};

inline constexpr auto IntData = std::to_array<std::pair<int, int>>({{1, 10}, {2, 20}});
inline constexpr auto Custom =
    static_map::make_map<int, int>(IntData, stateful_hash{3});  // 实参形式：支持状态/不可默认构造策略

struct simple_hash {
    constexpr std::uint64_t operator()(int key) const noexcept {
        return static_cast<std::uint64_t>(key) * 0x9e3779b97f4a7c15ULL;
    }
};

inline constexpr auto CustomByTemplate =
    static_map::make_map<int, int, simple_hash>(IntData);  // 模板形式：策略默认构造
```

- 模板参数形式会默认构造策略对象；
- 函数实参形式可传入带状态或不可默认构造的 `Hash` / `KeyEqual` 实例；
- 自定义键若未特化 `static_map::hash<Key>`，需要同时提供 `Hash`；`KeyEqual` 默认是 `std::equal_to<Key>`。

## API

### 工厂函数

```cpp
template<class Key, class T, class Hash = static_map::hash<Key>,
         class KeyEqual = std::equal_to<Key>, std::size_t N>
consteval auto make_map(std::array<std::pair<Key, T>, N> entries,
                        Hash = {}, KeyEqual = {})
    -> map<Key, T, N, Hash, KeyEqual>;

template<class Key, class T, class Hash = static_map::hash<Key>,
         class KeyEqual = std::equal_to<Key>, std::size_t N>
consteval auto make_map(const std::pair<Key, T> (&entries)[N],
                        Hash = {}, KeyEqual = {})
    -> map<Key, T, N, Hash, KeyEqual>;
```

两个重载中 `Key` 和 `T` 可从数组类型推导，`Hash` / `KeyEqual` 可写为模板参数或函数实参，`N` 始终由实参推导，不能显式写成第三个模板参数。部分调用形式：

```cpp
make_map(OuiData);                                          // Key/T/N 全推导
make_map<Key, T>(OuiData);                                  // 显式 Key/T，N 推导
make_map<Key, T, MyHash, MyEqual>(OuiData);                 // 模板策略
make_map(OuiData, MyHash{}, MyEqual{});                     // 函数实参策略
make_map<Key, T>({{k0, v0}, {k1, v1}});                     // 花括号列表，N=2
make_map<Key, T, MyHash, MyEqual>({{k0, v0}, {k1, v1}});    // 列表 + 模板策略
make_map<Key, T>({{k0, v0}, {k1, v1}}, MyHash{}, MyEqual{});// 列表 + 实参策略
```

### 容器类型

```cpp
template<class Key, class T, std::size_t N, class Hash = static_map::hash<Key>,
         class KeyEqual = std::equal_to<Key>>
class map;
```

- **不可变**：拷贝/移动构造和赋值运算符全部删除；通过 `inline constexpr` 对象使用。
- **类型别名**：`key_type`、`mapped_type`、`value_type = std::pair<Key, T>`、`size_type`、`difference_type`、`hasher`、`key_equal`、`iterator = const_iterator`。
- **容量与目录**：
  - `static size()` / `max_size()` / `table_size()` 均返回 `N`；
  - `static empty()`：`N == 0`；
  - `static bucket_count()`：返回 mask 目录桶数 `B`。基础值为 `bit_ceil(ceil(N/2))`；若 `N != 0 && base > 1 && N < (base / 2) * 3`（即 `N` 刚超过 2 的幂，基础取整使桶负载 `N/B < 1.5`），则 `B = base / 2`，使负载回到 `[2, 3)` 并把 mask 目录减半；`N = 0` 时 `B = 1`。例如 `4097 → 2048`、`65537 → 32768`、`98303 → 32768`、`98304 → 65536`、`100000 → 65536`。
  - `seed()` 返回编译期选中的 64 位种子；`hash_function()` / `key_eq()` 返回策略对象副本。
- **查找**（`find` / `contains` / `count` / `at` / `at_unchecked` 均为 `[[nodiscard]]`）：
  - `find(key)`：返回 `const_iterator`，未找到返回 `end()`；
  - `contains(key)`、`count(key)`（0 或 1）；
  - `at(key)`：未找到抛 `std::out_of_range("static_map::map::at: key not found")`；
  - `at_unchecked(key)`：**前置条件：键一定存在**；跳过键比较，仅做目录加载和槽位加载。键不存在时是未定义行为。
- **迭代**：
  - `begin` / `end` / `cbegin` / `cend`；随机访问 `const_iterator`；
  - 满足 `std::random_access_iterator`、`std::ranges::random_access_range<const map>`；
  - `operator*` / `operator->` 返回真实 `const value_type&` / `const value_type*`；
  - 迭代顺序是哈希槽位顺序，不保证键有序。
- **比较**：按逻辑键值比较的 `==`，与输入顺序无关；`!=` 由 C++20 比较重写规则自动提供。

### 要求与编译期诊断

- `N` 必须小于 `UINT32_MAX`（内部使用 32 位下标、计数和掩码）；
- `Key` 与 `T` 需要可拷贝构造，**不要求**可默认构造；
- 键必须唯一（按 `KeyEqual` 判定）；
- `Hash` 必须可从 `const` 对象调用，并返回可转换为 `std::uint64_t` 的值；
- `KeyEqual` 必须可从 `const` 对象调用，并返回可转换为 `bool` 的值；
- 相等键必须产生相同的 `Hash` 值；
- 重复键在编译期抛出 `std::invalid_argument`，消息为 `static_map: duplicate keys are not allowed`；
- 32 个种子尝试内无法完成布局时抛出 `std::runtime_error`（常见于恒定哈希、两个不同键产生相同完整预哈希，或哈希质量很差）；
- `static_map::hash<Key>` 内置支持整数、枚举和 `std::string_view`（FNV-1a 64 位）；其他键类型请特化哈希或传入自定义 `Hash`。

## 工作原理

### 存储布局

```text
masks_ : std::array<std::uint32_t, B>   // B 为 2 的幂，桶负载 N/B 约在 [1.5, 3)
slots_ : std::array<slot, N>           // 恰好 N 个完整 pair<Key, T> 槽位
seed_  : std::uint64_t                 // 编译期选中的主哈希种子
hash_  : Hash                          // [[no_unique_address]]
equal_ : KeyEqual                      // [[no_unique_address]]
```

- `slot` 是包含 `value_type` 与 `char dummy_` 的 union；构建完成后 `N` 个槽位全部激活，析构时逐个销毁。
- 没有空槽、`optional`、占用位或额外间接数组；键值直接存放在最终槽位中。
- mask 目录的自适应规则只在 2 的幂附近生效，使目录不会因为取整到下一个 2 的幂而接近翻倍；查询公式和指令数不变。
- 对 OUI 的 `pair<int32_t, string_view>`（24 B），`N = 1024` 时对象 26,632 B，`N = 4096` 时 106,504 B，`N = 100000` 时 2,662,152 B。

### 编译期构造（`consteval`）

1. 计算每个键的 64 位预哈希 `Hash(key)`。
2. 对最多 32 个候选种子 `seed`：计算 `mixed = mix64(prehash + seed)`；桶下标为低 32 位与 `B - 1` 相与，`h1 = high32(mixed)`。
3. 用计数排序把键按桶分组，并按桶大小降序处理非空桶（不调用 `std::sort`）。
4. **重复键检测**在第一个种子尝试的桶分组后完成：同桶内两两调用 `KeyEqual`，发现重复立即抛 `std::invalid_argument`。
5. **幂次规模的不变量检测**：当 `N` 是 2 的幂时，`(h1 XOR mask) % N` 只取决于 `h1` 的低 `log2(N)` 位；同桶内若两个键在这些位相同则任何 mask 都无法分开，立即换下一个种子。
6. **单键桶**直接落位：任选空闲槽位 `slot`，令 `mask = h1 XOR slot`，则 `(h1 XOR mask) % N == slot`。
7. **多键桶**尝试最多 4,096 个伪随机 32 位 mask，要求桶内键映射到互不相同且未占用的槽位。
8. 全部桶成功后，将 `N` 个键值复制构造到对应槽位；32 个种子都失败则抛 `std::runtime_error`。

### 运行时查找

```text
mixed  = mix64(Hash(key) + seed_)
bucket = low32(mixed) & (B - 1)
mask   = masks_[bucket]                  // load 1
slot   = (high32(mixed) XOR mask) % N
entry  = slots_[slot]                    // load 2（恰好 N 个完整槽位）
found  = KeyEqual(entry.first, key)
```

- 一次 64 位混合 + 两次依赖访存 + 一次键比较；`at_unchecked` 跳过键比较。
- 负载因子为 1：所有槽位都被占用。未命中无法像开放寻址那样靠空槽提前退出，必须读取槽位并比较键；因此键比较是正确性的一部分。
- 这种设计适合键集合在编译期已知、查询频繁且值较大的场景（如 OUI、协议码、枚举名、内建 ID 映射、配置表）。如果未命中占主导，普通 `unordered_map` 的空桶提前退出可能更有优势。

## 编译期成本

环境：GCC 16.2.0（MSYS2 UCRT64）、`-std=c++26 -O2/-O3`。常量求值预算按整个翻译单元累计。

| 规模 | GCC 预算 | 实测/说明 |
| ---: | --- | --- |
| 1,024 键 | 默认 33,554,432 ops 以内 | 小表，通常 1 秒级 |
| 4,096 键 | 基准目标设置 1,000,000,000 ops | `static_map_benchmark` 同时构建 1024 与 4096 键表 |
| 100,000 键 | 8,000,000,000 ops + 2,000,000 loop | `static_map_scale` 实测约 54–56 秒；对象 2,662,152 B |
| 1,000,000 键 | 未直接实测 | 预计需要更大的 ops/loop 预算和更长编译时间（分钟级） |

- 手写 `g++` 时可用：

```powershell
g++ -std=c++26 -O3 -fconstexpr-ops-limit=... -fconstexpr-loop-limit=... your_file.cpp
```

- 构造时间会随键集、`Hash` 质量和种子尝试次数上升；可调 `-fconstexpr-ops-limit=`、`-fconstexpr-loop-limit=`、`-fconstexpr-cache-depth=`。
- 该库的取舍是“编译期多算，运行时少算”：不引入 `#embed` 或外部生成器。

## 性能基准

环境：Windows 10 x64、Intel i7-4700MQ（Haswell，2.4 GHz，L3 6 MB）、GCC 16.2.0（MSYS2 UCRT64）、`-O3 -DNDEBUG -std=c++26`。数据类型为 OUI 风格的 `std::pair<std::int32_t, std::string_view>`；键为 `0..N-1`，值为四个厂商字符串之一；随机键、262,144 次查询、7 次取最好，并含预热。基准结果受 CPU 频率和机器噪声影响，以下为典型量级：

| N | 容器 | 命中 ns/op | 未命中 ns/op |
| ---: | --- | ---: | ---: |
| 1,024 | `static_map::map` | 3.6–3.9 | 2.7 |
| 1,024 | `static_map::at_unchecked` | 3.0–3.1 | — |
| 1,024 | `std::unordered_map` | 10–12 | 9.0 |
| 1,024 | `std::map` | 53–55 | 19–20 |
| 4,096 | `static_map::map` | 3.9–4.1 | 2.7–2.8 |
| 4,096 | `static_map::at_unchecked` | 3.3–3.4 | — |
| 4,096 | `std::unordered_map` | 10.5–10.7 | 9.0–9.5 |
| 4,096 | `std::map` | 76–79 | 19.9–20.4 |
| 100,000 | `static_map::map` | 8.5–10.9 | 6.4–6.8 |
| 100,000 | `static_map::at_unchecked` | 7.5–8.7 | — |
| 100,000 | `std::unordered_map` | 37–45 | 8.8–9.5 |
| 100,000 | `std::map` | 247–294 | 240–295 |

- `static_map` 的命中延迟主要来自一次 64 位混合和两次依赖访存；小表全部驻留缓存时约 3.6–4.1 ns，100k 表受 L3/DRAM 影响约 8.5–10.9 ns。
- OUI 类型每元素 24 字节（`string_view` 16 字节 + key 4 字节 + 填充），对象约 26 字节/元素；`100,000` 键对象为 2,662,152 B。
- 基准源码：[benchmarks/benchmark.cpp](benchmarks/benchmark.cpp)、[benchmarks/scale_probe.cpp](benchmarks/scale_probe.cpp)。

## 构建与测试

```powershell
xmake f -m release -y
xmake -y

xmake run static_map            # 演示程序（src/oui_data.hpp）
xmake run static_map_tests      # 编译期与运行时测试
xmake run static_map_benchmark  # 1024 / 4096 键基准

xmake build static_map_scale    # 可选 100k 目标（默认不构建）
xmake run static_map_scale
```

[xmake.lua](xmake.lua) 会在本地存在 `F:\msys2\ucrt64` 时使用 MSYS2 MinGW 工具链，并为基准/规模目标设置 GCC 常量求值预算；其他环境走 xmake 默认工具链检测。

### CI

[.github/workflows/ci.yml](.github/workflows/ci.yml) 在 `push`、`pull_request` 和 `workflow_dispatch` 时执行：

- **Linux（GCC 16 官方 `gcc:16` 容器）**：release 测试、GLIBCXX 调试测试、演示程序、基准构建与冒烟运行；
- **Windows（MSYS2 UCRT64 GCC）**：同样的测试、GLIBCXX 调试、演示和基准步骤；
- **Formal verification（Ubuntu + Z3）**：安装 `z3-solver` 并运行 `python formal/verify.py` 的机器检查引理。

当前 `xmake run static_map_tests`：**4 个测试用例，2,636 项检查全部通过**。覆盖：

- `OuiData` 的 `make_map(OuiData)` 自动推导、直接数组显式/隐式 Key/T、临时 `std::to_array`、统一策略模板/实参、`make_map<Key, T>({{...}})` 单列表；
- 空表、单元素、2 键、256 键（2 的幂规模）、4,097 键自适应目录表；字符串键、枚举键、自定义键、不可默认构造的键值类型、有状态 `Hash` / `KeyEqual`；
- 自适应桶数边界断言（`65536 / 65537 / 98303 / 98304` → `32768 / 32768 / 32768 / 65536`）；
- 随机访问迭代器、`n + it`、`<=>`、`std::reverse_iterator`、`std::ranges::size/empty/find_if`；
- 编译期诊断：重复键抛 `std::invalid_argument`，恒定哈希导致种子耗尽抛 `std::runtime_error`；
- 零分配验证：替换全局 `operator new` 后查找与遍历期间分配次数为 0；
- 类型特征：不可拷贝、不可移动、不可赋值；
- 形式化属性测试（`tests/test_formal_properties.cpp`）：对所有 `N = 1..64` 的 `consteval` 表检查桶数/负载边界、全部键正确性、缺失键不误报、遍历槽位互异与完整覆盖。

额外验证：

- 使用 `-D_GLIBCXX_DEBUG -D_GLIBCXX_DEBUG_PEDANTIC -D_GLIBCXX_ASSERTIONS` 编译并运行全部测试通过（2,636 项检查）；
- 本机 MSYS2 工具链未安装 `libasan` / `libubsan`，因此未提供 ASan/UBSan 结果；
- 演示程序读取 `src/oui_data.hpp` 并正确输出 OUI 键值；
- 可选的 100k 目标已实际构建并运行（约 54–56 秒编译）；
- 1,000,000 键的纯 `consteval` 构建**未直接验证**，仅给出基于 100k 实测的估算；
- Windows x86_64 已在本机验证；Linux GCC 16 与 Z3 形式化检查由 CI 工作流覆盖（首次推送后执行）；未在 Clang、MSVC、macOS 或 32 位目标上实测。
- 本机 Z3 5.5.0 下 `python formal/verify.py` 的全部引理通过（每条目标性质的否定均为 unsat）。

### 形式化验证

- [formal/verify.py](formal/verify.py)：用 Z3 证明与实现逐位对应的位向量/整数引理，包括槽位范围、单键 mask 公式、桶下标范围、全部 32 个 2 的幂下的取模恒等式与幂次不变量、自适应桶数的 2 的幂性质与负载范围、`used_words` 索引界。运行：
  ```powershell
  python formal/verify.py
  ```
- [docs/FORMAL.md](docs/FORMAL.md)：列出 `try_build` 的循环不变式与手工证明、幂次不变量剪枝可靠性、重复键检测完整性、查找与 `operator==` 的论证、Z3 引理清单及明确假设（`Hash`/`KeyEqual` 一致性、非目标与失败路径）。
- [tests/test_formal_properties.cpp](tests/test_formal_properties.cpp)：在真实 C++ `consteval` 实现上对 `N = 1..64` 做穷举属性检查。

## 限制与设计取舍

- 仅一个容器、仅编译期构造；不提供运行时动态映射、有序查找、修改、节点句柄、`extract`/`merge` 或后备容器。
- 仅使用 C++26 标准库，无第三方依赖；没有模块接口、没有 `#embed`，不关心数据头如何生成。
- 直接数组入口要求 `std::array<std::pair<Key, T>, N>`；花括号列表入口要求单个外层花括号列表，不能传多个独立花括号实参，不能为空列表。
- 不提供自动去重或排序输入；重复键直接编译错误。
- 表为满负载：成员查询必须读取槽位并比较键；`at_unchecked` 在键不存在时是未定义行为；未命中占主导时请考虑其他结构或在外部加过滤。
- 迭代为哈希槽位顺序，不保证键顺序。
- 当 `N` 是 2 的幂时构建器可能需要多次种子尝试；32 次内失败抛 `std::runtime_error`。
- 目录采用 32 位 mask，换来最简的两次访存查找和编译器友好的 `% N`；在极大表和极限缓存压力下，目录仍比理论最紧凑的 MPHF（约 2–3 bits/key）大，但紧凑方案需要更复杂的查询算术，需按目标负载实测后再权衡。
- `N` 必须小于 `UINT32_MAX`；尺寸/下标计算避免了 `N + 1` / `N + 63` 溢出，但 32 位目标未实测；大规模表需要提高 GCC 常量求值预算并接受分钟级编译时间。

## 许可证

本项目采用 **MITNC-1.1（MIT + No Capture License）**，SPDX 标识为 `LicenseRef-MITNC-1.1`，完整条款见 [LICENSE](LICENSE)。

该许可证在 MIT 式宽松授权之上加入针对特定除外主体/行为的权利保留与文本数据挖掘退出条款，属于 **source-available**，并非 OSI 定义的开源许可证；使用、修改或分发前请阅读完整文本。版权人：Mewfeuille。

## 参考资料

- *Modern Minimal Perfect Hashing: A Survey* — <https://arxiv.org/abs/2506.06536>
- *PTHash: Revisiting FCH Minimal Perfect Hashing* — <https://arxiv.org/abs/2104.10402>
- *PHast — Perfect Hashing made fast* — <https://arxiv.org/abs/2504.17918>
- *PtrHash: Minimal Perfect Hashing at RAM Throughput* — <https://arxiv.org/abs/2502.15539>
- *Hash, Displace, and Compress* (CHD) — <https://sources.debian.org/src/cmph/2.0.2-2/papers/esa09.pdf/>
- *P3372R2: constexpr containers and adaptors* — <https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p3372r2.html>
