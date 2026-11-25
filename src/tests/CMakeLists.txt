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

add_mpqdraft_test(BinaryTests tst_binaries.cpp)
target_link_libraries(BinaryTests PRIVATE version)

if(Qt6_FOUND)
    qt6_add_resources(TEST_QT_TRANSLATIONS_RCC ${QT_TRANSLATIONS_QRC})
else()
    qt5_add_resources(TEST_QT_TRANSLATIONS_RCC ${QT_TRANSLATIONS_QRC})
endif()
add_mpqdraft_test(TranslationTests tst_translations.cpp ../app/gui/helpers/qttranslations.cpp ${TEST_QT_TRANSLATIONS_RCC})
target_include_directories(TranslationTests PRIVATE ../app/gui/helpers)

# The wizards' pages, driven through their widgets
find_package(Qt${QT_VERSION_MAJOR} QUIET COMPONENTS Widgets Svg)
add_mpqdraft_test(GuiTests
    tst_gui.cpp
    ../app/gui/patchwizard.cpp
    ../app/gui/sempqwizard.cpp
    ../app/gui/pluginpage.cpp
    ../app/gui/helpers/sempqparamsbuilder.cpp
    ../app/gui/helpers/droppedfiles.cpp
    ../app/gui/helpers/mpqfiles.cpp
    ../app/gui/resources/mpqdraft.qrc
    ../core/GameData.cpp
    ../core/GameDetection.cpp
    ../core/PluginManager.cpp
    ../core/PatchLimits.cpp
    ../core/LaunchPaths.cpp
    ../sempq/SEMPQCreator.cpp
    ../sempq/IconFile.cpp
    ../common/QResource.cpp
    ../common/QDebug.cpp
)
set_target_properties(GuiTests PROPERTIES AUTORCC ON)
target_include_directories(GuiTests PRIVATE ../app ../app/gui ../app/gui/helpers)
target_link_libraries(GuiTests PRIVATE Qt${QT_VERSION_MAJOR}::Widgets Qt${QT_VERSION_MAJOR}::Svg psapi)
add_dependencies(GuiTests TestPlugin)  # Copied next to the tests by MPQDraftTestFiles

add_mpqdraft_test(HookTests
    tst_hookapi.cpp
    ../common/QHookAPI.cpp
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

#############################################################################
# Tests of the patching kernel, which run a dummy game through the real patcher
#############################################################################

# Storm's functions are exported by ordinal only. Each entry is the name, the
# size of its parameters (which MinGW's linker needs) and the ordinal.
set(FAKE_STORM_REQUIRED
    "SFileCloseArchive 4 252" "SFileCloseFile 4 253" "SFileOpenArchive 16 266"
    "SFileOpenFileEx 16 268" "SFileReadFile 20 269"
)
set(FAKE_STORM_OPTIONAL
    "SFileLoadFileEx 28 281" "SFileLoadFileEx2 32 292"
    "SFileOpenFileAsArchive 20 293" "SFileOpenPathAsArchive 20 300"
)

function(add_fake_storm target)
    set(def "LIBRARY Storm\nEXPORTS\n")
    foreach(entry ${ARGN})
        separate_arguments(parts UNIX_COMMAND "${entry}")
        list(GET parts 0 name)
        list(GET parts 1 size)
        list(GET parts 2 ordinal)
        if(MINGW)
            string(APPEND def "    ${name}@${size} @${ordinal} NONAME\n")
        else()
            string(APPEND def "    ${name} @${ordinal} NONAME\n")
        endif()
    endforeach()
    file(GENERATE OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/${target}.def CONTENT "${def}")

    add_library(${target} SHARED kernel/fakestorm.cpp ${CMAKE_CURRENT_BINARY_DIR}/${target}.def)
    set_target_properties(${target} PROPERTIES OUTPUT_NAME Storm PREFIX ""
        RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/${target}
        ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/${target})
    target_compile_definitions(${target} PRIVATE ${COMMON_DEFINITIONS})
endfunction()

add_fake_storm(FakeStormFull ${FAKE_STORM_REQUIRED} ${FAKE_STORM_OPTIONAL})
add_fake_storm(FakeStormMinimal ${FAKE_STORM_REQUIRED})

add_executable(DummyGame kernel/dummygame.cpp)
target_compile_definitions(DummyGame PRIVATE ${COMMON_DEFINITIONS})
target_link_libraries(DummyGame PRIVATE FakeStormFull)

add_mpqdraft_test(KernelTests tst_kernel.cpp)
set_tests_properties(KernelTests PROPERTIES TIMEOUT 600)

#############################################################################
# Files the tests need next to them
#############################################################################

# This is a target of its own, not a post-build step of the tests, as those only
# run when a test program is relinked. The tests would then keep using an old
# patcher DLL after it's changed.
add_custom_target(MPQDraftTestFiles ALL
    COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:KernelTests>/kernel/full
    COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:KernelTests>/kernel/minimal
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:DummyGame> $<TARGET_FILE:FakeStormFull> $<TARGET_FILE_DIR:KernelTests>/kernel/full
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:DummyGame> $<TARGET_FILE:FakeStormMinimal> $<TARGET_FILE_DIR:KernelTests>/kernel/minimal
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:MPQDraftDLL> $<TARGET_FILE:MPQStub> $<TARGET_FILE:TestPlugin> $<TARGET_FILE_DIR:KernelTests>
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:MPQDraft> $<TARGET_FILE_DIR:KernelTests>/MPQDraft.exe
    DEPENDS MPQDraft MPQDraftDLL MPQStub TestPlugin DummyGame FakeStormFull FakeStormMinimal KernelTests
)
add_dependencies(MPQDraftAllTests MPQDraftTestFiles)
