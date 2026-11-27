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
    # Everything that tells the user something in core needs these
    add_executable(${name} ${ARGN} ../core/CoreMessage.cpp)
    set_target_properties(${name} PROPERTIES AUTOMOC ON)
    target_include_directories(${name} PRIVATE ${COMMON_INCLUDE_DIRS})
    target_compile_definitions(${name} PRIVATE ${COMMON_DEFINITIONS})
    target_link_libraries(${name} PRIVATE
        Qt${QT_VERSION_MAJOR}::Core
        Qt${QT_VERSION_MAJOR}::Test
        shlwapi
    )
    # The results are also kept in a file beside the test, as what a test prints
    # doesn't reach ctest through Wine, and a test that only fails now and then
    # would otherwise leave no trace of which it was
    add_test(NAME ${name} COMMAND ${name} -o -,txt -o ${CMAKE_CURRENT_BINARY_DIR}/${name}.results.txt,txt)
    add_dependencies(MPQDraftAllTests ${name})
endfunction()

add_mpqdraft_test(PathTests
    tst_paths.cpp
    ../app/cli/CommandParser.cpp
    ../app/cli/AnsiArgs.cpp
    ../core/TextEncoding.cpp
    ../core/GameData.cpp
    ../core/LaunchPaths.cpp
    ../core/GameDetection.cpp
)

add_mpqdraft_test(LimitTests
    tst_limits.cpp
    ../app/cli/CommandParser.cpp
    ../app/cli/AnsiArgs.cpp
    ../core/TextEncoding.cpp
    ../core/GameData.cpp
    ../core/LaunchPaths.cpp
    ../core/PatchLimits.cpp
    ../sempq/IconFile.cpp
    ../sempq/SEMPQCreator.cpp
    ../core/ModuleNames.cpp
    ../common/QResource.cpp
    ../common/QDebug.cpp
)

add_mpqdraft_test(LaunchTests
    tst_launch.cpp
    ../app/cli/CommandParser.cpp
    ../app/cli/AnsiArgs.cpp
    ../core/TextEncoding.cpp
    ../core/GameData.cpp
    ../core/LaunchPaths.cpp
    ../core/PatchLimits.cpp
    ../sempq/IconFile.cpp
    ../sempq/SEMPQCreator.cpp
    ../core/ModuleNames.cpp
    ../common/QResource.cpp
    ../common/QDebug.cpp
)

# The steps that put the patcher in a new process, on a process that never runs
add_mpqdraft_test(InjectionTests
    tst_injection.cpp
    ../dll/Patcher.cpp
    ../common/QInjectDLL.cpp
    ../common/QDebug.cpp
    ../core/PluginLoader.cpp
    ../core/PluginDescription.cpp
    ../core/PluginSettings.cpp
    ../core/ProgramVersion.cpp
    ../core/TextEncoding.cpp
)
target_link_libraries(InjectionTests PRIVATE version)

add_mpqdraft_test(IconTests
    tst_icons.cpp
    ../core/LaunchPaths.cpp
    ../core/PatchLimits.cpp
    ../sempq/IconFile.cpp
    ../sempq/SEMPQCreator.cpp
    ../core/ModuleNames.cpp
    ../common/QResource.cpp
    ../common/QDebug.cpp
    ../core/TextEncoding.cpp
)

add_mpqdraft_test(EFSTests
    tst_efs.cpp
    ../core/ModuleNames.cpp
    ../common/QResource.cpp
    ../common/QDebug.cpp
)

