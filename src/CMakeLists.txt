cmake_minimum_required(VERSION 3.18)
# MPQDraft's version is a date, as its releases are tagged (see Version.cmake)
project(MPQDraft LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# A release is built with its tag as the version, such as "2026-09-13" or
# "2026-12-01-beta" (see Version.cmake). Other builds get the date CMake was
# configured on, which only changes when CMake configures again.
include(${CMAKE_CURRENT_SOURCE_DIR}/Version.cmake)
set(MPQDRAFT_RELEASE_VERSION "" CACHE STRING "The version to build, as YYYY-MM-DD or YYYY-MM-DD-beta, such as a release's tag. Empty for the date of configuring.")
set(version_to_build "${MPQDRAFT_RELEASE_VERSION}")
if(NOT version_to_build)
    string(TIMESTAMP version_to_build "%Y-%m-%d")
endif()
mpqdraft_parse_version("${version_to_build}" VER)
if(VER_ERROR)
    message(FATAL_ERROR "MPQDRAFT_RELEASE_VERSION: ${VER_ERROR}")
endif()
set(VER_BUILD 1)

# The name, such as in the exe's filename, keeps the zero-padding and any
# suffix (e.g., "2025-12-09"). VER_MAJOR, VER_MINOR and VER_PATCH are numbers.
set(MPQDRAFT_VERSION "${VER_VERSION}")

# Generated into the build directory, so several builds of one source tree
# can each have their own version
set(MPQDRAFT_GENERATED_DIR ${CMAKE_CURRENT_BINARY_DIR}/generated)
configure_file(version.h.in ${MPQDRAFT_GENERATED_DIR}/version.h @ONLY)
configure_file(version_rc.h.in ${MPQDRAFT_GENERATED_DIR}/version_rc.h @ONLY)

# Every file includes MPQDraft's own headers by their path from this folder,
# such as "core/PluginManager.h", which is the only folder searched besides the
# generated one. Everything built here links this, for that and the common
# definitions.
add_library(mpqdraft_headers INTERFACE)
target_include_directories(mpqdraft_headers INTERFACE ${CMAKE_CURRENT_SOURCE_DIR} ${MPQDRAFT_GENERATED_DIR})
if(WIN32 OR MINGW)
    target_compile_definitions(mpqdraft_headers INTERFACE WIN32 _WINDOWS _CRT_SECURE_NO_WARNINGS)
endif()

# The code names the A or W version of every Windows function and structure it
# uses, as text in the system code page is meant in most places and UTF-16 in a
# few. UNICODE is defined for every target, as Qt defines it for those that use
# it, so they're all built alike, and a call without the suffix that's given a
# char* doesn't compile.
add_compile_definitions(UNICODE _UNICODE)
if(MINGW)
    # Release builds otherwise keep debug information from the static libraries
    # they link in. It makes the files larger, and antivirus software less sure
    # of them.
    add_link_options($<$<OR:$<CONFIG:Release>,$<CONFIG:MinSizeRel>>:-s>)
    # Each function in a section of its own, so that a program only gets the
    # functions it uses from a library's file, not all of the file. The stub
    # and the patcher DLL take a few functions from files with many.
    add_compile_options($<$<OR:$<CONFIG:Release>,$<CONFIG:MinSizeRel>>:-ffunction-sections>)
    add_link_options($<$<OR:$<CONFIG:Release>,$<CONFIG:MinSizeRel>>:-Wl,--gc-sections>)
endif()

# Sanitizers, for the build CI runs on Linux beside its usual one: such as
# "address,undefined". Most of what's built there reads files from elsewhere.
# Any report fails the test it's in, rather than going on.
set(MPQDRAFT_SANITIZERS "" CACHE STRING "Build with these of GCC's or Clang's -fsanitize= sanitizers, such as address,undefined. Empty for none.")
if(MPQDRAFT_SANITIZERS)
    if(MINGW OR NOT CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        message(FATAL_ERROR "MPQDRAFT_SANITIZERS needs GCC or Clang, and doesn't work with MinGW")
    endif()
    add_compile_options(-fsanitize=${MPQDRAFT_SANITIZERS} -fno-sanitize-recover=all -fno-omit-frame-pointer)
    add_link_options(-fsanitize=${MPQDRAFT_SANITIZERS})
endif()

# Builds the fuzz targets in tests/fuzz for libFuzzer, which needs Clang, and
# everything they test with the coverage it's guided by
option(MPQDRAFT_FUZZ "Build the fuzz targets for libFuzzer (Clang only)" OFF)
if(MPQDRAFT_FUZZ)
    if(MINGW OR NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
        message(FATAL_ERROR "MPQDRAFT_FUZZ needs Clang, and doesn't work with MinGW")
    endif()
    add_compile_options(-fsanitize=fuzzer-no-link)
endif()

# The compiler's usual warnings and its extra ones, for MPQDraft's own programs,
# its tests and their plugins, in C as well as C++. They build without any, so a
# new one stands out. CI makes them errors, so one can't be missed.
option(MPQDRAFT_WARNINGS_AS_ERRORS "Fail the build on a compiler warning" OFF)
function(mpqdraft_warnings target)
    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(${target} PRIVATE $<$<COMPILE_LANGUAGE:C,CXX>:-Wall -Wextra>)
        if(MPQDRAFT_WARNINGS_AS_ERRORS)
            target_compile_options(${target} PRIVATE $<$<COMPILE_LANGUAGE:C,CXX>:-Werror>)
        endif()
    endif()
endfunction()

# A static library of MPQDraft's own code, which programs and tests link. Only
# the objects a program uses end up in it, so the patcher DLL and the stub can
# link the same libraries as the rest.
function(mpqdraft_library target)
    add_library(${target} STATIC ${ARGN})
    target_link_libraries(${target} PUBLIC mpqdraft_headers)
    mpqdraft_warnings(${target})
endfunction()

# Where a program or DLL of MPQDraft's own is built to
function(configure_windows_target target)
    target_link_libraries(${target} PRIVATE mpqdraft_headers)
    mpqdraft_warnings(${target})
    # Without the time of linking in the headers, the same source gives the same
    # files, as long as the date in the version information is the same, which
    # a release takes from its tag, and string(TIMESTAMP) from SOURCE_DATE_EPOCH
    if(MINGW)
        target_link_options(${target} PRIVATE -Wl,--no-insert-timestamp)
    endif()
    if(MSVC)
        # In the build directory itself, not a folder for each configuration, so
        # MPQDraft.rc finds the patcher DLL and the stub where the MinGW build has them
        set_target_properties(${target} PROPERTIES
            RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
            RUNTIME_OUTPUT_DIRECTORY_DEBUG ${CMAKE_CURRENT_BINARY_DIR}
            RUNTIME_OUTPUT_DIRECTORY_RELEASE ${CMAKE_CURRENT_BINARY_DIR}
        )
    endif()
endfunction()

#############################################################################
# Libraries, one for each folder
#############################################################################

# The core of MPQDraft, which needs neither Qt nor the GUI: the game table,
# plugins, the reports from the game, and the limits of a patch
set(MPQDRAFT_CORE_SOURCES
    core/CoreMessage.cpp
    core/GameData.cpp
    core/GameDetection.cpp
    core/GameLauncher.cpp
    core/GameReports.cpp
    core/LaunchPaths.cpp
    core/ModuleNames.cpp
    core/BuiltInStorm.cpp
    core/LaunchErrors.cpp
    core/PatchLimits.cpp
    core/PatchTarget.cpp
    core/PathText.cpp
    core/PEResources.cpp
    core/PluginDescription.cpp
    core/PluginLoader.cpp
    core/PluginManager.cpp
    core/PluginManagerSettings.cpp
    core/PluginSelection.cpp
    core/PluginSettings.cpp
)

# What only Windows has is in files of their own, a <name>_win.cpp, with a
# <name>_other.cpp beside it for building and testing elsewhere: what core asks
# of the system (core/System.h), text in the system code page, writing SEMPQs,
# and the binaries MPQDraft's program carries. Nothing else in core, sempq or
# the GUI depends on the system. See docs/design.md.
if(WIN32 OR MINGW)
    set(MPQDRAFT_SYSTEM win)

    # Windows helpers: the debug log, hooking, injection and resources
    mpqdraft_library(mpqdraft_common
        common/QDebug.cpp
        common/QHookAPI.cpp
        common/QInjectDLL.cpp
        common/QResource.cpp
    )
    target_link_libraries(mpqdraft_common PUBLIC shlwapi psapi)
else()
    set(MPQDRAFT_SYSTEM other)
endif()

mpqdraft_library(mpqdraft_core ${MPQDRAFT_CORE_SOURCES}
    core/System_${MPQDRAFT_SYSTEM}.cpp
    core/TextEncoding_${MPQDRAFT_SYSTEM}.cpp
)
if(WIN32 OR MINGW)
    target_link_libraries(mpqdraft_core PUBLIC mpqdraft_common version)
endif()

# Making SEMPQs
mpqdraft_library(mpqdraft_sempq sempq/SEMPQCreator.cpp sempq/SEMPQData.cpp sempq/SEMPQParamsBuilder.cpp sempq/SEMPQCreator_${MPQDRAFT_SYSTEM}.cpp sempq/IconFile.cpp)
target_link_libraries(mpqdraft_sempq PUBLIC mpqdraft_core)

# What only MPQDraft's own program has: the patcher DLL and the stub as its resources
mpqdraft_library(mpqdraft_app app/EmbeddedBinaries_${MPQDRAFT_SYSTEM}.cpp)
target_link_libraries(mpqdraft_app PUBLIC mpqdraft_sempq)

# The command line's parsing, which is the same on every system
mpqdraft_library(mpqdraft_commands
    app/cli/AnsiArgs.cpp
    app/cli/CommandParser.cpp
)
target_link_libraries(mpqdraft_commands PUBLIC mpqdraft_sempq)

if(WIN32 OR MINGW)
    # The parts of the patcher DLL that can be tested on their own: the patch
    # context and injection, the plugin server, and crash logs
    mpqdraft_library(mpqdraft_patcher dll/Patcher.cpp dll/PluginServer.cpp dll/CrashLog.cpp)
    target_link_libraries(mpqdraft_patcher PUBLIC mpqdraft_core)

    # The command line, without its main: running the commands, in the
    # terminal it was started from
    mpqdraft_library(mpqdraft_cli
        app/cli/Console.cpp
        app/cli/MPQDraftCLI.cpp
    )
    target_link_libraries(mpqdraft_cli PUBLIC mpqdraft_commands mpqdraft_app mpqdraft_sempq mpqdraft_core)
endif()

#############################################################################
# Windows-only targets: MPQDraftDLL and MPQStub
#############################################################################
if(WIN32 OR MINGW)
    # The patcher DLL's own code (see dll/GameState.h), which GameSideTests
    # also links, to test the game side without a game. It's compiled as one,
    # as it was written: the compiler then inlines across the files, which
    # keeps the DLL as small as one file made it.
    add_library(mpqdraft_game OBJECT
        dll/MPQDraftDLL.cpp
        dll/StormHooks.cpp
        dll/WindowsHooks.cpp
        dll/PluginHooks.cpp
        dll/OwnHooks.cpp
        dll/PluginHost.cpp
        dll/GameReporting.cpp
        dll/Launcher.cpp
    )
    set_target_properties(mpqdraft_game PROPERTIES UNITY_BUILD ON UNITY_BUILD_BATCH_SIZE 0)
    target_link_libraries(mpqdraft_game PUBLIC mpqdraft_headers mpqdraft_patcher)
    mpqdraft_warnings(mpqdraft_game)

    # MPQDraftDLL - The injection DLL
    add_library(MPQDraftDLL SHARED dll/MPQDraftDLL.rc)
    configure_windows_target(MPQDraftDLL)
    target_link_libraries(MPQDraftDLL PRIVATE mpqdraft_game)
    set_target_properties(MPQDraftDLL PROPERTIES PREFIX "")

    # Module definition file for exports
    if(MSVC)
        set_target_properties(MPQDraftDLL PROPERTIES
            LINK_FLAGS "/DEF:${CMAKE_CURRENT_SOURCE_DIR}/dll/MPQDraftDLL.def"
        )
    else()
        target_sources(MPQDraftDLL PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/dll/MPQDraftDLL.def)
        target_link_options(MPQDraftDLL PRIVATE "-Wl,--enable-stdcall-fixup")
    endif()

    # MPQStub - The SEMPQ stub executable
    add_executable(MPQStub WIN32 sempq/stub/MPQStub.cpp sempq/SEMPQData.cpp sempq/stub/Stub.rc)
    configure_windows_target(MPQStub)
    target_link_libraries(MPQStub PRIVATE mpqdraft_core)
    add_dependencies(MPQStub MPQDraftDLL)

    install(TARGETS MPQDraftDLL MPQStub RUNTIME DESTINATION bin)
endif()

#############################################################################
# MPQDraft - The main Qt GUI application (optional, requires Qt)
#############################################################################
option(BUILD_GUI "Build the Qt GUI application" ON)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

# MPQDraft is built with Qt 5. It has to be a 32-bit program, as it loads the
# patcher DLL and the plugins into itself, and Qt 6 doesn't support 32-bit
# Windows. The code is kept so that it also compiles with Qt 6, for a 64-bit
# program built from it; MPQDRAFT_QT_VERSION=6 picks it, though nothing tests
# that build.
set(MPQDRAFT_QT_VERSION 5 CACHE STRING "The major version of Qt to build with: 5, or the untested 6")
set_property(CACHE MPQDRAFT_QT_VERSION PROPERTY STRINGS 5 6)
if(NOT MPQDRAFT_QT_VERSION MATCHES "^[56]$")
    message(FATAL_ERROR "MPQDRAFT_QT_VERSION is ${MPQDRAFT_QT_VERSION}, and can only be 5 or 6")
endif()
if(MPQDRAFT_QT_VERSION EQUAL 6 AND CMAKE_SIZEOF_VOID_P EQUAL 4)
    message(WARNING "Qt 6 doesn't support 32-bit Windows")
endif()

find_package(Qt${MPQDRAFT_QT_VERSION} QUIET COMPONENTS Core Widgets Svg LinguistTools)
if(Qt${MPQDRAFT_QT_VERSION}_FOUND)
    set(QT_VERSION_MAJOR ${MPQDRAFT_QT_VERSION})
    message(STATUS "Using Qt${QT_VERSION_MAJOR}")
elseif(BUILD_GUI)
    message(WARNING "Qt${MPQDRAFT_QT_VERSION} not found. GUI will not be built. Set -DBUILD_GUI=OFF to suppress this warning.")
    set(BUILD_GUI OFF)
endif()

# The program's own sources: what decides between the GUI and the command line
if(WIN32 OR MINGW)
    set(PROGRAM_SOURCES
        app/MPQDraft.cpp
        app/cli/main_cli.cpp
        MPQDraft.rc
    )
endif()

# What MPQDraft's program needs on Windows, with or without its GUI
# Where the patcher DLL and the SEMPQ stub are built to (see
# configure_windows_target). Makefiles don't expand generator expressions in
# OBJECT_DEPENDS, so it's a plain path. The tests embed the two as well, so it's
# set here, outside the function below, for them to see too.
set(EMBEDDED_BINARIES_DIR ${CMAKE_CURRENT_BINARY_DIR})

function(configure_mpqdraft_program target)
    target_compile_definitions(${target} PRIVATE MPQDRAFT_INTEGRATED_BUILD)
    target_link_libraries(${target} PRIVATE mpqdraft_headers mpqdraft_cli)
    add_dependencies(${target} MPQDraftDLL MPQStub)
    # MPQDraft.rc embeds the patcher DLL and the SEMPQ stub, so it must be
    # compiled again when either changes. Otherwise MPQDraft keeps old copies.
    # EMBEDDED_BINARIES_DIR is set above this function.
    # MPQDraft.rc names them without a folder. MinGW's resource compiler
    # runs in the build directory; MSVC's searches the include directories.
    target_include_directories(${target} PRIVATE ${EMBEDDED_BINARIES_DIR})
    set_source_files_properties(MPQDraft.rc PROPERTIES
        OBJECT_DEPENDS "${EMBEDDED_BINARIES_DIR}/MPQDraftDLL.dll;${EMBEDDED_BINARIES_DIR}/MPQStub.exe")
    if(MINGW)
        set_target_properties(${target} PROPERTIES WIN32_EXECUTABLE TRUE)
    endif()
    set_target_properties(${target} PROPERTIES OUTPUT_NAME "MPQDraft-${MPQDRAFT_VERSION}")
    mpqdraft_warnings(${target})
    install(TARGETS ${target} RUNTIME DESTINATION bin)
endfunction()

if(BUILD_GUI)
    # A static Qt links in every image format plugin it has, and each brings
    # libraries with it, whose licenses then have to come with the exe
    # (THIRD-PARTY-NOTICES.txt). MPQDraft's own images are .ico, .svg and .png,
    # which Qt reads without a plugin. BinaryTests checks what's in the exe, and
    # GuiTests, with the same plugins, that the icons users can pick are readable.
    function(import_image_plugins target)
        if(QT_VERSION_MAJOR EQUAL 6)
            qt_import_plugins(${target} INCLUDE_BY_TYPE imageformats Qt6::QICOPlugin Qt6::QSvgPlugin)
        else()
            qt5_import_plugins(${target} INCLUDE_BY_TYPE imageformats Qt5::QICOPlugin Qt5::QSvgPlugin)
        endif()
    endfunction()

    # The wizards, their pages and helpers, without the GUI's main. The
    # program's images are a resource file of its own, as Qt's resources in a
    # static library aren't linked into a program that doesn't name them.
    mpqdraft_library(mpqdraft_gui
        app/gui/mainwindow.cpp
        app/gui/patchwizard.cpp
        app/gui/sempqwizard.cpp
        app/gui/sempqsettingspage.cpp
        app/gui/sempqtargetpage.cpp
        app/gui/sempqprogresspage.cpp
        app/gui/pluginpage.cpp
        app/gui/mpqpage.cpp
        app/gui/pluginsettingsdialog.cpp
        app/gui/quicklaunchdialog.cpp
        app/gui/helpers/appsettings.cpp
        app/gui/helpers/buttoncaption.cpp
        app/gui/helpers/coremessagetext.cpp
        app/gui/helpers/droppedfiles.cpp
        app/gui/helpers/mpqfiles.cpp
        app/gui/helpers/pathlabel.cpp
        app/gui/helpers/patchoptionswidget.cpp
        app/gui/helpers/pluginitemdelegate.cpp
        app/gui/helpers/pluginlist.cpp
        app/gui/helpers/pluginmessages.cpp
        app/gui/helpers/pluginselection.cpp
        app/gui/helpers/qttranslations.cpp
        app/gui/helpers/quicklaunchicon.cpp
        app/gui/helpers/quicklaunchwidget.cpp
        app/gui/helpers/rememberapplicationwidget.cpp
        app/gui/helpers/wizardwidgets.cpp
    )
    target_link_libraries(mpqdraft_gui PUBLIC
        mpqdraft_app
        mpqdraft_sempq
        mpqdraft_core
        Qt${QT_VERSION_MAJOR}::Core
        Qt${QT_VERSION_MAJOR}::Widgets
        Qt${QT_VERSION_MAJOR}::Svg
    )

    add_executable(MPQDraft WIN32 app/gui/main_gui.cpp ${PROGRAM_SOURCES} app/gui/resources/mpqdraft.qrc)
    target_link_libraries(MPQDraft PRIVATE mpqdraft_gui)
    if(WIN32 OR MINGW)
        configure_mpqdraft_program(MPQDraft)
    else()
        mpqdraft_warnings(MPQDraft)
    endif()

    # Translation files (automatically detect all .ts files)
    file(GLOB TS_FILES "${CMAKE_CURRENT_SOURCE_DIR}/app/gui/translations/*.ts")

    # Create .qm files from .ts files
    if(Qt6_FOUND)
        qt6_add_translation(QM_FILES ${TS_FILES})
    else()
        qt5_add_translation(QM_FILES ${TS_FILES})
    endif()

    # A qrc file that embeds all .qm files, as qt5_add_translation and
    # qt6_add_translation don't embed them on their own. It's only written when
    # it changes, so configuring again doesn't run rcc and link again.
    set(TRANSLATIONS_QRC "${CMAKE_CURRENT_BINARY_DIR}/translations_embedded.qrc")
    set(TRANSLATIONS_QRC_CONTENT "<!DOCTYPE RCC>\n<RCC version=\"1.0\">\n    <qresource prefix=\"/translations\">\n")
    foreach(QM_FILE ${QM_FILES})
        get_filename_component(QM_NAME ${QM_FILE} NAME)
        string(APPEND TRANSLATIONS_QRC_CONTENT "        <file>${QM_NAME}</file>\n")
    endforeach()
    string(APPEND TRANSLATIONS_QRC_CONTENT "    </qresource>\n</RCC>\n")
    file(CONFIGURE OUTPUT ${TRANSLATIONS_QRC} CONTENT "${TRANSLATIONS_QRC_CONTENT}" @ONLY)

    if(Qt6_FOUND)
        qt6_add_resources(MPQDraft_TRANSLATIONS_QRC ${TRANSLATIONS_QRC})
    else()
        qt5_add_resources(MPQDraft_TRANSLATIONS_QRC ${TRANSLATIONS_QRC})
    endif()

    # Add translations to the target
    target_sources(MPQDraft PRIVATE ${MPQDraft_TRANSLATIONS_QRC})

    # Embed Qt's own translations, for standard buttons and dialogs, for each
    # language MPQDraft has. Releases are a single exe, without Qt's
    # translations folder beside it.
    get_target_property(QT_QMAKE_EXECUTABLE Qt${QT_VERSION_MAJOR}::qmake IMPORTED_LOCATION)
    execute_process(COMMAND ${QT_QMAKE_EXECUTABLE} -query QT_INSTALL_TRANSLATIONS
        OUTPUT_VARIABLE QT_TRANSLATIONS_DIR OUTPUT_STRIP_TRAILING_WHITESPACE)
    set(QT_TRANSLATIONS_QRC "${CMAKE_CURRENT_BINARY_DIR}/qt_translations.qrc")
    set(QT_TRANSLATIONS_QRC_CONTENT "<!DOCTYPE RCC>\n<RCC version=\"1.0\">\n    <qresource prefix=\"/qt-translations\">\n")
    foreach(TS_FILE ${TS_FILES})
        get_filename_component(TS_NAME ${TS_FILE} NAME_WE)
        string(REPLACE "mpqdraft_" "" TS_LANGUAGE ${TS_NAME})
        # qtbase is the only module MPQDraft uses. Some languages only have
        # one file with all of Qt's translations.
        file(GLOB QT_QM_FILES "${QT_TRANSLATIONS_DIR}/qtbase_${TS_LANGUAGE}*.qm")
        if(NOT QT_QM_FILES)
            file(GLOB QT_QM_FILES "${QT_TRANSLATIONS_DIR}/qt_${TS_LANGUAGE}*.qm")
        endif()
        # A release mustn't be made without them, so CI's builds, which turn
        # warnings into errors, stop here
        if(NOT QT_QM_FILES)
            if(MPQDRAFT_WARNINGS_AS_ERRORS)
                message(FATAL_ERROR "No Qt translations found for ${TS_LANGUAGE} in ${QT_TRANSLATIONS_DIR}")
            endif()
            message(WARNING "No Qt translations found for ${TS_LANGUAGE} in ${QT_TRANSLATIONS_DIR}")
        endif()
        foreach(QT_QM_FILE ${QT_QM_FILES})
            get_filename_component(QT_QM_NAME ${QT_QM_FILE} NAME)
            string(APPEND QT_TRANSLATIONS_QRC_CONTENT "        <file alias=\"${QT_QM_NAME}\">${QT_QM_FILE}</file>\n")
        endforeach()
    endforeach()
    string(APPEND QT_TRANSLATIONS_QRC_CONTENT "    </qresource>\n</RCC>\n")
    file(CONFIGURE OUTPUT ${QT_TRANSLATIONS_QRC} CONTENT "${QT_TRANSLATIONS_QRC_CONTENT}" @ONLY)

    if(Qt6_FOUND)
        qt6_add_resources(MPQDraft_QT_TRANSLATIONS_RCC ${QT_TRANSLATIONS_QRC})
    else()
        qt5_add_resources(MPQDraft_QT_TRANSLATIONS_RCC ${QT_TRANSLATIONS_QRC})
    endif()
    target_sources(MPQDraft PRIVATE ${MPQDraft_QT_TRANSLATIONS_RCC})

    # Install translation files
    install(FILES ${QM_FILES} DESTINATION translations)

    import_image_plugins(MPQDraft)

    if(NOT (WIN32 OR MINGW))
        set_target_properties(MPQDraft PROPERTIES OUTPUT_NAME "MPQDraft-${MPQDRAFT_VERSION}")
        install(TARGETS MPQDraft RUNTIME DESTINATION bin)
    endif()
elseif(WIN32 OR MINGW)
    # Without Qt, MPQDraft is only its command line
    add_executable(MPQDraft WIN32 ${PROGRAM_SOURCES})
    target_compile_definitions(MPQDraft PRIVATE MPQDRAFT_NO_GUI)
    configure_mpqdraft_program(MPQDraft)
endif()

#############################################################################
# The plugin SDK, as plugin authors download it: its guide, the plugin
# interface, the license, and the sample plugin with its build scripts
#############################################################################
set(PLUGIN_SDK_SOURCE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../sdk)
set(PLUGIN_SDK_STAGING_DIR ${CMAKE_CURRENT_BINARY_DIR}/plugin-sdk)
set(PLUGIN_SDK_ZIP ${CMAKE_CURRENT_BINARY_DIR}/MPQDraft-plugin-sdk-${MPQDRAFT_VERSION}.zip)
set(PLUGIN_SDK_FILES
    ${PLUGIN_SDK_SOURCE_DIR}/README.md
    ${CMAKE_CURRENT_SOURCE_DIR}/core/MPQDraftPlugin.h
    ${CMAKE_CURRENT_SOURCE_DIR}/../LICENSE.md
)
set(PLUGIN_SDK_SAMPLE_FILES
    ${PLUGIN_SDK_SOURCE_DIR}/sample/sampleplugin.c
    ${PLUGIN_SDK_SOURCE_DIR}/sample/sampleplugin.ini
    ${PLUGIN_SDK_SOURCE_DIR}/sample/sampleplugin.rc
    ${PLUGIN_SDK_SOURCE_DIR}/sample/build-mingw.sh
    ${PLUGIN_SDK_SOURCE_DIR}/sample/build-msvc.bat
    ${PLUGIN_SDK_SOURCE_DIR}/sample/LICENSE.md
)
add_custom_command(
    OUTPUT ${PLUGIN_SDK_ZIP}
    COMMAND ${CMAKE_COMMAND} -E remove_directory ${PLUGIN_SDK_STAGING_DIR}
    COMMAND ${CMAKE_COMMAND} -E make_directory ${PLUGIN_SDK_STAGING_DIR}/MPQDraft-plugin-sdk/sample
    COMMAND ${CMAKE_COMMAND} -E copy ${PLUGIN_SDK_FILES} ${PLUGIN_SDK_STAGING_DIR}/MPQDraft-plugin-sdk
    COMMAND ${CMAKE_COMMAND} -E copy ${PLUGIN_SDK_SAMPLE_FILES} ${PLUGIN_SDK_STAGING_DIR}/MPQDraft-plugin-sdk/sample
    COMMAND ${CMAKE_COMMAND} -E chdir ${PLUGIN_SDK_STAGING_DIR} ${CMAKE_COMMAND} -E tar cf ${PLUGIN_SDK_ZIP} --format=zip MPQDraft-plugin-sdk
    DEPENDS ${PLUGIN_SDK_FILES} ${PLUGIN_SDK_SAMPLE_FILES}
    COMMENT "Packing the plugin SDK"
    VERBATIM
)
add_custom_target(PluginSDK ALL DEPENDS ${PLUGIN_SDK_ZIP})

#############################################################################
# Unit tests
#############################################################################
# They need Qt Test, and only those of the GUI need more of Qt than its core.
# Elsewhere than Windows, only those of what's built there.
if(QT_VERSION_MAJOR)
    enable_testing()
    add_subdirectory(tests)
endif()

# The fuzz targets, which need no Qt, for the readers of files from elsewhere,
# which are the same everywhere but where Windows does the reading
if(NOT (WIN32 OR MINGW))
    enable_testing()
    add_subdirectory(tests/fuzz)
endif()
