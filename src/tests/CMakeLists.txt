# Unit tests. Most need only Qt Core, and are built without the GUI as well;
# those of the GUI are built with it. Those of what's the same on every system
# are built and run on every system; the rest need Windows, so cross-compiled
# builds run them with Wine.
#
# Run them with: ctest --test-dir <build directory> -C Release --output-on-failure

# The reading of a release's version, which is CMake's own, so needs no Qt
add_test(NAME Version COMMAND ${CMAKE_COMMAND} -P ${CMAKE_CURRENT_SOURCE_DIR}/tst_version.cmake)

find_package(Qt${QT_VERSION_MAJOR} QUIET COMPONENTS Test)
if(NOT Qt${QT_VERSION_MAJOR}Test_FOUND)
    message(WARNING "Qt Test not found. Unit tests will not be built.")
    return()
endif()

# Most targets here, such as the test plugins, the fake Storms and the dummy
# games, don't use Qt, so Qt's code generators are only on for the test programs
# that do (add_mpqdraft_test), and C stays C
set(CMAKE_AUTOMOC OFF)
set(CMAKE_AUTOUIC OFF)
set(CMAKE_AUTORCC OFF)

if(CMAKE_CROSSCOMPILING AND NOT CMAKE_CROSSCOMPILING_EMULATOR)
    set(CMAKE_CROSSCOMPILING_EMULATOR wine)
endif()

# Builds everything the tests need
add_custom_target(MPQDraftAllTests)

# Every program and DLL here, the tests, their plugins, the stand-in games and
# the SDK's sample, has the warnings MPQDraft's own code has, so one that's
# added later can't be left out. Called wherever this file ends.
function(warn_about_test_targets)
    get_property(targets DIRECTORY PROPERTY BUILDSYSTEM_TARGETS)
    foreach(target ${targets})
        get_target_property(type ${target} TYPE)
        get_target_property(warned ${target} MPQDRAFT_WARNED)
        if(type MATCHES "^(EXECUTABLE|SHARED_LIBRARY|STATIC_LIBRARY|MODULE_LIBRARY)$" AND NOT warned)
            mpqdraft_warnings(${target})
            set_target_properties(${target} PROPERTIES MPQDRAFT_WARNED TRUE)
        endif()
    endforeach()
endfunction()

# The tests' names, for CI to run them on Windows as ctest runs them here (see
# the end of this file)
set_property(GLOBAL PROPERTY MPQDRAFT_TEST_NAMES "")

# Runs a test program through RunTest.cmake, which fails it unless its results
# file is complete, and prints the file, as what a test prints doesn't reach
# ctest through Wine. The file stays beside the test, as a test that only fails
# now and then would otherwise leave no trace of which it was.
function(add_results_checked_test name program)
    add_test(NAME ${name} COMMAND ${CMAKE_COMMAND}
        -DPROGRAM=$<TARGET_FILE:${program}>
        -DRESULTS=${CMAKE_CURRENT_BINARY_DIR}/${program}.results.txt
        "-DEMULATOR=${CMAKE_CROSSCOMPILING_EMULATOR}"
        -P ${CMAKE_CURRENT_SOURCE_DIR}/RunTest.cmake)
endfunction()

# A test program, from its sources and the libraries it tests, which are given
# after LIBRARIES
function(add_mpqdraft_test name)
    cmake_parse_arguments(TEST "" "" "LIBRARIES" ${ARGN})
    add_executable(${name} ${TEST_UNPARSED_ARGUMENTS})
    set_target_properties(${name} PROPERTIES AUTOMOC ON)
    target_link_libraries(${name} PRIVATE
        mpqdraft_headers
        ${TEST_LIBRARIES}
        Qt${QT_VERSION_MAJOR}::Core
        Qt${QT_VERSION_MAJOR}::Test
    )
    add_results_checked_test(${name} ${name})
    add_dependencies(MPQDraftAllTests ${name})
    set_property(GLOBAL APPEND PROPERTY MPQDRAFT_TEST_NAMES ${name})
endfunction()

