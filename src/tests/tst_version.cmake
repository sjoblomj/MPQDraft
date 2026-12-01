# Tests Version.cmake's reading of a release's version. Run with:
# cmake -P tst_version.cmake
include(${CMAKE_CURRENT_LIST_DIR}/../Version.cmake)

set(failures 0)

# A version that's read, and what it's read as: the name, then the numbers
function(expect_version input name major minor patch)
    mpqdraft_parse_version("${input}" got)
    if(got_ERROR)
        message(SEND_ERROR "\"${input}\" was refused: ${got_ERROR}")
    elseif(NOT got_VERSION STREQUAL name OR NOT got_MAJOR STREQUAL major
            OR NOT got_MINOR STREQUAL minor OR NOT got_PATCH STREQUAL patch)
        message(SEND_ERROR "\"${input}\" was read as \"${got_VERSION}\" ${got_MAJOR}.${got_MINOR}.${got_PATCH}, not \"${name}\" ${major}.${minor}.${patch}")
    endif()
endfunction()

function(expect_refused input)
    mpqdraft_parse_version("${input}" got)
    if(NOT got_ERROR)
        message(SEND_ERROR "\"${input}\" was taken, as \"${got_VERSION}\"")
    endif()
endfunction()

# The numbers have no leading zeros, which C would take as octal
expect_version("2026-09-13" "2026-09-13" 2026 9 13)
expect_version("2026-12-01" "2026-12-01" 2026 12 1)
expect_version("2026-12-01-beta" "2026-12-01-beta" 2026 12 1)
expect_version("2026-12-01-beta2" "2026-12-01-beta2" 2026 12 1)
expect_version("2026-12-01-rc.1" "2026-12-01-rc.1" 2026 12 1)

expect_refused("")
expect_refused("beta")
expect_refused("2026-12")
expect_refused("2026-12-1")
expect_refused("26-12-01")
expect_refused("2026-12-01-")
expect_refused("2026-12-01beta")
expect_refused("2026-12-01 beta")
expect_refused("2026-12-01-beta/x")
expect_refused("v2026-12-01")
