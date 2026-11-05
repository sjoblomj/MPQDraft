# Unit tests. They need Windows APIs, so cross-compiled builds run them with Wine.
#
# Run them with: ctest --test-dir <build directory> -C Release --output-on-failure

find_package(Qt${QT_VERSION_MAJOR} QUIET COMPONENTS Test)
if(NOT Qt${QT_VERSION_MAJOR}Test_FOUND)
    message(WARNING "Qt Test not found. Unit tests will not be built.")
    return()
endif()

if(CMAKE_CROSSCOMPILING AND NOT CMAKE_CROSSCOMPILING_EMULATOR)
    set(CMAKE_CROSSCOMPILING_EMULATOR wine)
endif()

# Builds everything the tests need
add_custom_target(MPQDraftAllTests)

function(add_mpqdraft_test name)
    add_executable(${name} ${ARGN})
    set_target_properties(${name} PROPERTIES AUTOMOC ON)
    target_include_directories(${name} PRIVATE ${COMMON_INCLUDE_DIRS})
    target_compile_definitions(${name} PRIVATE ${COMMON_DEFINITIONS})
    target_link_libraries(${name} PRIVATE
        Qt${QT_VERSION_MAJOR}::Core
        Qt${QT_VERSION_MAJOR}::Test
        shlwapi
    )
    add_test(NAME ${name} COMMAND ${name})
    add_dependencies(MPQDraftAllTests ${name})
endfunction()

add_mpqdraft_test(PathTests
    tst_paths.cpp
    ../app/cli/CommandParser.cpp
    ../app/cli/AnsiArgs.cpp
    ../core/GameData.cpp
    ../core/LaunchPaths.cpp
    ../core/GameDetection.cpp
)

add_mpqdraft_test(LimitTests
    tst_limits.cpp
    ../app/cli/CommandParser.cpp
    ../app/cli/AnsiArgs.cpp
    ../core/GameData.cpp
    ../core/LaunchPaths.cpp
    ../core/PatchLimits.cpp
    ../sempq/IconFile.cpp
    ../sempq/SEMPQCreator.cpp
    ../common/QResource.cpp
    ../common/QDebug.cpp
)

add_mpqdraft_test(LaunchTests
    tst_launch.cpp
    ../app/cli/CommandParser.cpp
    ../app/cli/AnsiArgs.cpp
    ../core/GameData.cpp
    ../core/LaunchPaths.cpp
    ../core/PatchLimits.cpp
    ../sempq/IconFile.cpp
    ../sempq/SEMPQCreator.cpp
    ../common/QResource.cpp
    ../common/QDebug.cpp
)

add_mpqdraft_test(IconTests
    tst_icons.cpp
    ../core/LaunchPaths.cpp
    ../core/PatchLimits.cpp
    ../sempq/IconFile.cpp
    ../sempq/SEMPQCreator.cpp
    ../common/QResource.cpp
    ../common/QDebug.cpp
)

add_mpqdraft_test(PluginTests
    tst_plugins.cpp
    ../core/PluginManager.cpp
)

# A plugin for the tests, which can misbehave on request. It has to be next to them.
add_library(TestPlugin SHARED testplugin.cpp testplugin.def)
set_target_properties(TestPlugin PROPERTIES PREFIX "")
target_include_directories(TestPlugin PRIVATE ${COMMON_INCLUDE_DIRS})
target_compile_definitions(TestPlugin PRIVATE ${COMMON_DEFINITIONS})
if(MINGW)
    target_link_options(TestPlugin PRIVATE "-Wl,--enable-stdcall-fixup")
endif()
add_dependencies(PluginTests TestPlugin)
add_custom_command(TARGET PluginTests POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:TestPlugin> $<TARGET_FILE_DIR:PluginTests>
)

# These tests call the real patcher, so it has to be next to them
foreach(test LimitTests LaunchTests)
    add_dependencies(${test} MPQDraftDLL)
    add_custom_command(TARGET ${test} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:MPQDraftDLL> $<TARGET_FILE_DIR:${test}>
    )
endforeach()