# A test program that ends partway without an error, as a crashed one can under
# Wine, must count as failed. Not one of CI's tests, as it's meant to fail.
add_executable(CrashedTestProgram tst_crashedtest.cpp)
set_target_properties(CrashedTestProgram PROPERTIES AUTOMOC ON)
target_link_libraries(CrashedTestProgram PRIVATE Qt${QT_VERSION_MAJOR}::Core Qt${QT_VERSION_MAJOR}::Test)
add_dependencies(MPQDraftAllTests CrashedTestProgram)
add_results_checked_test(CrashedTestsFail CrashedTestProgram)
# Only for the reason it's there for, not because it couldn't be started
set_tests_properties(CrashedTestsFail PROPERTIES PASS_REGULAR_EXPRESSION "stopped before its totals")

#############################################################################
# Tests on every system
#############################################################################

# The rules in docs/design.md for what each folder may include
add_test(NAME DesignRules COMMAND ${CMAKE_COMMAND}
    -DSOURCES=${CMAKE_CURRENT_SOURCE_DIR}/..
    -P ${CMAKE_CURRENT_SOURCE_DIR}/CheckDesignRules.cmake)

# What core asks of the system, and text in the system code page
add_mpqdraft_test(SystemTests tst_system.cpp LIBRARIES mpqdraft_core)
# Paths and file names, a character at a time in a code page
add_mpqdraft_test(PathTextTests tst_pathtext.cpp LIBRARIES mpqdraft_core)
# With the SDK sample's description built in, as CI's Windows runner has no source tree
file(CONFIGURE OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/sdk_sample.qrc CONTENT
    "<RCC><qresource prefix=\"/sdk\"><file alias=\"sampleplugin.ini\">${CMAKE_CURRENT_SOURCE_DIR}/../../sdk/sample/sampleplugin.ini</file></qresource></RCC>\n" @ONLY)
if(Qt6_FOUND)
    qt6_add_resources(SDK_SAMPLE_RCC ${CMAKE_CURRENT_BINARY_DIR}/sdk_sample.qrc)
else()
    qt5_add_resources(SDK_SAMPLE_RCC ${CMAKE_CURRENT_BINARY_DIR}/sdk_sample.qrc)
endif()
add_mpqdraft_test(DescriptionTests tst_description.cpp ${SDK_SAMPLE_RCC} LIBRARIES mpqdraft_core)
# Parsing the command line
add_mpqdraft_test(CommandTests tst_commands.cpp LIBRARIES mpqdraft_commands)
# Reading resources from Windows programs' and DLLs' files
add_mpqdraft_test(PEResourceTests tst_peresources.cpp testpe.h LIBRARIES mpqdraft_sempq)
add_mpqdraft_test(SEMPQParamsTests tst_sempqparams.cpp LIBRARIES mpqdraft_sempq)
add_mpqdraft_test(StubDataTests tst_stubdata.cpp LIBRARIES mpqdraft_sempq)
add_mpqdraft_test(SEMPQTargetTests tst_sempqtarget.cpp LIBRARIES mpqdraft_sempq)
# Icon files, and the icon a SEMPQ gets from one; only Windows makes the SEMPQ
add_mpqdraft_test(IconTests tst_icons.cpp LIBRARIES mpqdraft_sempq)
# The table of supported games
add_mpqdraft_test(GameDataTests tst_gamedata.cpp LIBRARIES mpqdraft_core)
# What plugins are told they'll be used with
add_mpqdraft_test(ReadinessTests tst_readiness.cpp LIBRARIES mpqdraft_core)
# What a game MPQDraft patches is started with
add_mpqdraft_test(PatchLaunchTests tst_patchlaunch.cpp LIBRARIES mpqdraft_core)

