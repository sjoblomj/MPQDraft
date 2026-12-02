# Fuzz targets for what reads files from elsewhere: plugins' DLLs and their
# descriptions, icons, SEMPQs' stub data, the names of plugins' modules, and
# the reports a game leaves. They need no Qt, and are built where the code they
# test is the same as on Windows, which is everywhere but Windows.
#
# Each is a test, run by FuzzDriver.cpp with its seeds and a fixed number of
# changed copies of them, under the sanitizers when MPQDRAFT_SANITIZERS is set.
# With MPQDRAFT_FUZZ, they're built for libFuzzer instead, and the tests run
# only the seeds, or, with MPQDRAFT_FUZZ_SECONDS, fuzz for that long each,
# which is what CI's fuzz job does. To fuzz here, with Clang:
#   cmake -S src -B build-fuzz -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ -DBUILD_GUI=OFF \
#     -DMPQDRAFT_FUZZ=ON -DMPQDRAFT_FUZZ_SECONDS=300 -DMPQDRAFT_SANITIZERS=address,undefined
#   cmake --build build-fuzz --target MPQDraftFuzzTargets
#   ctest --test-dir build-fuzz -R ^Fuzz --output-on-failure --parallel
#
# A failure leaves its input in build-fuzz/tests/fuzz/crash-*, which the
# target runs again when given it. Put it in the target's folder in seeds/, so
# the test keeps checking it. The inputs libFuzzer found that reach more code
# are in corpus/ beside it, and can be kept likewise.

# They don't use Qt
set(CMAKE_AUTOMOC OFF)
set(CMAKE_AUTOUIC OFF)
set(CMAKE_AUTORCC OFF)

set(MPQDRAFT_FUZZ_SECONDS 0 CACHE STRING "With MPQDRAFT_FUZZ, how long each fuzz test fuzzes for, rather than only running its seeds")

add_custom_target(MPQDraftFuzzTargets)
if(TARGET MPQDraftAllTests)
    add_dependencies(MPQDraftAllTests MPQDraftFuzzTargets)
endif()

# A target, from its source and the library it tests. Its seeds are its folder
# in seeds/, if it has one, and the files from elsewhere in the source given after SEEDS,
# which are copied to a folder of their own, as libFuzzer only takes folders.
function(add_fuzz_target name source library)
    cmake_parse_arguments(FUZZ "" "SEEDS_FOLDER" "SEEDS" ${ARGN})
    add_executable(${name} ${source})
    target_link_libraries(${name} PRIVATE ${library})
    mpqdraft_warnings(${name})
    add_dependencies(MPQDraftFuzzTargets ${name})

    set(seeds)
    if(FUZZ_SEEDS_FOLDER)
        set(seeds ${CMAKE_CURRENT_SOURCE_DIR}/seeds/${FUZZ_SEEDS_FOLDER})
    endif()
    if(FUZZ_SEEDS)
        set(copies ${CMAKE_CURRENT_BINARY_DIR}/seeds/${name})
        foreach(seed ${FUZZ_SEEDS})
            get_filename_component(seedName ${seed} NAME)
            configure_file(${seed} ${copies}/${seedName} COPYONLY)
        endforeach()
        list(APPEND seeds ${copies})
    endif()

    set(timeout 600)
    if(MPQDRAFT_FUZZ)
        target_link_options(${name} PRIVATE -fsanitize=fuzzer)
        if(MPQDRAFT_FUZZ_SECONDS GREATER 0)
            # What it finds that reaches more code goes in the first folder
            set(corpus ${CMAKE_CURRENT_BINARY_DIR}/corpus/${name})
            file(MAKE_DIRECTORY ${corpus})
            set(arguments -max_total_time=${MPQDRAFT_FUZZ_SECONDS} -timeout=10 -rss_limit_mb=2048 ${corpus})
            math(EXPR timeout "${MPQDRAFT_FUZZ_SECONDS} + 600")
        else()
            set(arguments -runs=0)
        endif()
    else()
        target_sources(${name} PRIVATE FuzzDriver.cpp)
        set(arguments --mutations 1000)
    endif()
    add_test(NAME ${name} COMMAND ${name} ${arguments} ${seeds})
    # Where a failure's input is left
    set_tests_properties(${name} PROPERTIES WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR} TIMEOUT ${timeout})
endfunction()

file(GLOB descriptions ${CMAKE_SOURCE_DIR}/tests/*.ini)
file(GLOB_RECURSE icons ${CMAKE_SOURCE_DIR}/app/gui/resources/icons/*.ico)

add_fuzz_target(FuzzPEResources fuzz_peresources.cpp mpqdraft_core SEEDS_FOLDER peresources)
add_fuzz_target(FuzzDescription fuzz_description.cpp mpqdraft_core SEEDS_FOLDER description
    SEEDS ${CMAKE_SOURCE_DIR}/../sdk/sample/sampleplugin.ini ${descriptions})
add_fuzz_target(FuzzModuleNames fuzz_modulenames.cpp mpqdraft_core SEEDS_FOLDER modulenames)
add_fuzz_target(FuzzGameReports fuzz_gamereports.cpp mpqdraft_core SEEDS_FOLDER gamereports)
add_fuzz_target(FuzzIcon fuzz_icon.cpp mpqdraft_sempq SEEDS ${icons})
add_fuzz_target(FuzzStubData fuzz_stubdata.cpp mpqdraft_sempq SEEDS_FOLDER stubdata)
