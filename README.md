# static_map

一个 **C++26、header-only、仅编译期** 的映射库。整个库只有一个容器类型 `static_map::map`，没有运行时容器、没有多套策略类型、没有 `#embed`，也不需要额外的生成工具链。

用户自己负责把大量数据生成成普通 C++ 头文件（例如 `oui_data.hpp`），库只做一件事：

```cpp
#include <static_map.hpp>
#include "oui_data.hpp"

inline constexpr auto OuiMap = static_map::make__map<OuiData>();
// 等价拼写：static_map::make_map<OuiData>() 也可以。
```

要求编译器支持 C++26（`__cplusplus >= 202302L`）、`consteval`、引用类型的非类型模板参数以及常量求值中的 placement new / `std::construct_at`。当前在 **GCC 16.2.0 (MSYS2 UCRT64, Windows x86_64) + xmake 3.1.3** 上验证。

## 快速开始

用户生成的数据头文件（`oui_data.hpp`）：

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
    // ...
});
```

使用：

```cpp
#include <static_map.hpp>
#include "oui_data.hpp"

inline constexpr auto OuiMap = static_map::make__map<OuiData>();

static_assert(OuiMap.size() == OuiData.size());
static_assert(OuiMap.at(0x000000) == "XEROX CORPORATION");
static_assert(OuiMap.at_unchecked(0x000003) == "XEROX CORPORATION");
static_assert(OuiMap.contains(0x000002));
static_assert(!OuiMap.contains(0x123456));

int main() {
    auto it = OuiMap.find(0x000001);
    return it != OuiMap.end() ? 0 : 1;
}
```

`OuiData` 的生成方式（CSV、注册表、构建脚本等）由用户自行决定；库只要求它是一个命名空间作用域、具有静态存储期的 `std::array<std::pair<Key, T>, N>` 常量对象，例如 `inline constexpr auto`。完整示例见 [src/oui_data.hpp](src/oui_data.hpp) 与 [src/main.cpp](src/main.cpp)。

### 直接内联数据（不经 `OuiData` 变量）

也可以用 `std::to_array` 直接传入数据；`N` 从数组类型推导：

```cpp
inline constexpr auto direct = static_map::make_map(
    std::to_array<std::pair<std::int32_t, std::string_view>>({
        {0x000100u, "DIRECT A"},
        {0x000101u, "DIRECT B"},
    }));

// 或显式写出 Key/T，N 仍由数组推导：
inline constexpr auto direct_explicit =
    static_map::make_map<std::int32_t, std::string_view>(
        std::to_array<std::pair<std::int32_t, std::string_view>>({
            {0x000200u, "EXPLICIT A"},
            {0x000201u, "EXPLICIT B"},
        }));
```

### 花括号初始化列表（无固定 arity 上限）

少量数据可以直接写成一个花括号初始化列表，不需要 `std::to_array`：

```cpp
inline constexpr auto small = static_map::make_map<std::int32_t, std::string_view>(
    {{32, "xxx"}, {2, "x"}});

static_assert(small.size() == 2);
static_assert(small.at(32) == "xxx");
static_assert(small.at(2) == "x");
static_assert(!small.contains(3));
```

- `Key` 和 `T` 由前两个显式模板参数给出；整个 `{{k0, v0}, {k1, v1}, ...}` 必须是一个花括号初始化列表实参。
- 形参类型是 `const std::pair<Key, T> (&)[N]`：依据 `[temp.deduct.call]` 对 `P'[N]` 与单个非空初始化列表的逐元素推导规则，`N` 直接推导为 pair 的个数，不设固定 arity 上限（只受编译器数组大小与常量求值资源限制）。`make__map<Key, T>({{...}, {...}})` 是等价拼写。
- 自定义策略可以通过后续模板参数给出，也可以作为函数实参传入：
  ```cpp
  inline constexpr auto custom1 = static_map::make_map<Key, T, MyHash, MyEqual>(
      {{k0, v0}, {k1, v1}});
  inline constexpr auto custom2 = static_map::make_map<Key, T>(
      {{k0, v0}, {k1, v1}}, MyHash{}, MyEqual{});
  ```