if(BUILD_GUI)
    # MPQDraft's translations and Qt's, built in as in MPQDraft, so the tests
    # need no files beside them. MPQDraft's build makes the .qm files.
    if(Qt6_FOUND)
        qt6_add_resources(TEST_QT_TRANSLATIONS_RCC ${QT_TRANSLATIONS_QRC})
        qt6_add_resources(TEST_TRANSLATIONS_RCC ${TRANSLATIONS_QRC})
    else()
        qt5_add_resources(TEST_QT_TRANSLATIONS_RCC ${QT_TRANSLATIONS_QRC})
        qt5_add_resources(TEST_TRANSLATIONS_RCC ${TRANSLATIONS_QRC})
    endif()
    add_mpqdraft_test(TranslationTests tst_translations.cpp translationlanguages.h ../app/gui/resources/mpqdraft.qrc ${TEST_QT_TRANSLATIONS_RCC} ${TEST_TRANSLATIONS_RCC} LIBRARIES mpqdraft_gui)
    set_target_properties(TranslationTests PROPERTIES AUTORCC ON)
    add_dependencies(TranslationTests MPQDraft)

    # That every text is translated. Not one of CI's tests on Windows, as it
    # needs lupdate and the source tree.
    add_test(NAME TranslationsComplete COMMAND ${CMAKE_COMMAND}
        -DLUPDATE=$<TARGET_FILE:Qt${QT_VERSION_MAJOR}::lupdate>
        -DSOURCES=${CMAKE_CURRENT_SOURCE_DIR}/../app/gui
        -DWORK=${CMAKE_CURRENT_BINARY_DIR}/translations
        -P ${CMAKE_CURRENT_SOURCE_DIR}/CheckTranslations.cmake)

    add_mpqdraft_test(CoreMessageTests tst_coremessages.cpp translationlanguages.h ${TEST_TRANSLATIONS_RCC} LIBRARIES mpqdraft_gui)
    add_dependencies(CoreMessageTests MPQDraft)

    # What the GUI remembers between runs
    add_mpqdraft_test(AppSettingsTests tst_appsettings.cpp LIBRARIES mpqdraft_gui)

    # The plugin page's rows, without widgets
    add_mpqdraft_test(PluginListTests tst_pluginlist.cpp LIBRARIES mpqdraft_gui)

    # The plugins listed and ticked, without the page that shows them
    add_mpqdraft_test(PluginSelectionTests tst_pluginselection.cpp testpe.h LIBRARIES mpqdraft_gui)

    # The dialog for new-style plugins' settings
    add_mpqdraft_test(SettingsDialogTests tst_settingsdialog.cpp LIBRARIES mpqdraft_gui)

    # The patch wizard's MPQ page
    add_mpqdraft_test(MPQPageTests tst_mpqpage.cpp LIBRARIES mpqdraft_gui)

    # The patch wizard's quick launches: listing them, and saving one
    add_mpqdraft_test(QuickLaunchTests tst_quicklaunch.cpp ../app/gui/resources/mpqdraft.qrc LIBRARIES mpqdraft_gui)
    set_target_properties(QuickLaunchTests PROPERTIES AUTORCC ON)

    # The main window's buttons and their hotkeys, in every language
    add_mpqdraft_test(MainWindowTests tst_mainwindow.cpp translationlanguages.h ../app/gui/resources/mpqdraft.qrc ${TEST_TRANSLATIONS_RCC} LIBRARIES mpqdraft_gui)
    set_target_properties(MainWindowTests PROPERTIES AUTORCC ON)
    add_dependencies(MainWindowTests MPQDraft)

    # The wizards' pages, driven through their widgets
    add_mpqdraft_test(GuiTests tst_gui.cpp ../app/gui/resources/mpqdraft.qrc LIBRARIES mpqdraft_gui)
    import_image_plugins(GuiTests)
    set_target_properties(GuiTests PROPERTIES AUTORCC ON)
endif()

if(NOT (WIN32 OR MINGW))
    warn_about_test_targets()
    return()
endif()

# The wizards make SEMPQs and start games with the patcher DLL and the stub from
# the program's own resources, as MPQDraft does, so their tests have them too.
# The other tests that need them take them from beside the tests.
file(GENERATE OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/kernel_resources.rc CONTENT
    "#include \"${CMAKE_SOURCE_DIR}/app/resource_ids.h\"\nIDR_PATCHERDLL DLL \"$<TARGET_FILE:MPQDraftDLL>\"\nIDR_SEMPQSTUB EXE \"$<TARGET_FILE:MPQStub>\"\n")
set_source_files_properties(${CMAKE_CURRENT_BINARY_DIR}/kernel_resources.rc PROPERTIES
    OBJECT_DEPENDS "${EMBEDDED_BINARIES_DIR}/MPQDraftDLL.dll;${EMBEDDED_BINARIES_DIR}/MPQStub.exe")
set(EMBEDDED_RESOURCES ${CMAKE_CURRENT_BINARY_DIR}/kernel_resources.rc)

#############################################################################
# Tests without the GUI, on Windows
#############################################################################

add_mpqdraft_test(PathTests tst_paths.cpp LIBRARIES mpqdraft_cli)
add_mpqdraft_test(LimitTests tst_limits.cpp LIBRARIES mpqdraft_cli mpqdraft_sempq)
add_mpqdraft_test(LaunchTests tst_launch.cpp LIBRARIES mpqdraft_cli mpqdraft_sempq)

