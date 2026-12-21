set_project("Reborn-Atlas")
set_languages("cxx23")
add_rules("mode.debug", "mode.release")
if is_plat("windows") then
    set_runtimes(is_mode("debug") and "MDd" or "MD")
end

target("atlas")
    set_kind("headeronly")
    add_headerfiles("src/(minimap/*.h)")
    add_includedirs("src", {public = true})
target_end()

target("minimap")
    set_kind("shared")
    add_deps("atlas")
    add_files("src/minimap.cpp")
    add_headerfiles("src/minimap.h")
    add_includedirs("src", {public = true})
    add_defines("MINIMAP_BUILD")
    set_exceptions("cxx")
target_end()

option("tests")
    set_default(false)
option_end()

if has_config("tests") then
    add_requires("gtest v1.17.0", {
        system = false,
        debug = is_mode("debug"),
        configs = {main = true, gmock = false, cmake = false}
    })
    target("atlas_tests")
        set_kind("binary")
        add_deps("atlas")
        add_packages("gtest")
        add_files("tests/minimap_tests.cpp", "tests/dll_tests.cpp")
        add_deps("minimap")
        if is_plat("windows") then
            add_ldflags("/SUBSYSTEM:CONSOLE", {force = true})
        end
end
