# Runs a test program for ctest, and fails it unless its results file ends with
# its totals and no failures. A test program that crashed under Wine was seen to
# end with exit code 0, partway through, which ctest took as a pass.
#
# cmake -DPROGRAM=<test program> -DRESULTS=<results file> [-DEMULATOR=<runner>] -P RunTest.cmake
#
# ctest runs every test through this, here and on CI's Windows runner (see the
# end of CMakeLists.txt), so a test is judged the same way everywhere. Paths
# may be relative to the folder it's run in.

get_filename_component(PROGRAM "${PROGRAM}" ABSOLUTE)
get_filename_component(RESULTS "${RESULTS}" ABSOLUTE)

# One from an earlier run mustn't stand in for this one's
file(REMOVE "${RESULTS}" "${RESULTS}.output")

# What the program prints goes to a file, not a pipe: Wine's wineserver, which
# the first test to run starts, would keep a pipe open, and the test would wait
# until every other test had ended too
set(output "${RESULTS}.output")
execute_process(
    COMMAND ${EMULATOR} "${PROGRAM}" -o "${RESULTS},txt"
    RESULT_VARIABLE exit_code
    OUTPUT_FILE "${output}"
    ERROR_FILE "${output}"
)
file(READ "${output}" printed)
message("${printed}")

if(NOT EXISTS "${RESULTS}")
    message(FATAL_ERROR "The test program ended with ${exit_code}, and wrote no results to ${RESULTS}")
endif()

# The results, for ctest to show, as what a test program prints itself doesn't
# reach ctest through Wine
file(READ "${RESULTS}" results)
message("${results}")

if(NOT exit_code STREQUAL "0")
    message(FATAL_ERROR "The test program ended with ${exit_code}")
endif()

file(STRINGS "${RESULTS}" totals REGEX "^Totals: ")
if(NOT totals)
    message(FATAL_ERROR "The test program stopped before its totals, in ${RESULTS}")
endif()
if(NOT totals MATCHES "^Totals: [0-9]+ passed, 0 failed,")
    message(FATAL_ERROR "${totals}")
endif()