# The steps that put the patcher in a new process, on a process that never runs
add_mpqdraft_test(InjectionTests tst_injection.cpp LIBRARIES mpqdraft_patcher)

add_mpqdraft_test(EFSTests tst_efs.cpp LIBRARIES mpqdraft_core)
# Where unpacked files go, and deleting what earlier runs left
add_mpqdraft_test(TempFileTests tst_tempfiles.cpp LIBRARIES mpqdraft_core)
add_mpqdraft_test(HandleTests tst_handles.cpp)
add_mpqdraft_test(BinaryTests tst_binaries.cpp LIBRARIES version)
add_mpqdraft_test(HookTests tst_hookapi.cpp LIBRARIES mpqdraft_common)
add_mpqdraft_test(CrashLogTests tst_crashlog.cpp LIBRARIES mpqdraft_patcher)
# The patcher DLL's game side, called directly, without a game
add_mpqdraft_test(GameSideTests tst_gameside.cpp LIBRARIES mpqdraft_game)
add_dependencies(GameSideTests TestHelper)  # Copied next to the tests by MPQDraftTestFiles
add_mpqdraft_test(QDebugTests tst_qdebug.cpp LIBRARIES mpqdraft_common)
add_mpqdraft_test(PluginTests tst_plugins.cpp LIBRARIES mpqdraft_core)

# Starting a game, as the wizard, the command line and SEMPQs do, with the dummy game
add_mpqdraft_test(GameLauncherTests tst_gamelauncher.cpp LIBRARIES mpqdraft_core)
add_dependencies(GameLauncherTests MPQDraftDLL)

# The kernel tests, one program for each part of the patcher, which run the
# dummy game through it. They share kernel/kernelfixture.h. A test only ends
# the games it started itself, but several check how long a game took, and
# wait two seconds or more for one that ends early, so they don't run at the
# same time, where they'd slow each other down.
# Tests in the shared fixture aren't slots, so Qt Test never runs them, as
# happened to three when it was split. A data function there is the sign of one.
file(STRINGS ${CMAKE_CURRENT_SOURCE_DIR}/kernel/kernelfixture.h FIXTURE_TESTS REGEX "void [A-Za-z0-9]+_data\\(\\)")
if(FIXTURE_TESTS)
    message(FATAL_ERROR "kernel/kernelfixture.h has tests, which never run, as they aren't slots: ${FIXTURE_TESTS}")
endif()
set(KERNEL_TEST_PARTS plugins mpqs hooks processes reports sempqs)
foreach(part ${KERNEL_TEST_PARTS})
    string(SUBSTRING ${part} 0 1 first)
    string(TOUPPER ${first} first)
    string(SUBSTRING ${part} 1 -1 rest)
    set(name Kernel${first}${rest}Tests)
    if(part STREQUAL "mpqs")
        set(name KernelMPQTests)
    elseif(part STREQUAL "sempqs")
        set(name KernelSEMPQTests)
    endif()
    add_mpqdraft_test(${name} tst_kernel_${part}.cpp kernel/kernelfixture.h LIBRARIES mpqdraft_sempq)
    add_dependencies(${name} MPQDraftDLL MPQStub)
    set_tests_properties(${name} PROPERTIES TIMEOUT 600 RESOURCE_LOCK dummygame)
    list(APPEND KERNEL_TESTS ${name})
endforeach()
set_tests_properties(GameLauncherTests PROPERTIES RESOURCE_LOCK dummygame)

# Making SEMPQs. One test runs MPQDraft.exe, which MPQDraftTestFiles puts beside
# the tests, with the patcher DLL and the stub.
add_mpqdraft_test(SEMPQTests tst_sempq.cpp LIBRARIES mpqdraft_sempq)
add_dependencies(SEMPQTests MPQDraftDLL MPQStub)