- 注意：`make_map<Key, T>({32, "xxx"}, {2, "x"})`（多个独立花括号实参）与 `make_map<Key, T>({{32, "xxx"}, {2, "x"}})`（单个花括号初始化列表实参）语法不同；后者把整个列表作为一个实参交给数组引用形参，因此可以由标准规则推导出 `N`。

**关于 `static_map::make_map<std::int32_t, std::string_view> data{ ... };`：** 把 `make_map` 当作变量类型（类模板）仍然不可行：它需要 `<Key, T, N>` 三个模板参数，而 C++ 的 CTAD 不支持“显式给出前两个参数、再自动推导剩余 `N`”。函数调用形式请使用上面的花括号初始化列表写法或 `std::to_array(...)` 包装。

### 统一调用形式

把“命名空间常量”和“直接内联数据”统一成 `std::array` 后，调用同一个数组重载即可；直接内联数据还支持单个花括号初始化列表：

```cpp
// 用户生成的头文件
inline constexpr auto OuiData = std::to_array<std::pair<std::int32_t, std::string_view>>({ ... });
inline constexpr auto OuiMap = static_map::make_map(OuiData);

// 直接内联数组（无需先声明变量）
inline constexpr auto direct = static_map::make_map(
    std::to_array<std::pair<std::int32_t, std::string_view>>({ ... }));

// 少量内联数据：单个花括号初始化列表（无固定 arity 上限）
inline constexpr auto small = static_map::make_map<std::int32_t, std::string_view>(
    {{32, "xxx"}, {2, "x"}});

// 数组形式也可以显式指定 Key/T，N 仍由数组类型推导：
inline constexpr auto a = static_map::make_map<std::int32_t, std::string_view>(OuiData);
inline constexpr auto b = static_map::make_map<std::int32_t, std::string_view>(
    std::to_array<std::pair<std::int32_t, std::string_view>>({ ... }));
```

旧的引用模板入口 `make__map<OuiData>()` / `make_map<OuiData>()` 继续保留；大规模数据推荐 `make_map(array)`，少量字面量推荐花括号初始化列表形式。

## 构建与运行

```powershell
xmake f -m release -y
xmake -y

xmake run static_map            # 读取 src/oui_data.hpp 的演示程序
xmake run static_map_tests      # 编译期与运行时测试
xmake run static_map_benchmark  # OUI 类型（pair<int32_t, string_view>）基准
```

可选的 100,000 键规模探测目标默认不参与构建，自带更大的 GCC 常量求值预算：

```powershell
xmake build static_map_scale
xmake run static_map_scale
```

[xmake.lua](xmake.lua) 中的常量求值预算：

| 目标 | `-fconstexpr-ops-limit` | `-fconstexpr-loop-limit` | 说明 |
| --- | ---: | ---: | --- |
| `static_map` / `static_map_tests` | 默认（33,554,432） | 默认 | 小中规模表在默认预算内编译 |
| `static_map_benchmark` | 1,000,000,000 | 默认 | 同一翻译单元内构建 1024 与 4096 键的 OUI 类型表 |
| `static_map_scale`（可选） | 8,000,000,000 | 2,000,000 | 100,000 键 `static_map`，约 1 分钟编译 |

规模更大时直接提高 GCC 参数即可，不需要 #embed 或其他格式：

```powershell
g++ -std=c++26 -O3 -fconstexpr-ops-limit=... -fconstexpr-loop-limit=... your_file.cpp
```

## API

### 工厂函数

