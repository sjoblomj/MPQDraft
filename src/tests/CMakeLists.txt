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

add_executable(MPQDraftTests
    tst_paths.cpp
    ../app/cli/CommandParser.cpp
    ../app/cli/AnsiArgs.cpp
    ../core/GameData.cpp
    ../core/GameDetection.cpp
)

set_target_properties(MPQDraftTests PROPERTIES AUTOMOC ON)
target_include_directories(MPQDraftTests PRIVATE ${COMMON_INCLUDE_DIRS})
target_compile_definitions(MPQDraftTests PRIVATE ${COMMON_DEFINITIONS})
target_link_libraries(MPQDraftTests PRIVATE
    Qt${QT_VERSION_MAJOR}::Core
    Qt${QT_VERSION_MAJOR}::Test
)

add_test(NAME PathTests COMMAND MPQDraftTests)