#############################################################################
# Tests of the GUI, on Windows
#############################################################################
if(BUILD_GUI)
    # The plugin page both wizards share
    add_mpqdraft_test(PluginPageTests tst_pluginpage.cpp ../app/gui/resources/mpqdraft.qrc LIBRARIES mpqdraft_gui)
    set_target_properties(PluginPageTests PROPERTIES AUTORCC ON)

    # The SEMPQ wizard as a whole, making SEMPQs with the test plugins beside it
    add_mpqdraft_test(SEMPQWizardTests tst_sempqwizard.cpp ${EMBEDDED_RESOURCES} ../app/gui/resources/mpqdraft.qrc LIBRARIES mpqdraft_gui)
    set_target_properties(SEMPQWizardTests PROPERTIES AUTORCC ON)
    add_dependencies(SEMPQWizardTests MPQDraftDLL MPQStub)

    # The patch wizard as a whole, starting the kernel tests' dummy game
    add_mpqdraft_test(PatchWizardTests tst_patchwizard.cpp ${EMBEDDED_RESOURCES} ../app/gui/resources/mpqdraft.qrc LIBRARIES mpqdraft_gui)
    set_target_properties(PatchWizardTests PROPERTIES AUTORCC ON)
    add_dependencies(PatchWizardTests MPQDraftDLL MPQStub)
    set_tests_properties(PatchWizardTests PROPERTIES RESOURCE_LOCK dummygame)
endif()

# Gives a test plugin a description, from an .ini file, as plugin authors would
# with an .rc file
function(add_plugin_description target ini)
    set(rc ${CMAKE_CURRENT_BINARY_DIR}/${target}_description.rc)
    file(GENERATE OUTPUT ${rc} CONTENT "MPQDRAFT_PLUGIN RCDATA \"${CMAKE_CURRENT_SOURCE_DIR}/${ini}\"\n")
    target_sources(${target} PRIVATE ${rc})
    set_source_files_properties(${rc} PROPERTIES OBJECT_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/${ini})
endfunction()

# Plugins for the tests, which can misbehave on request. They have to be next to
# them. All but TestPluginC are built from the parts testplugin.h lists, each
# with only the parts it needs: TestPlugin is the old-style plugin, the others
# new-style ones, and of those, only the ones that the tests run in a game have
# the game side (GAME). TestPlugin2MSVC is exported under the name Visual C++
# gives it, TestPlugin2NoDescription has no description, TestPluginFuture's says
# it needs a newer MPQDraft, TestPluginRequired has a setting the user must
# give, and TestPluginDiablo is for Diablo II only.
set(TEST_PLUGIN_OLD_SOURCES testplugin_common.cpp testplugin_old.cpp)
set(TEST_PLUGIN_SETUP_SOURCES testplugin_common.cpp testplugin2.cpp testplugin2_nogame.cpp)
set(TEST_PLUGIN_GAME_SOURCES testplugin_common.cpp testplugin2.cpp testplugin2_game.cpp testplugin2_hooks.cpp)
function(add_test_plugin name def kind)
    add_library(${name} SHARED ${TEST_PLUGIN_${kind}_SOURCES} testplugin.h ${def})
    set_target_properties(${name} PROPERTIES PREFIX "")
    target_link_libraries(${name} PRIVATE mpqdraft_headers)
    if(MINGW)
        target_link_options(${name} PRIVATE "-Wl,--enable-stdcall-fixup")
    endif()
endfunction()

add_test_plugin(TestPlugin testplugin.def OLD)
add_test_plugin(TestPlugin2 testplugin2.def GAME)
add_plugin_description(TestPlugin2 testplugin2.ini)
add_test_plugin(TestPlugin2MSVC testplugin2msvc.def SETUP)
add_plugin_description(TestPlugin2MSVC testplugin2.ini)
add_test_plugin(TestPlugin2NoDescription testplugin2.def SETUP)
add_test_plugin(TestPluginDiablo testplugin2.def GAME)
add_plugin_description(TestPluginDiablo testplugindiablo.ini)
add_test_plugin(TestPluginRequired testplugin2.def SETUP)
add_plugin_description(TestPluginRequired testpluginrequired.ini)
add_test_plugin(TestPluginOutput testplugin2.def GAME)
add_plugin_description(TestPluginOutput testpluginoutput.ini)
add_test_plugin(TestPluginFuture testplugin2.def SETUP)
add_plugin_description(TestPluginFuture testpluginfuture.ini)

# A new-style plugin written in C, exported without a .def file
add_library(TestPluginC SHARED testpluginc.c)
set_target_properties(TestPluginC PROPERTIES PREFIX "")
target_link_libraries(TestPluginC PRIVATE mpqdraft_headers)
add_plugin_description(TestPluginC testpluginc.ini)