add_mpqdraft_test(HandleTests tst_handles.cpp)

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
    ../app/gui/mpqpage.cpp
    ../app/gui/sempqwizard.cpp
    ../app/gui/pluginpage.cpp
    ../app/gui/pluginsettingsdialog.cpp
    ../app/gui/helpers/sempqparamsbuilder.cpp
    ../app/gui/helpers/droppedfiles.cpp
    ../app/gui/helpers/mpqfiles.cpp
    ../app/gui/resources/mpqdraft.qrc
    ../core/GameData.cpp
    ../core/GameDetection.cpp
    ../core/GameReports.cpp
    ../core/PluginManager.cpp
    ../core/PluginLoader.cpp
    ../core/PluginDescription.cpp
    ../core/PluginSettings.cpp
    ../core/ProgramVersion.cpp
    ../core/TextEncoding.cpp
    ../core/ModuleNames.cpp
    ../core/PatchLimits.cpp
    ../core/LaunchPaths.cpp
    ../sempq/SEMPQCreator.cpp
    ../sempq/IconFile.cpp
    ../common/QResource.cpp
    ../common/QDebug.cpp
    ../app/gui/helpers/coremessagetext.cpp
)
set_target_properties(GuiTests PROPERTIES AUTORCC ON)
target_include_directories(GuiTests PRIVATE ../app ../app/gui ../app/gui/helpers)
target_link_libraries(GuiTests PRIVATE Qt${QT_VERSION_MAJOR}::Widgets Qt${QT_VERSION_MAJOR}::Svg psapi version)
add_dependencies(GuiTests TestPlugin)  # Copied next to the tests by MPQDraftTestFiles

add_mpqdraft_test(HookTests
    tst_hookapi.cpp
    ../common/QHookAPI.cpp
)

add_mpqdraft_test(CoreMessageTests
    tst_coremessages.cpp
    ../app/gui/helpers/coremessagetext.cpp
)

add_mpqdraft_test(CrashLogTests
    tst_crashlog.cpp
    ../dll/CrashLog.cpp
)

add_mpqdraft_test(QDebugTests
    tst_qdebug.cpp
    ../common/QDebug.cpp
)

add_mpqdraft_test(DescriptionTests
    tst_description.cpp
    ../core/PluginDescription.cpp
)

add_mpqdraft_test(PluginTests
    tst_plugins.cpp
    ../core/PluginManager.cpp
    ../core/ProgramVersion.cpp
    ../core/PluginSettings.cpp
    ../core/PluginLoader.cpp
    ../core/PluginDescription.cpp
    ../core/TextEncoding.cpp
    ../core/GameData.cpp
)
target_link_libraries(PluginTests PRIVATE version)

# The dialog for new-style plugins' settings, which needs Qt's widgets
find_package(Qt${QT_VERSION_MAJOR} QUIET COMPONENTS Widgets)
add_mpqdraft_test(SettingsDialogTests
    tst_settingsdialog.cpp
    ../app/gui/pluginsettingsdialog.cpp
    ../core/PluginManager.cpp
    ../core/PluginLoader.cpp
    ../core/PluginDescription.cpp
    ../core/PluginSettings.cpp
    ../core/ProgramVersion.cpp
    ../core/TextEncoding.cpp
    ../core/GameData.cpp
)
target_link_libraries(SettingsDialogTests PRIVATE Qt${QT_VERSION_MAJOR}::Widgets version)

# The patch wizard's MPQ page
add_mpqdraft_test(MPQPageTests
    tst_mpqpage.cpp
    ../app/gui/mpqpage.cpp
    ../app/gui/helpers/mpqfiles.cpp
)
target_link_libraries(MPQPageTests PRIVATE Qt${QT_VERSION_MAJOR}::Widgets)

# The plugin page both wizards share
add_mpqdraft_test(PluginPageTests
    tst_pluginpage.cpp
    ../app/gui/pluginpage.cpp
    ../app/gui/pluginsettingsdialog.cpp
    ../core/PluginManager.cpp
    ../core/PluginLoader.cpp
    ../core/PluginDescription.cpp
    ../core/PluginSettings.cpp
    ../core/ProgramVersion.cpp
    ../core/TextEncoding.cpp
    ../core/GameData.cpp
    ../app/gui/helpers/coremessagetext.cpp
)
target_link_libraries(PluginPageTests PRIVATE Qt${QT_VERSION_MAJOR}::Widgets version)

