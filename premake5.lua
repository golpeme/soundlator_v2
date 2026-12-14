-- ===========================================================================
-- soundlator - build script (Premake 5)
-- ===========================================================================

local OPENAL = path.getabsolute("third_party/openal")
local IMGUI  = path.getabsolute("third_party/imgui")
local IMPLOT = path.getabsolute("third_party/implot")
local GLFW   = path.getabsolute("third_party/glfw")
local BIN    = path.getabsolute("bin")

local function win(p) return path.translate(p, "\\") end

newoption {
    trigger     = "msvc",
    value       = "TOOLSET",
    description = "Toolset de MSVC para los proyectos",
    allowed     = { { "v143", "Visual Studio 2022" }, { "v145", "Visual Studio 2026" } },
}

workspace "soundlator"
    if _OPTIONS["msvc"] then
        toolset ("msc-" .. _OPTIONS["msvc"])
    end
    architecture "x86_64"
    configurations { "Debug", "Release" }
    location "build"                 -- .sln y .vcxproj van a build/
    staticruntime "Off"
    startproject "soundlator_demo"

    targetdir "bin/%{cfg.buildcfg}"
    objdir    "bin-int/%{cfg.buildcfg}/%{prj.name}"

    filter "configurations:Debug"
        defines { "DEBUG" }
        symbols "On"

    filter "configurations:Release"
        defines { "NDEBUG" }
        optimize "On"

    filter {}

-- glfw
project "glfw"
    kind "StaticLib"
    language "C"
    location "build"
    warnings "Off"

    files {
        GLFW .. "/include/GLFW/*.h",
        GLFW .. "/src/*.h",
        GLFW .. "/src/*.c",
    }
    includedirs { GLFW .. "/include" }
    defines { "_GLFW_WIN32", "_CRT_SECURE_NO_WARNINGS" }

-- imgui (docking) + backends glfw/opengl3 + implot
project "imgui"
    kind "StaticLib"
    language "C++"
    cppdialect "C++17"
    location "build"
    warnings "Off"

    files {
        IMGUI  .. "/*.h", IMGUI .. "/*.cpp",
        IMGUI  .. "/backends/imgui_impl_glfw.*",
        IMGUI  .. "/backends/imgui_impl_opengl3*",
        IMPLOT .. "/*.h", IMPLOT .. "/*.cpp",
    }
    includedirs { IMGUI, IMGUI .. "/backends", IMPLOT, GLFW .. "/include" }

-- demo
project "soundlator_demo"
    kind "ConsoleApp"
    language "C++"
    cppdialect "C++17"
    location "build"

    debugdir  "."

    files {
        "demo/**.h", "demo/**.cc",
        "include/**.h",
        "src/**.h",  "src/**.cc",
    }

    includedirs {
        "include",
        "src",
        OPENAL .. "/include",
        IMGUI, IMGUI .. "/backends",
        IMPLOT,
        GLFW .. "/include",
    }

    libdirs { OPENAL .. "/lib" }
    links   { "imgui", "glfw", "OpenAL32", "opengl32", "gdi32", "user32", "shell32" }

    warnings "Extra"

    filter "files:src/third_party/**"
        warnings "Off"

    filter "configurations:Debug"
        postbuildcommands {
            '{COPYFILE} "' .. win(OPENAL .. "/bin/OpenAL32.dll") .. '" "' .. win(BIN .. "/Debug") .. '"'
        }

    filter "configurations:Release"
        postbuildcommands {
            '{COPYFILE} "' .. win(OPENAL .. "/bin/OpenAL32.dll") .. '" "' .. win(BIN .. "/Release") .. '"'
        }

    filter {}