# A plugin in C++ with both interfaces, exported as the plugin SDK's guide says,
# and built as a plugin author would, without --enable-stdcall-fixup
add_library(TestPluginBoth SHARED testpluginboth.cpp testpluginboth.def)
set_target_properties(TestPluginBoth PROPERTIES PREFIX "")
target_link_libraries(TestPluginBoth PRIVATE mpqdraft_headers)
add_plugin_description(TestPluginBoth testpluginboth.ini)

# The plugin SDK's sample plugin, built from the files plugin authors get, with
# its own .rc file, which finds the description beside it
set(SDK_SAMPLE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../../sdk/sample)
add_library(SamplePlugin SHARED ${SDK_SAMPLE_DIR}/sampleplugin.c ${SDK_SAMPLE_DIR}/sampleplugin.rc)
set_target_properties(SamplePlugin PROPERTIES PREFIX "")
target_include_directories(SamplePlugin PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../core ${SDK_SAMPLE_DIR})
set_source_files_properties(${SDK_SAMPLE_DIR}/sampleplugin.rc PROPERTIES OBJECT_DEPENDS ${SDK_SAMPLE_DIR}/sampleplugin.ini)

# A plugin that imports Storm, built beside the fake Storm, so that loading it
# brings Storm into the game without it
add_library(TestPluginStorm SHARED testpluginstorm.c)
set_target_properties(TestPluginStorm PROPERTIES PREFIX "")
target_link_libraries(TestPluginStorm PRIVATE mpqdraft_headers FakeStormFull)
add_plugin_description(TestPluginStorm testpluginstorm.ini)

# A plugin importing a DLL of its own, both in a folder of their own, so the
# helper is only found by looking beside the plugin
add_library(TestHelper SHARED testhelper.c)
set_target_properties(TestHelper PROPERTIES PREFIX "" RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/helped
    ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/helped)
add_library(TestPluginHelped SHARED testpluginhelped.c)
set_target_properties(TestPluginHelped PROPERTIES PREFIX "" RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/helped)
target_link_libraries(TestPluginHelped PRIVATE mpqdraft_headers)
target_link_libraries(TestPluginHelped PRIVATE TestHelper)
add_plugin_description(TestPluginHelped testpluginhelped.ini)

#############################################################################
# Tests of the patching kernel, which run a dummy game through the real patcher
#############################################################################

# Storm's functions are exported by ordinal only. Each entry is the name, the
# size of its parameters (which MinGW's linker needs) and the ordinal.
set(FAKE_STORM_REQUIRED
    "SFileCloseArchive 4 252" "SFileCloseFile 4 253" "SFileGetFileSize 8 265" "SFileOpenArchive 16 266"
    "SFileOpenFile 8 267" "SFileOpenFileEx 16 268" "SFileReadFile 20 269"
)
set(FAKE_STORM_OPTIONAL
    "SFileLoadFileEx 28 281" "SFileLoadFileEx2 32 292"
    "SFileOpenFileAsArchive 20 293" "SFileOpenPathAsArchive 20 300"
)

# Diablo's Storm, from before the ordinals above, exports its functions by name
set(FAKE_STORM_DIABLO
    "SFileCloseArchive 4 63" "SFileCloseFile 4 64" "SFileGetFileSize 8 76" "SFileOpenArchive 16 77"
    "SFileOpenFile 8 78" "SFileOpenFileEx 16 79" "SFileReadFile 20 80"
)

# The DLL is named <dll_name>.dll, as Storm has other names in some builds of the games.
# With BY_NAME first among the entries, the functions are exported by name too.
function(add_fake_storm target dll_name)
    set(def "LIBRARY ${dll_name}\nEXPORTS\n")
    set(entries ${ARGN})
    set(by_name FALSE)
    if(entries AND "${ARGV2}" STREQUAL "BY_NAME")
        set(by_name TRUE)
        list(REMOVE_AT entries 0)
    endif()
    foreach(entry ${entries})
        separate_arguments(parts UNIX_COMMAND "${entry}")
        list(GET parts 0 name)
        list(GET parts 1 size)
        list(GET parts 2 ordinal)
        if(by_name AND MINGW)
            string(APPEND def "    ${name}@${size} @${ordinal}\n")
        elseif(by_name)
            string(APPEND def "    ${name} @${ordinal}\n")
        elseif(MINGW)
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
    target_link_libraries(${target} PRIVATE mpqdraft_headers)
    # Exported as Storm names them, without the size the compiler adds
    if(by_name AND MINGW)
        target_link_options(${target} PRIVATE -Wl,--kill-at)
    endif()