# Gives a test plugin a description, from an .ini file, as plugin authors would
# with an .rc file
function(add_plugin_description target ini)
    set(rc ${CMAKE_CURRENT_BINARY_DIR}/${target}_description.rc)
    file(GENERATE OUTPUT ${rc} CONTENT "MPQDRAFT_PLUGIN RCDATA \"${CMAKE_CURRENT_SOURCE_DIR}/${ini}\"\n")
    target_sources(${target} PRIVATE ${rc})
    set_source_files_properties(${rc} PROPERTIES OBJECT_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/${ini})
endfunction()

# Plugins for the tests, which can misbehave on request. They have to be next to
# them. All but TestPluginC are built from the same source: TestPlugin is an
# old-style plugin, and the others new-style ones. TestPlugin2MSVC is exported
# under the name Visual C++ gives it, TestPlugin2NoDescription has no
# description, TestPluginFuture's says it needs a newer MPQDraft, and
# TestPluginRequired has a setting the user must give, and TestPluginDiablo is
# for Diablo II only.
function(add_test_plugin name def)
    add_library(${name} SHARED testplugin.cpp ${def})
    set_target_properties(${name} PROPERTIES PREFIX "")
    target_include_directories(${name} PRIVATE ${COMMON_INCLUDE_DIRS})
    target_compile_definitions(${name} PRIVATE ${COMMON_DEFINITIONS})
    if(MINGW)
        target_link_options(${name} PRIVATE "-Wl,--enable-stdcall-fixup")
    endif()
endfunction()

add_test_plugin(TestPlugin testplugin.def)
add_test_plugin(TestPlugin2 testplugin2.def)
add_plugin_description(TestPlugin2 testplugin2.ini)
add_test_plugin(TestPlugin2MSVC testplugin2msvc.def)
add_plugin_description(TestPlugin2MSVC testplugin2.ini)
add_test_plugin(TestPlugin2NoDescription testplugin2.def)
add_test_plugin(TestPluginDiablo testplugin2.def)
add_plugin_description(TestPluginDiablo testplugindiablo.ini)
add_test_plugin(TestPluginRequired testplugin2.def)
add_plugin_description(TestPluginRequired testpluginrequired.ini)
add_test_plugin(TestPluginRelated testplugin2.def)
add_plugin_description(TestPluginRelated testpluginrelated.ini)
add_test_plugin(TestPluginFuture testplugin2.def)
add_plugin_description(TestPluginFuture testpluginfuture.ini)

# A new-style plugin written in C, exported without a .def file
add_library(TestPluginC SHARED testpluginc.c)
set_target_properties(TestPluginC PROPERTIES PREFIX "")
target_include_directories(TestPluginC PRIVATE ${COMMON_INCLUDE_DIRS})
target_compile_definitions(TestPluginC PRIVATE ${COMMON_DEFINITIONS})
add_plugin_description(TestPluginC testpluginc.ini)

# The plugin SDK's sample plugin, built from the files plugin authors get, with
# its own .rc file, which finds the description beside it
set(SDK_SAMPLE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../../sdk/sample)
add_library(SamplePlugin SHARED ${SDK_SAMPLE_DIR}/sampleplugin.c ${SDK_SAMPLE_DIR}/sampleplugin.rc)
set_target_properties(SamplePlugin PROPERTIES PREFIX "")
target_include_directories(SamplePlugin PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../core ${SDK_SAMPLE_DIR})
set_source_files_properties(${SDK_SAMPLE_DIR}/sampleplugin.rc PROPERTIES OBJECT_DEPENDS ${SDK_SAMPLE_DIR}/sampleplugin.ini)

# A plugin importing a DLL of its own, both in a folder of their own, so the
# helper is only found by looking beside the plugin
add_library(TestHelper SHARED testhelper.c)
set_target_properties(TestHelper PROPERTIES PREFIX "" RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/helped
    ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/helped)