```cpp
template<const auto& Data,
         class Hash = static_map::hash<data_key_t<Data>>,
         class KeyEqual = std::equal_to<data_key_t<Data>>>
consteval auto make__map()   // 等价拼写：make_map()
    -> map<data_key_t<Data>, data_mapped_t<Data>, data_size_v<Data>, Hash, KeyEqual>;

// 两个直接内联重载共享相同的 <Key, T, Hash, KeyEqual> 模板参数顺序，
// N 始终由实参推导（函数模板允许推导参数位于默认参数之后）：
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

- `static_map::make__map<OuiData>()`（等价拼写 `static_map::make_map<OuiData>()`）：命名空间常量数据入口。
- 直接内联数组重载：`static_map::make_map(std::array<std::pair<Key,T>, N>, Hash = {}, KeyEqual = {})`，以及 `make__map` 同名重载；支持显式 `Key/T` 和策略（`make_map<Key,T>(array)`、`make_map<Key,T,MyHash,MyEqual>(array)`）或全部由数组/实参推导。
- 花括号初始化列表重载：`make_map<Key, T>({{k0, v0}, ...})` / `make__map<Key, T>({{k0, v0}, ...})`，整个初始化列表是单个实参，形参为 `const std::pair<Key, T> (&)[N]`；`N` 由列表元素个数推导，不设固定 arity 上限。
- 两个直接内联重载统一使用 `<Key, T, Hash, KeyEqual>` 模板参数顺序，`N` 始终由数组或初始化列表推导，不作为显式模板参数提供（旧式 `make_map<Key, T, N>(array)` 不再支持）。
- 可选自定义哈希/相等策略：`static_map::make__map<OuiData, MyHash, MyEqual>()`、`make_map<OuiData, MyHash, MyEqual>()`，直接重载的模板参数（`<Key, T, MyHash, MyEqual>(...)`）或函数实参（`(array, MyHash{}, MyEqual{})`、`({{...}}, MyHash{}, MyEqual{})`）。模板参数形式默认构造策略对象；需要传入有状态或不可默认构造的策略时，使用函数实参形式。
- `Data` 必须是 `std::array<std::pair<Key, T>, N>` 类型的命名空间作用域常量对象；`N`、`Key`、`T` 均从 `Data` 的声明类型推导。
- 只能用于常量表达式（`consteval`）；生成的映射是 `inline constexpr` 常量。

### 容器类型

```cpp
template<class Key, class T, std::size_t N, class Hash = static_map::hash<Key>,
         class KeyEqual = std::equal_to<Key>>