endfunction()

add_fake_storm(FakeStormFull Storm ${FAKE_STORM_REQUIRED} ${FAKE_STORM_OPTIONAL})
add_fake_storm(FakeStormMinimal Storm ${FAKE_STORM_REQUIRED})
add_fake_storm(FakeStormAE StormAE ${FAKE_STORM_REQUIRED} ${FAKE_STORM_OPTIONAL})
add_fake_storm(FakeStormDiablo Storm BY_NAME ${FAKE_STORM_DIABLO})

# It has version information, as a game's program would
# A DLL the dummy game imports, which is unloaded after MPQDraft's when the game exits
add_library(ExitCloser SHARED kernel/exitcloser.c)
set_target_properties(ExitCloser PROPERTIES PREFIX "")

add_executable(DummyGame kernel/dummygame.cpp kernel/dummygame.rc)

target_link_libraries(DummyGame PRIVATE mpqdraft_headers FakeStormFull ExitCloser)

# The same game with Storm by the name some builds of the games give it
add_executable(DummyGameAE kernel/dummygame.cpp kernel/dummygame.rc)

target_link_libraries(DummyGameAE PRIVATE mpqdraft_headers FakeStormAE ExitCloser)
set_target_properties(DummyGameAE PROPERTIES OUTPUT_NAME DummyGame
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/DummyGameAE)

# The same game with Diablo's Storm
add_executable(DummyGameDiablo kernel/dummygame.cpp kernel/dummygame.rc)

# Linked to the DLL itself, as its import library has lost the sizes the compiler adds to the names
if(MINGW)
    target_link_libraries(DummyGameDiablo PRIVATE mpqdraft_headers $<TARGET_FILE:FakeStormDiablo> ExitCloser)
    target_link_options(DummyGameDiablo PRIVATE -Wl,--enable-stdcall-fixup)
    add_dependencies(DummyGameDiablo FakeStormDiablo)
else()
    target_link_libraries(DummyGameDiablo PRIVATE mpqdraft_headers FakeStormDiablo ExitCloser)
endif()
set_target_properties(DummyGameDiablo PROPERTIES OUTPUT_NAME DummyGame
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/DummyGameDiablo)

# A DLL the dummy game loads while it runs
add_library(LateReader SHARED kernel/latereader.c)
set_target_properties(LateReader PROPERTIES PREFIX "")
target_link_libraries(LateReader PRIVATE FakeStormFull)

# A game without Storm, under the same name, so the tests can end it if it hangs
add_executable(NoStormGame kernel/nostormgame.cpp)
set_target_properties(NoStormGame PROPERTIES OUTPUT_NAME DummyGame
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/NoStormGame)
target_link_libraries(NoStormGame PRIVATE mpqdraft_headers)

#############################################################################
# Files the tests need next to them
#############################################################################