add_library(TestPluginHelped SHARED testpluginhelped.c)
set_target_properties(TestPluginHelped PROPERTIES PREFIX "" RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/helped)
target_include_directories(TestPluginHelped PRIVATE ${COMMON_INCLUDE_DIRS})
target_compile_definitions(TestPluginHelped PRIVATE ${COMMON_DEFINITIONS})
target_link_libraries(TestPluginHelped PRIVATE TestHelper)
add_plugin_description(TestPluginHelped testpluginhelped.ini)

#############################################################################
# Tests of the patching kernel, which run a dummy game through the real patcher
#############################################################################

# Storm's functions are exported by ordinal only. Each entry is the name, the
# size of its parameters (which MinGW's linker needs) and the ordinal.
set(FAKE_STORM_REQUIRED
    "SFileCloseArchive 4 252" "SFileCloseFile 4 253" "SFileGetFileSize 8 265" "SFileOpenArchive 16 266"
    "SFileOpenFileEx 16 268" "SFileReadFile 20 269"
)
set(FAKE_STORM_OPTIONAL
    "SFileLoadFileEx 28 281" "SFileLoadFileEx2 32 292"
    "SFileOpenFileAsArchive 20 293" "SFileOpenPathAsArchive 20 300"
)

# The DLL is named <dll_name>.dll, as Storm has other names in some builds of the games
function(add_fake_storm target dll_name)
    set(def "LIBRARY ${dll_name}\nEXPORTS\n")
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
    set_target_properties(${target} PROPERTIES OUTPUT_NAME ${dll_name} PREFIX ""
        RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/${target}
        ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/${target})
    target_compile_definitions(${target} PRIVATE ${COMMON_DEFINITIONS})
endfunction()

add_fake_storm(FakeStormFull Storm ${FAKE_STORM_REQUIRED} ${FAKE_STORM_OPTIONAL})
add_fake_storm(FakeStormMinimal Storm ${FAKE_STORM_REQUIRED})
add_fake_storm(FakeStormAE StormAE ${FAKE_STORM_REQUIRED} ${FAKE_STORM_OPTIONAL})

# It has version information, as a game's program would
# A DLL the dummy game imports, which is unloaded after MPQDraft's when the game exits
add_library(ExitCloser SHARED kernel/exitcloser.c)
set_target_properties(ExitCloser PROPERTIES PREFIX "")

add_executable(DummyGame kernel/dummygame.cpp kernel/dummygame.rc)
target_compile_definitions(DummyGame PRIVATE ${COMMON_DEFINITIONS})
target_link_libraries(DummyGame PRIVATE FakeStormFull ExitCloser)

# The same game with Storm by the name some builds of the games give it
add_executable(DummyGameAE kernel/dummygame.cpp kernel/dummygame.rc)
target_compile_definitions(DummyGameAE PRIVATE ${COMMON_DEFINITIONS})
target_link_libraries(DummyGameAE PRIVATE FakeStormAE ExitCloser)
set_target_properties(DummyGameAE PROPERTIES OUTPUT_NAME DummyGame
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/DummyGameAE)

# A DLL the dummy game loads while it runs
add_library(LateReader SHARED kernel/latereader.c)
set_target_properties(LateReader PROPERTIES PREFIX "")
target_link_libraries(LateReader PRIVATE FakeStormFull)

# A game without Storm, under the same name, so the tests can end it if it hangs
add_executable(NoStormGame kernel/nostormgame.cpp)
set_target_properties(NoStormGame PROPERTIES OUTPUT_NAME DummyGame
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/NoStormGame)

# KernelTests also makes SEMPQs, which takes the patcher DLL and the stub from
# its own resources, as MPQDraft does
file(GENERATE OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/kernel_resources.rc CONTENT
    "#include \"${CMAKE_SOURCE_DIR}/app/resource_ids.h\"\nIDR_PATCHERDLL DLL \"$<TARGET_FILE:MPQDraftDLL>\"\nIDR_SEMPQSTUB EXE \"$<TARGET_FILE:MPQStub>\"\n")
