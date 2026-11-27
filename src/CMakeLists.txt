cmake_minimum_required(VERSION 3.16)
# MPQDraft's version is a date, as its releases are tagged, such as "2026-09-13"
project(MPQDraft LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# A release is built with its tag as the version. Other builds get the date
# CMake was configured on, which only changes when CMake configures again.
set(MPQDRAFT_RELEASE_VERSION "" CACHE STRING "The version to build, as YYYY-MM-DD, such as a release's tag. Empty for the date of configuring.")
if(MPQDRAFT_RELEASE_VERSION)
    if(NOT MPQDRAFT_RELEASE_VERSION MATCHES "^([0-9][0-9][0-9][0-9])-([0-9][0-9])-([0-9][0-9])$")
        message(FATAL_ERROR "MPQDRAFT_RELEASE_VERSION must be a date, as YYYY-MM-DD, not \"${MPQDRAFT_RELEASE_VERSION}\"")
    endif()
    set(VER_MAJOR ${CMAKE_MATCH_1})
    set(VER_MINOR ${CMAKE_MATCH_2})
    set(VER_PATCH ${CMAKE_MATCH_3})
else()
    string(TIMESTAMP VER_MAJOR "%Y")
    string(TIMESTAMP VER_MINOR "%m")
    string(TIMESTAMP VER_PATCH "%d")
endif()
set(VER_BUILD 1)

# Filename version keeps zero-padding (e.g., "2025-12-09")
set(MPQDRAFT_VERSION "${VER_MAJOR}-${VER_MINOR}-${VER_PATCH}")

# Strip leading zeros for C/C++ macros to avoid octal interpretation (e.g., "09" -> "9")
math(EXPR VER_MINOR "${VER_MINOR}")
math(EXPR VER_PATCH "${VER_PATCH}")

# Generated into the build directory, so several builds of one source tree
# can each have their own version
set(MPQDRAFT_GENERATED_DIR ${CMAKE_CURRENT_BINARY_DIR}/generated)
configure_file(app/cli/version.h.in ${MPQDRAFT_GENERATED_DIR}/version.h @ONLY)
configure_file(version_rc.h.in ${MPQDRAFT_GENERATED_DIR}/version_rc.h @ONLY)

# Common include directories used by multiple targets
set(COMMON_INCLUDE_DIRS
    ${MPQDRAFT_GENERATED_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/common
    ${CMAKE_CURRENT_SOURCE_DIR}/core
    ${CMAKE_CURRENT_SOURCE_DIR}/dll
    ${CMAKE_CURRENT_SOURCE_DIR}/sempq
)

# Common compile definitions
set(COMMON_DEFINITIONS WIN32 _WINDOWS _CRT_SECURE_NO_WARNINGS _MBCS)

# Every target, the Qt GUI included, uses the ANSI versions of the Windows API
# functions (char* instead of wchar_t*), as the code calls many of them without
# an A or W suffix. MXE, and Qt 6, define UNICODE by default, so it's undefined
# here; these options come after the definitions on the command line.
if(MINGW)
    add_compile_options(-UUNICODE -U_UNICODE)
    # Release builds otherwise keep debug information from the static libraries
    # they link in. It makes the files larger, and antivirus software less sure
    # of them.
    add_link_options($<$<OR:$<CONFIG:Release>,$<CONFIG:MinSizeRel>>:-s>)
endif()

# The compiler's usual warnings and its extra ones, for MPQDraft's own programs.
# They build without any, so a new one stands out. CI makes them errors, so one
# can't be missed.
option(MPQDRAFT_WARNINGS_AS_ERRORS "Fail the build on a compiler warning" OFF)
function(mpqdraft_warnings target)
    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(${target} PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-Wall -Wextra>)
        if(MPQDRAFT_WARNINGS_AS_ERRORS)
            target_compile_options(${target} PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-Werror>)
        endif()
    endif()
endfunction()

# Helper function to configure Windows targets with common settings
function(configure_windows_target target)
    target_include_directories(${target} PRIVATE ${COMMON_INCLUDE_DIRS})
    target_compile_definitions(${target} PRIVATE ${COMMON_DEFINITIONS})
    target_link_libraries(${target} PRIVATE shlwapi psapi)
    mpqdraft_warnings(${target})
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
# Windows-only targets: MPQDraftDLL and MPQStub
#############################################################################
if(WIN32 OR MINGW)
    # MPQDraftDLL - The injection DLL
    set(DLL_SOURCES
        dll/MPQDraftDLL.cpp
        dll/Patcher.cpp
        dll/PluginServer.cpp
        core/PluginLoader.cpp
        core/PluginDescription.cpp
        core/CoreMessage.cpp
        core/ProgramVersion.cpp
        core/PluginSettings.cpp
        core/TextEncoding.cpp
        dll/CrashLog.cpp
        core/PatchLimits.cpp
        common/QDebug.cpp
        common/QHookAPI.cpp
        common/QInjectDLL.cpp
        core/GameData.cpp
        core/GameReports.cpp
        dll/MPQDraftDLL.rc
    )

    add_library(MPQDraftDLL SHARED ${DLL_SOURCES})
    configure_windows_target(MPQDraftDLL)
    target_compile_definitions(MPQDraftDLL PRIVATE _USRDLL MPQDRAFTDLL_EXPORTS)
    target_link_libraries(MPQDraftDLL PRIVATE version)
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
    add_executable(MPQStub WIN32
        sempq/stub/MPQStub.cpp
        sempq/stub/Stub.rc
        core/ModuleNames.cpp
        common/QDebug.cpp
        common/QResource.cpp
        core/LaunchPaths.cpp
        core/GameReports.cpp
    )
    configure_windows_target(MPQStub)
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

# Find Qt - prefer Qt6, fall back to Qt5
find_package(Qt6 QUIET COMPONENTS Core Widgets Svg LinguistTools)
if(Qt6_FOUND)
    set(QT_VERSION_MAJOR 6)
    message(STATUS "Using Qt6")
else()
    find_package(Qt5 QUIET COMPONENTS Core Widgets Svg LinguistTools)
    if(Qt5_FOUND)
        set(QT_VERSION_MAJOR 5)
        message(STATUS "Using Qt5")
    else()
        if(BUILD_GUI)
            message(WARNING "Qt not found. GUI will not be built. Set -DBUILD_GUI=OFF to suppress this warning.")
            set(BUILD_GUI OFF)
        endif()
    endif()
endif()

# What MPQDraft's own program is made of besides its GUI, which needs no Qt:
# the command line, and what it shares with the GUI
set(CORE_SOURCES
    sempq/SEMPQCreator.cpp
    core/ModuleNames.cpp
    core/PluginManager.cpp
    core/PluginLoader.cpp
    core/PluginDescription.cpp
    core/CoreMessage.cpp
    core/ProgramVersion.cpp
    core/PluginSettings.cpp
    core/TextEncoding.cpp
    core/GameData.cpp
    core/GameDetection.cpp
    core/GameReports.cpp
)

if(WIN32 OR MINGW)
    set(CLI_SOURCES
        app/MPQDraft.cpp
        app/cli/main_cli.cpp
        app/cli/Console.cpp
        app/cli/AnsiArgs.cpp
        app/cli/MPQDraftCLI.cpp
        app/cli/CommandParser.cpp
        core/PatchLimits.cpp
        core/LaunchPaths.cpp
        sempq/IconFile.cpp
        common/QDebug.cpp
        common/QResource.cpp
        MPQDraft.rc
        ${CORE_SOURCES}
    )
endif()

# What MPQDraft's program needs on Windows, with or without its GUI
# Where the patcher DLL and the SEMPQ stub are built to (see
# configure_windows_target). Makefiles don't expand generator expressions in
# OBJECT_DEPENDS, so it's a plain path. The tests embed the two as well, so it's
# set here, outside the function below, for them to see too.
set(EMBEDDED_BINARIES_DIR ${CMAKE_CURRENT_BINARY_DIR})

function(configure_mpqdraft_program target)
    target_include_directories(${target} PRIVATE
        ${COMMON_INCLUDE_DIRS}
        ${CMAKE_CURRENT_SOURCE_DIR}/app
        ${CMAKE_CURRENT_SOURCE_DIR}/app/cli
    )
    target_compile_definitions(${target} PRIVATE MPQDRAFT_INTEGRATED_BUILD ${COMMON_DEFINITIONS})
    target_link_libraries(${target} PRIVATE shlwapi psapi version)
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
    set(GUI_SOURCES
        app/gui/main_gui.cpp
        app/gui/mainwindow.cpp
        app/gui/patchwizard.cpp
        app/gui/sempqwizard.cpp
        app/gui/pluginpage.cpp
        app/gui/mpqpage.cpp
        app/gui/pluginsettingsdialog.cpp
        app/gui/helpers/sempqparamsbuilder.cpp
        app/gui/helpers/coremessagetext.cpp
        app/gui/helpers/droppedfiles.cpp
        app/gui/helpers/mpqfiles.cpp
        app/gui/helpers/qttranslations.cpp
    )


    if(WIN32 OR MINGW)
        set(MAIN_SOURCES ${GUI_SOURCES} ${CLI_SOURCES})
    else()
        set(MAIN_SOURCES ${GUI_SOURCES} ${CORE_SOURCES})
    endif()

    add_executable(MPQDraft WIN32 ${MAIN_SOURCES} app/gui/resources/mpqdraft.qrc)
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

    # Generate a qrc file at build time that embeds all .qm files
    # This is required because qt5_add_translation / qt6_add_translation
    # do not embed the .qm files into the executable's resources on their own.
    set(TRANSLATIONS_QRC "${CMAKE_CURRENT_BINARY_DIR}/translations_embedded.qrc")
    file(WRITE ${TRANSLATIONS_QRC}
        "<!DOCTYPE RCC>\n"
        "<RCC version=\"1.0\">\n"
        "    <qresource prefix=\"/translations\">\n"
    )
    foreach(QM_FILE ${QM_FILES})
        get_filename_component(QM_NAME ${QM_FILE} NAME)
        file(APPEND ${TRANSLATIONS_QRC} "        <file>${QM_NAME}</file>\n")
    endforeach()
    file(APPEND ${TRANSLATIONS_QRC} "    </qresource>\n</RCC>\n")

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
        if(NOT QT_QM_FILES)
            message(WARNING "No Qt translations found for ${TS_LANGUAGE} in ${QT_TRANSLATIONS_DIR}")
        endif()
        foreach(QT_QM_FILE ${QT_QM_FILES})
            get_filename_component(QT_QM_NAME ${QT_QM_FILE} NAME)
            string(APPEND QT_TRANSLATIONS_QRC_CONTENT "        <file alias=\"${QT_QM_NAME}\">${QT_QM_FILE}</file>\n")
        endforeach()
    endforeach()
    string(APPEND QT_TRANSLATIONS_QRC_CONTENT "    </qresource>\n</RCC>\n")
    file(WRITE ${QT_TRANSLATIONS_QRC} "${QT_TRANSLATIONS_QRC_CONTENT}")

    if(Qt6_FOUND)
        qt6_add_resources(MPQDraft_QT_TRANSLATIONS_RCC ${QT_TRANSLATIONS_QRC})
    else()
        qt5_add_resources(MPQDraft_QT_TRANSLATIONS_RCC ${QT_TRANSLATIONS_QRC})
    endif()
    target_sources(MPQDraft PRIVATE ${MPQDraft_QT_TRANSLATIONS_RCC})

    # Install translation files
    install(FILES ${QM_FILES} DESTINATION translations)

    target_include_directories(MPQDraft PRIVATE
        ${COMMON_INCLUDE_DIRS}
        ${CMAKE_CURRENT_SOURCE_DIR}/app
        ${CMAKE_CURRENT_SOURCE_DIR}/app/gui
        ${CMAKE_CURRENT_SOURCE_DIR}/app/gui/helpers
    )

    target_link_libraries(MPQDraft PRIVATE
        Qt${QT_VERSION_MAJOR}::Core
        Qt${QT_VERSION_MAJOR}::Widgets
        Qt${QT_VERSION_MAJOR}::Svg
    )

    # A static Qt links in every image format plugin it has, and each brings
    # libraries with it, whose licenses then have to come with the exe
    # (THIRD-PARTY-NOTICES.txt). MPQDraft's own images are .ico, .svg and .png,
    # which Qt reads without a plugin. BinaryTests checks what's in the exe.
    if(QT_VERSION_MAJOR EQUAL 6)
        qt_import_plugins(MPQDraft INCLUDE_BY_TYPE imageformats Qt6::QICOPlugin Qt6::QSvgPlugin)
    else()
        qt5_import_plugins(MPQDraft INCLUDE_BY_TYPE imageformats Qt5::QICOPlugin Qt5::QSvgPlugin)
    endif()

    if(NOT (WIN32 OR MINGW))
        set_target_properties(MPQDraft PROPERTIES OUTPUT_NAME "MPQDraft-${MPQDRAFT_VERSION}")
        install(TARGETS MPQDraft RUNTIME DESTINATION bin)
    endif()
elseif(WIN32 OR MINGW)
    # Without Qt, MPQDraft is only its command line
    add_executable(MPQDraft WIN32 ${CLI_SOURCES})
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
if(BUILD_GUI AND (WIN32 OR MINGW))
    enable_testing()
    add_subdirectory(tests)
endif()