class map;
```

- **不可变、不可拷贝、不可移动**：`map(const map&)` / `map(map&&)` / 赋值运算符全部删除；直接使用 `inline constexpr` 对象即可。
- **类型**：`value_type = std::pair<Key, T>`，`reference = const value_type&`；`iterator = const_iterator`，是真正的随机访问迭代器（不是代理引用），满足 `std::random_access_iterator` 与 `std::ranges::random_access_range<const map>`。遍历顺序为哈希槽位顺序，不保证有序。
- **容量 / 布局**：`static size()`、`max_size()`、`table_size()` 都返回 `N`，输出范围恰好是 `[0, N)`；`static bucket_count()` 返回 `B = bit_ceil(ceil(N/2))`（`N = 0` 时为 1）；`seed()` 返回编译期选中的 64 位种子。
- **查找**：
  - `find(key)`：返回 `const_iterator`，未找到返回 `end()`；
  - `contains(key)`、`count(key)`；
  - `at(key)`：未找到抛 `std::out_of_range`；
  - `at_unchecked(key)`：**前置条件：键一定存在**；跳过键比较，只保留两次表读取。
- **迭代**：`begin` / `end` / `cbegin` / `cend`；`operator[]`、迭代器相减、`std::reverse_iterator` 与 `std::ranges` 算法均可使用。
- **观察器 / 比较**：`hash_function()`、`key_eq()`、`seed()`；`==`（按逻辑键值比较，与输入顺序无关）。
- **哈希策略**：默认 `static_map::hash<Key>` 支持整数、枚举与 `std::string_view`（按内容做 FNV-1a 64 位预哈希）。其他键类型提供 `constexpr std::uint64_t operator()(const Key&) const noexcept` 的自定义 `Hash`。

### 对用户数据的要求与诊断

- 引用模板入口和数组入口的 `Data` 必须是 `const std::array<std::pair<Key, T>, N>&` 可绑定的常量对象，且具有静态存储期（命名空间作用域 `inline constexpr` 或 `static constexpr` 均可）；花括号初始化列表入口要求显式给出 `Key/T`，且整个列表必须是单个花括号初始化列表实参；`N` 由列表元素个数推导。
- `N` 必须小于 `UINT32_MAX`（实现使用 32 位下标、计数与掩码索引，并需要 `N + 1` 大小的计数数组）。
- 键必须**唯一**；`Key` 与 `T` 需要可拷贝构造（构建器会把 `Data` 中的元素复制到最终槽位）。
- `Hash` 需可 const 调用并返回可转换为 `std::uint64_t` 的值；`KeyEqual` 需可 const 调用并返回可转换为 `bool` 的值。`Key` 与 `T` 不要求可默认构造；策略对象是否需要默认构造取决于工厂形式（模板参数形式默认构造，直接重载可传入实例）。
- 重复键在编译期抛出 `std::invalid_argument`，消息为 `static_map: duplicate keys are not allowed`。
- 32 个种子尝试全部失败时抛出 `std::runtime_error`（例如自定义 `Hash` 为恒定值，或两个不同键产生完全相同的 64 位预哈希）。
- `Hash` 与 `KeyEqual` 对相等键的语义必须一致；重复键检测按 `Hash` 分桶进行，因此不一致的自定义 `Hash` 或预哈希碰撞会导致构建失败，需要更换哈希函数。
- 两个异常路径都在测试中用 `consteval try/catch` 验证。

## 工作原理

### 存储布局

```text
masks_ : std::array<std::uint32_t, B>        // B = bit_ceil(ceil(N/2))
slots_ : std::array<slot, N>                // 恰好 N 个完整 pair<Key, T> 槽位
seed_  : std::uint64_t
```

- `slot` 是包含 `value_type` 与 `char dummy_` 的 union；构建完成后 N 个槽位全部激活，没有 `optional`、空槽或占用位。
- 输出范围恰好是 `[0, N)`：哈希函数在键集上是双射，即集合上的最小完美哈希。
- 内存为 `N × sizeof(std::pair<Key,T>) + B × 4` 字节再加少量元数据。对 OUI 的 `pair<int32_t, string_view>`（24 字节），N=1024 时对象为 **26,632 字节**（约 26 字节/元素）；对 `pair<int,int>` 约为 10 字节/元素。

### 编译期构建（全部在 `consteval` 中完成）

1. 对每个键计算 64 位预哈希 `pre = Hash(key)`。
2. 对每个候选种子 `seed`（最多 32 个）计算一次混合：
   - `mixed = mix64(pre + seed)`；
   - 桶下标 `bucket = low32(mixed) & (B - 1)`；
   - 高 32 位 `h1 = high32(mixed)`。
3. 统计桶大小，用计数分布把非空桶按大小降序排列（不调用 `std::sort`）。
4. **单键桶直接落位**：任选空闲槽位 `slot`，令 `mask = h1 XOR slot`，则 `(h1 XOR mask) % N == slot`。
5. **多键桶搜索 mask**：尝试最多 4096 个伪随机 32 位 mask，要求桶内键的 `(h1 XOR mask) % N` 互不相同且未被占用。
6. **幂次规模的不变量碰撞检测**：当 `N` 是 2 的幂时，`(h1 XOR mask) % N` 只依赖 `h1` 的低 `log2(N)` 位；若同一桶内两个键在这些位相同，任何 mask 都无法分开，立即换下一个种子。
7. **重复键检测**：在第一个种子的桶分组后按桶内两两比较 `KeyEqual`，发现重复立即抛 `std::invalid_argument`。
8. 全部桶成功后，按最终 mask 把 `N` 个键值复制构造到对应槽位；32 个种子都失败抛 `std::runtime_error`。

### 运行时查找

```text
mixed  = mix64(Hash(key) + seed_)
bucket = low32(mixed) & (B - 1)
mask   = masks_[bucket]                         // load 1
slot   = (high32(mixed) XOR mask) % N
entry  = slots_[slot]                           // load 2（恰好 N 个完整槽位）
found  = KeyEqual(entry.first, key)
```

- 一次 64 位雪崩混合 + 两次依赖访存 + 一次键比较；`at_unchecked` 去掉键比较。
- 负载因子为 1：所有槽位都被占用。未命中不能靠空槽提前结束，必须读键比较；键大概率存在的编译期常量表（OUI、协议码、枚举名、内建 ID 映射、配置表）最合适。
- 迭代顺序是哈希槽位顺序；`begin()` 到 `end()` 是连续槽位数组上的随机访问迭代器。

### 编译期代价（本机实测）

环境：GCC 16.2.0 (MSYS2 UCRT64)、`-std=c++26 -O2`，单表翻译单元含头文件解析：

| N | GCC 常量求值预算 | 编译时间 | 说明 |
| ---: | --- | ---: | --- |
| 1,024 | 默认 | 约 1 s 以内 | 首次种子即成功 |
| 16,384 | `-fconstexpr-ops-limit=500000000` | 约 8.7 s | 首次种子即成功 |
| 32,768 | `-fconstexpr-ops-limit=1500000000` | 约 21.7 s | 第 1 个种子因 2 的幂碰撞被快速拒绝，第 2 个成功 |
| 100,000 | `-fconstexpr-ops-limit=8000000000 -fconstexpr-loop-limit=2000000` | 约 57 s | OUI 类型 100k 表；种子 0；对象 2,662,152 字节 |
| 1,000,000 | 未直接实测 | 预计 10–20 分钟以上 | 预计需要数百亿级 ops 预算与更大的 loop 预算 |

- GCC 默认操作预算是 **33,554,432**，按整个翻译单元累计；基准目标设置 1B，100k 目标设置 8B ops + 2M loop。
- 这是“编译期多算，运行时少算”的直接取舍：本库不引入 #embed 或外部代码生成，布局搜索完全在 `consteval` 中执行；100k 约 1 分钟可接受，1M 的纯常量求值尚未直接验证。
- 编译期内存与时间会随键集、`Hash` 分布、种子尝试次数上升；可通过 `-fconstexpr-ops-limit=`、`-fconstexpr-loop-limit=`、`-fconstexpr-cache-depth=` 调节。

## 性能基准

环境：Windows 10 x64、Intel i7-4700MQ（Haswell，2.4 GHz，L3 6 MB）、GCC 16.2.0 (MSYS2 UCRT64)、`-O3 -DNDEBUG -std=c++26`。数据类型为 OUI 风格的 `std::pair<std::int32_t, std::string_view>`；键为 `0..N-1`，值为四个厂商字符串之一；随机键、262,144 次查询、7 次取最好，并含预热。同一构建多次运行受 CPU 频率与机器噪声影响。

| N | 容器 | 命中 ns/op | 未命中 ns/op |
| ---: | --- | ---: | ---: |
| 1,024 | `static_map::map` | **3.63** | **2.73** |
| 1,024 | `static_map::at_unchecked` | **3.06** | — |
| 1,024 | `std::unordered_map` | 10.30 | 9.07 |
| 1,024 | `std::map` | 54.09 | 15.99 |
| 4,096 | `static_map::map` | **3.98** | **2.72** |
| 4,096 | `static_map::at_unchecked` | **3.29** | — |
| 4,096 | `std::unordered_map` | 10.63 | 8.94 |
| 4,096 | `std::map` | 76.13 | 19.93 |

100,000 键探测（`xmake run static_map_scale`，纯 `consteval` 构建，数据类型 `pair<int32_t, string_view>`）：

| 容器 | 命中 ns/op | 未命中 ns/op |
| --- | ---: | ---: |
| `static_map::map` | **8.49** | **6.49** |
| `static_map::at_unchecked` | **7.50** | — |
| `std::unordered_map` | 37.19 | 8.78 |
| `std::map` | 247.43 | 240.71 |

编译耗时约 **56–57 s**；对象大小 `sizeof(static_map::map) = 2,662,152` 字节（约 **26.62 字节/元素**；`bucket_count = 65536`，`table_size = 100000`）。这是纯 `consteval` 构建的 100k OUI 风格表实测。

对象大小（实测，OUI 类型 `pair<int32_t, string_view>`）：

- `N = 1,024`：26,632 字节（约 26.0 字节/元素；`bucket_count = 512`）。
- `N = 4,096`：106,504 字节（约 26.0 字节/元素；`bucket_count = 2048`）。
- `N = 100,000`：2,662,152 字节（约 26.62 字节/元素；`bucket_count = 65536`）。

结果解读：

- `static_map` 在 1k–4k 键上命中约 3.6–4.0 ns、`at_unchecked` 约 3.1–3.3 ns，约为同机 `std::unordered_map` 的 2.7–3 倍速度，远快于 `std::map` 的 54–76 ns；100k 键时命中约 8.5 ns（`at_unchecked` 约 7.5 ns、未命中约 6.5 ns），同机 `unordered_map` 命中约 37 ns、`std::map` 约 247 ns。
- 小表 1024 的绝对值偶尔高于 4096，属于 CPU 频率/缓存状态噪声；两个规模都处于“两次依赖访存”的量级。
- OUI 类型每元素 24 字节（`string_view` 16 字节 + key 4 字节 + 填充），所以对象约为 26 字节/元素；key 哈希只读取 32 位键，不读取 value 字符串内容。
- 未命中路径需要读槽位并比较键，1k–4k 时约 2.7 ns；对于未命中占主导的负载，`std::unordered_map` 的空桶提前退出可能更有优势。
- 这些数字只代表本机、本编译器与这组数据；基准源码见 [benchmarks/benchmark.cpp](benchmarks/benchmark.cpp) 和 [benchmarks/scale_probe.cpp](benchmarks/scale_probe.cpp)。

## 测试与验证

```
tests/
  test_static_map.cpp  编译期 static_assert 与运行时用例
  test_framework.hpp   轻量测试框架
  new_counter.cpp      替换全局 operator new / delete 以统计分配次数
  test_main.cpp
