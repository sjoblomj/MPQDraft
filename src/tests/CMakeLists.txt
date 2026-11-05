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
    ../sempq/SEMPQCreator.cpp
    ../common/QResource.cpp
    ../common/QDebug.cpp
)

# These tests call the real patcher, so it has to be next to them
foreach(test LimitTests LaunchTests)
    add_dependencies(${test} MPQDraftDLL)
    add_custom_command(TARGET ${test} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:MPQDraftDLL> $<TARGET_FILE_DIR:${test}>
    )
endforeach()