set_source_files_properties(${CMAKE_CURRENT_BINARY_DIR}/kernel_resources.rc PROPERTIES
    OBJECT_DEPENDS "${EMBEDDED_BINARIES_DIR}/MPQDraftDLL.dll;${EMBEDDED_BINARIES_DIR}/MPQStub.exe")
add_mpqdraft_test(KernelTests
    tst_kernel.cpp
    ${CMAKE_CURRENT_BINARY_DIR}/kernel_resources.rc
    ../sempq/SEMPQCreator.cpp
    ../core/ModuleNames.cpp
    ../sempq/IconFile.cpp
    ../common/QResource.cpp
    ../common/QDebug.cpp
    ../core/PatchLimits.cpp
    ../core/LaunchPaths.cpp
    ../core/GameReports.cpp
    ../core/TextEncoding.cpp
)
add_dependencies(KernelTests MPQDraftDLL MPQStub)
set_tests_properties(KernelTests PROPERTIES TIMEOUT 600)

# Making SEMPQs, which needs the same two resources. One test runs MPQDraft.exe,
# which MPQDraftTestFiles puts beside the tests.
add_mpqdraft_test(SEMPQTests
    tst_sempq.cpp
    ${CMAKE_CURRENT_BINARY_DIR}/kernel_resources.rc
    ../sempq/SEMPQCreator.cpp
    ../core/ModuleNames.cpp
    ../sempq/IconFile.cpp
    ../common/QResource.cpp
    ../common/QDebug.cpp
    ../core/PatchLimits.cpp
    ../core/LaunchPaths.cpp
    ../core/TextEncoding.cpp
)
add_dependencies(SEMPQTests MPQDraftDLL MPQStub)

# The SEMPQ wizard as a whole, making SEMPQs with the test plugins beside it
add_mpqdraft_test(SEMPQWizardTests
    tst_sempqwizard.cpp
    ${CMAKE_CURRENT_BINARY_DIR}/kernel_resources.rc
    ../app/gui/sempqwizard.cpp
    ../app/gui/pluginpage.cpp
    ../app/gui/pluginsettingsdialog.cpp
    ../app/gui/helpers/sempqparamsbuilder.cpp
    ../app/gui/resources/mpqdraft.qrc
    ../core/PluginManager.cpp
    ../core/PluginLoader.cpp
    ../core/PluginDescription.cpp
    ../core/PluginSettings.cpp
    ../core/ProgramVersion.cpp
    ../core/TextEncoding.cpp
    ../core/GameData.cpp
    ../core/GameDetection.cpp
    ../core/LaunchPaths.cpp
    ../core/PatchLimits.cpp
    ../core/ModuleNames.cpp
    ../sempq/SEMPQCreator.cpp
    ../sempq/IconFile.cpp
    ../common/QResource.cpp
    ../common/QDebug.cpp
    ../app/gui/helpers/coremessagetext.cpp
)
target_link_libraries(SEMPQWizardTests PRIVATE Qt${QT_VERSION_MAJOR}::Widgets version)
set_target_properties(SEMPQWizardTests PROPERTIES AUTORCC ON)
add_dependencies(SEMPQWizardTests MPQDraftDLL MPQStub)

