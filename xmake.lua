add_rules("mode.debug", "mode.release")
add_repositories("levimc-repo https://github.com/LiteLDev/xmake-repo.git")

option("target_type")
set_default("client") -- BedrockRenderer is a client mod by default.
set_showmenu(true)
set_values("server", "client")
option_end()

-- Pin the LeviLamina version to the one installed in the target client.
-- LeviLamina versions follow the Bedrock version scheme: 26.60.5 is the
-- release that targets Minecraft Bedrock 1.26.60.05.
-- Adjust the version here if your installed LeviLamina differs.
add_requires("levilamina 26.60.5", {configs = {target_type = get_config("target_type")}})
add_requires("levibuildscript")

if not has_config("vs_runtime") then
    set_runtimes("MD")
end

target("BedrockRenderer")
    -- Picked up by @levibuildscript/modpacker to fill manifest.json.
    set_version("0.1.0")
    add_rules("@levibuildscript/linkrule")
    add_rules("@levibuildscript/modpacker")
    if is_plat("windows") then
        add_defines("NOMINMAX", "UNICODE", "_HAS_CXX23=1")
        set_exceptions("none") -- To avoid conflicts with /EHa.
        add_cxflags("/EHa", "/utf-8", "/W4", "/w44265", "/w44289", "/w44296", "/w45263", "/w44738", "/w45204")
        add_cxflags(
            "/EHs",
            "-Wno-microsoft-cast",
            "-Wno-invalid-offsetof",
            "-Wno-c++2b-extensions",
            "-Wno-microsoft-include",
            "-Wno-overloaded-virtual",
            "-Wno-ignored-qualifiers",
            "-Wno-missing-field-initializers",
            "-Wno-potentially-evaluated-expression",
            "-Wno-pragma-system-header-outside-header",
            {tools = {"clang_cl"}}
        )
        set_toolchains("clang_cl")
    end
    add_packages("levilamina")
    set_kind("shared")
    set_languages("c++20")
    set_symbols("debug")
    add_headerfiles("src/**/*.h")
    add_files("src/**/*.cpp")
    add_includedirs("src")

    if is_config("target_type", "server") then
        -- No server-only sources in v0.1.
    else
        -- No client-only sources in v0.1 (all sources are shared for now).
    end