```

当前 `xmake run static_map_tests`：**4 个测试用例，2,636 项检查全部通过**。覆盖：

- 用户示例原样用法：`OuiData` + `static_map::make__map<OuiData>()`（以及等价的 `make_map`），类型推导为 `static_map::map<int32_t, string_view, 4>`；直接内联数组重载（显式 `Key/T`、全推导、临时数组、统一策略模板参数、自定义 `Hash`）均有编译期断言；花括号初始化列表形式覆盖精确示例 `make_map<std::int32_t, std::string_view>({{32, "xxx"}, {2, "x"}})`、`make__map` 等价拼写、1 对与 20 对（超过原 16 对上限）、自定义 `Hash/KeyEqual`（模板参数与函数实参两种传法）；`at` / `at_unchecked` / `find` / `contains` / `count` / 缺失键 / 迭代顺序与内容 / 输入顺序无关的逻辑相等；
- 空表、单元素、2 键、256 键（2 的幂规模，触发种子重试与不变量碰撞检测）全量验证；字符串键、枚举键、自定义键、不可默认构造的键值类型、有状态 `Hash` / `KeyEqual`，以及默认 `Hash` / `KeyEqual`；
- 随机访问迭代器（`operator[]`、`n + it`、相减、`<=>`、`std::reverse_iterator`、`std::ranges` 的 `size` / `empty` / `find_if`）与真实 `const pair<Key,T>&` 引用；
- 编译期诊断：重复键抛 `std::invalid_argument`（数组入口与花括号初始化列表入口均覆盖），恒定哈希导致种子耗尽抛 `std::runtime_error`；
- 零分配验证：替换全局 `operator new` 后，查找与遍历期间全局分配次数为 0；
- 不可拷贝、不可移动、不可赋值的类型特征检查。

额外验证：

- 使用 `-D_GLIBCXX_DEBUG -D_GLIBCXX_DEBUG_PEDANTIC -D_GLIBCXX_ASSERTIONS` 编译并运行全部测试通过，无 libstdc++ 调试检查触发（检查数 2,636）。
- 本机 MSYS2 工具链未安装 `libasan` / `libubsan`，因此未提供 ASan/UBSan 结果。
- 演示程序读取 `src/oui_data.hpp` 并正确输出 OUI 键值。
- 可选的 100k 目标已实际构建并运行（见性能部分）。
- 1,000,000 键的纯 `consteval` 构建**未直接验证**；仅给出基于 100k 实测的估算，不应当作已验证结论。

## 限制与兼容性

- 仅一个容器、仅编译期构造；不提供运行时动态映射、有序查找、修改、节点句柄、`extract` / `merge` 或任何基准/回退容器。
- 仅使用 C++26 标准库，无第三方依赖；没有模块接口，没有 #embed，不关心用户如何生成数据头文件。
- 在 GCC 16.2.0 / Windows x86_64 上验证；未在 Clang、MSVC、Linux 或 macOS 验证。`N` 的上限为 `UINT32_MAX - 1`，内部 32 位索引相关的尺寸计算已避免 `N + 1` / `N + 63` 溢出，但未在 32 位目标上实测。
- 数组入口的 `Data` 必须是 `std::array<std::pair<Key, T>, N>`，键唯一且可拷贝构造；花括号入口必须写成单个外层花括号列表 `make_map<Key, T>({{...}, {...}})`，不支持 `make_map<Key, T>({...}, {...})` 的多个独立花括号实参形式。不提供自动去重、排序输入，也不支持把 `std::initializer_list` 作为单个命名参数传入（其长度不进入类型，无法确定返回的 `N`；本库通过数组引用形参与单个初始化列表推导 `N`）。
- 表为满负载：成员查询必须读键比较；`at_unchecked` 在键不存在时是未定义行为。未命中占主导时考虑其他结构或在外部加过滤。
- 迭代为哈希槽位顺序，不保证键顺序。
- 当 `N` 是 2 的幂时，构建器可能需要多次种子尝试；在 32 次内失败会抛 `std::runtime_error`。32 位 mask 搜索、自定义哈希质量与编译预算均会影响构建成功率和编译时间。
- 大规模表需要提高 GCC 的 `-fconstexpr-ops-limit` / `-fconstexpr-loop-limit`，并接受分钟级（100k）到更长（1M，未验证）的编译时间与编译器内存开销。

## 参考资料

- *Modern Minimal Perfect Hashing: A Survey* — <https://arxiv.org/abs/2506.06536>（HTML: <https://arxiv.org/html/2506.06536v3>）
- *PTHash: Revisiting FCH Minimal Perfect Hashing* — <https://arxiv.org/html/2104.10402v1>
- *PHast — Perfect Hashing made fast* — <https://arxiv.org/abs/2504.17918>
- *PtrHash: Minimal Perfect Hashing at RAM Throughput* — <https://arxiv.org/pdf/2502.15539v2>
- *Hash, Displace, and Compress* (CHD) — <https://sources.debian.org/src/cmph/2.0.2-2/papers/esa09.pdf/>
- P3372R2: *constexpr containers and adaptors* — <https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p3372r2.html>