# This is a target of its own, not a post-build step of the tests, as those only
# run when a test program is relinked. The tests would then keep using an old
# patcher DLL after it's changed.
add_custom_target(MPQDraftTestFiles ALL
    COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:KernelPluginsTests>/kernel/full
    COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:KernelPluginsTests>/kernel/minimal
    COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:KernelPluginsTests>/kernel/nostorm
    COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:KernelPluginsTests>/kernel/stormae
    COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:KernelPluginsTests>/kernel/latestorm
    COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:KernelPluginsTests>/kernel/diablo
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:DummyGame> $<TARGET_FILE:FakeStormFull> $<TARGET_FILE:LateReader> $<TARGET_FILE:ExitCloser> $<TARGET_FILE_DIR:KernelPluginsTests>/kernel/full
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:DummyGame> $<TARGET_FILE:FakeStormMinimal> $<TARGET_FILE:ExitCloser> $<TARGET_FILE_DIR:KernelPluginsTests>/kernel/minimal
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:NoStormGame> $<TARGET_FILE_DIR:KernelPluginsTests>/kernel/nostorm
    # The game without Storm, which loads it with LateReader.dll
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:NoStormGame> $<TARGET_FILE:FakeStormFull> $<TARGET_FILE:LateReader> $<TARGET_FILE:TestPluginStorm> $<TARGET_FILE_DIR:KernelPluginsTests>/kernel/latestorm
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:DummyGameAE> $<TARGET_FILE:FakeStormAE> $<TARGET_FILE:ExitCloser> $<TARGET_FILE_DIR:KernelPluginsTests>/kernel/stormae
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:DummyGameDiablo> $<TARGET_FILE:FakeStormDiablo> $<TARGET_FILE:ExitCloser> $<TARGET_FILE_DIR:KernelPluginsTests>/kernel/diablo
    # Under a name without the version, so the tests can run its command line
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:MPQDraft> $<TARGET_FILE_DIR:KernelPluginsTests>/MPQDraft.exe
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:MPQDraftDLL> $<TARGET_FILE:MPQStub> $<TARGET_FILE:TestPlugin> $<TARGET_FILE:TestPlugin2> $<TARGET_FILE:TestPlugin2MSVC> $<TARGET_FILE:TestPlugin2NoDescription> $<TARGET_FILE:TestPluginFuture> $<TARGET_FILE:TestPluginRequired> $<TARGET_FILE:TestPluginDiablo> $<TARGET_FILE:TestPluginOutput> $<TARGET_FILE:TestPluginC> $<TARGET_FILE:TestPluginBoth> $<TARGET_FILE:SamplePlugin> $<TARGET_FILE_DIR:KernelPluginsTests>
    COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:KernelPluginsTests>/helped
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:TestHelper> $<TARGET_FILE:TestPluginHelped> $<TARGET_FILE_DIR:KernelPluginsTests>/helped
    DEPENDS TestHelper TestPluginHelped TestPluginStorm MPQDraftDLL MPQStub TestPlugin TestPlugin2 TestPlugin2MSVC TestPlugin2NoDescription TestPluginFuture TestPluginRequired TestPluginDiablo TestPluginOutput TestPluginC TestPluginBoth SamplePlugin MPQDraft DummyGame DummyGameAE DummyGameDiablo LateReader ExitCloser NoStormGame FakeStormFull FakeStormMinimal FakeStormAE FakeStormDiablo ${KERNEL_TESTS}
)
add_dependencies(MPQDraftAllTests MPQDraftTestFiles)

#############################################################################
# The tests for CI, which runs them on Windows, from a cross-built tree that
# ctest can't use there: ci/CTestTestfile.cmake has every test above, with
# paths relative to this folder, so "ctest --test-dir ci" runs them in a copy of
# it, each through ci/RunTest.cmake, which judges it, with the same timeout
# and locks as here. MPQDRAFT_TEST_EMULATOR, if set, runs the programs, such as
# wine, which is how to try it away from Windows.
#############################################################################
configure_file(RunTest.cmake ${CMAKE_CURRENT_BINARY_DIR}/ci/RunTest.cmake COPYONLY)
get_property(MPQDRAFT_TEST_NAMES GLOBAL PROPERTY MPQDRAFT_TEST_NAMES)
set(CI_TESTS "# Generated by CMake from src/tests/CMakeLists.txt. Run with: ctest --test-dir ci\n")
# A test of the program, as add_results_checked_test makes it, with the test's properties here
function(add_ci_test name program)
    string(APPEND CI_TESTS "add_test(${name} cmake -DPROGRAM=${program}.exe -DRESULTS=${program}.results.txt \"-DEMULATOR=\$ENV{MPQDRAFT_TEST_EMULATOR}\" -P ci/RunTest.cmake)\n")
    set(properties "WORKING_DIRECTORY ..")
    foreach(property TIMEOUT RESOURCE_LOCK PASS_REGULAR_EXPRESSION)
        get_test_property(${name} ${property} value)
        if(value)
            string(APPEND properties " ${property} \"${value}\"")
        elseif(property STREQUAL "TIMEOUT")
            # ctest's own default, for a test without a timeout of its own
            string(APPEND properties " TIMEOUT 1500")
        endif()
    endforeach()
    string(APPEND CI_TESTS "set_tests_properties(${name} PROPERTIES ${properties})\n")
    set(CI_TESTS "${CI_TESTS}" PARENT_SCOPE)
endfunction()
# A test that stops partway, with exit code 0, as a crashed one can, must count
# as failed. This one checks that it does.
add_ci_test(CrashedTestsFail CrashedTestProgram)
foreach(test_name ${MPQDRAFT_TEST_NAMES})
    add_ci_test(${test_name} ${test_name})
endforeach()
file(GENERATE OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/ci/CTestTestfile.cmake CONTENT "${CI_TESTS}")

warn_about_test_targets()
