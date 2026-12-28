add_rules("mode.debug", "mode.release")

-- Local MSYS2 toolchain on the author's Windows machine. Other environments use xmake's
-- default toolchain detection instead of a hard-coded SDK path.
if is_host("windows") and os.isdir("F:\\msys2\\ucrt64") then
    set_config("sdk", "F:\\msys2\\ucrt64")
    set_toolchains("mingw")
    set_plat("mingw")
end

add_rules("plugin.compile_commands.autoupdate")

set_warnings("all", "everything")
set_languages("c++26")

target("static_map")
    set_kind("binary")
    add_includedirs("include", {public = true})
    add_includedirs("src")
    add_files("src/*.cpp")

target("static_map_tests")
    set_kind("binary")
    add_includedirs("include")
    add_includedirs("tests")
    add_files("tests/*.cpp")

target("static_map_benchmark")
    set_kind("binary")
    add_includedirs("include")
    add_files("benchmarks/benchmark.cpp")
    -- The 1024- and 4096-entry maps in this translation unit build their layouts during
    -- constant evaluation and exceed GCC's default constexpr operation budget.
    if is_plat("mingw") or (is_host("windows") and os.isdir("F:\\msys2\\ucrt64")) then
        add_cxflags("-fconstexpr-ops-limit=1000000000")
    end

-- Optional 100k-entry scale probe, not built by default. Generating a 100k-entry layout by
-- pure constant evaluation needs a much larger budget and about a minute on this toolchain.
target("static_map_scale")
    set_kind("binary")
    set_default(false)
    add_includedirs("include")
    add_defines("STATIC_MAP_SCALE_N=100000")
    add_files("benchmarks/scale_probe.cpp")
    if is_plat("mingw") or (is_host("windows") and os.isdir("F:\\msys2\\ucrt64")) then
        add_cxflags("-fconstexpr-ops-limit=8000000000")
        add_cxflags("-fconstexpr-loop-limit=2000000")
    end