# The patch wizard as a whole, starting the kernel tests' dummy game
add_mpqdraft_test(PatchWizardTests
    tst_patchwizard.cpp
    ${CMAKE_CURRENT_BINARY_DIR}/kernel_resources.rc
    ../app/gui/patchwizard.cpp
    ../app/gui/mpqpage.cpp
    ../app/gui/pluginpage.cpp
    ../app/gui/pluginsettingsdialog.cpp
    ../app/gui/helpers/droppedfiles.cpp
    ../app/gui/helpers/mpqfiles.cpp
    ../app/gui/resources/mpqdraft.qrc
    ../core/PluginManager.cpp
    ../core/PluginLoader.cpp
    ../core/PluginDescription.cpp
    ../core/PluginSettings.cpp
    ../core/ProgramVersion.cpp
    ../core/TextEncoding.cpp
    ../core/GameData.cpp
    ../core/GameDetection.cpp
    ../core/GameReports.cpp
    ../core/LaunchPaths.cpp
    ../core/PatchLimits.cpp
    ../common/QResource.cpp
    ../common/QDebug.cpp
    ../app/gui/helpers/coremessagetext.cpp
)
target_link_libraries(PatchWizardTests PRIVATE Qt${QT_VERSION_MAJOR}::Widgets version)
set_target_properties(PatchWizardTests PROPERTIES AUTORCC ON)
add_dependencies(PatchWizardTests MPQDraftDLL MPQStub)

#############################################################################
# Files the tests need next to them
#############################################################################

# This is a target of its own, not a post-build step of the tests, as those only
# run when a test program is relinked. The tests would then keep using an old
# patcher DLL after it's changed.
add_custom_target(MPQDraftTestFiles ALL
    COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:KernelTests>/kernel/full
    COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:KernelTests>/kernel/minimal
    COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:KernelTests>/kernel/nostorm
    COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:KernelTests>/kernel/stormae
    COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:KernelTests>/kernel/latestorm
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:DummyGame> $<TARGET_FILE:FakeStormFull> $<TARGET_FILE:LateReader> $<TARGET_FILE:ExitCloser> $<TARGET_FILE_DIR:KernelTests>/kernel/full
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:DummyGame> $<TARGET_FILE:FakeStormMinimal> $<TARGET_FILE:ExitCloser> $<TARGET_FILE_DIR:KernelTests>/kernel/minimal
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:NoStormGame> $<TARGET_FILE_DIR:KernelTests>/kernel/nostorm
    # The game without Storm, which loads it with LateReader.dll
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:NoStormGame> $<TARGET_FILE:FakeStormFull> $<TARGET_FILE:LateReader> $<TARGET_FILE_DIR:KernelTests>/kernel/latestorm
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:DummyGameAE> $<TARGET_FILE:FakeStormAE> $<TARGET_FILE:ExitCloser> $<TARGET_FILE_DIR:KernelTests>/kernel/stormae
    # Under a name without the version, so the tests can run its command line
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:MPQDraft> $<TARGET_FILE_DIR:KernelTests>/MPQDraft.exe
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:MPQDraftDLL> $<TARGET_FILE:MPQStub> $<TARGET_FILE:TestPlugin> $<TARGET_FILE:TestPlugin2> $<TARGET_FILE:TestPlugin2MSVC> $<TARGET_FILE:TestPlugin2NoDescription> $<TARGET_FILE:TestPluginFuture> $<TARGET_FILE:TestPluginRequired> $<TARGET_FILE:TestPluginDiablo> $<TARGET_FILE:TestPluginRelated> $<TARGET_FILE:TestPluginC> $<TARGET_FILE:SamplePlugin> $<TARGET_FILE_DIR:KernelTests>
    COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:KernelTests>/helped
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:TestHelper> $<TARGET_FILE:TestPluginHelped> $<TARGET_FILE_DIR:KernelTests>/helped
    DEPENDS TestHelper TestPluginHelped MPQDraftDLL MPQStub TestPlugin TestPlugin2 TestPlugin2MSVC TestPlugin2NoDescription TestPluginFuture TestPluginRequired TestPluginDiablo TestPluginRelated TestPluginC SamplePlugin MPQDraft DummyGame DummyGameAE LateReader ExitCloser NoStormGame FakeStormFull FakeStormMinimal FakeStormAE KernelTests
)
add_dependencies(MPQDraftAllTests MPQDraftTestFiles)
