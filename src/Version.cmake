# MPQDraft's version is a date, as its releases are tagged, such as
# "2026-09-13", or a date with a suffix, such as "2026-12-01-beta". The suffix
# is part of its name, such as the exe's, but not of its numbers, as Windows'
# version numbers and the plugins' are only numbers.

# Reads a version into <prefix>_VERSION, its name, and <prefix>_MAJOR, _MINOR
# and _PATCH, its year, month and day, without leading zeros, which C would take
# as octal. If it isn't a version, <prefix>_ERROR says why.
function(mpqdraft_parse_version input prefix)
    foreach(part VERSION MAJOR MINOR PATCH ERROR)
        unset(${prefix}_${part} PARENT_SCOPE)
    endforeach()
    if(NOT input MATCHES "^([0-9][0-9][0-9][0-9])-([0-9][0-9])-([0-9][0-9])(-[0-9A-Za-z.]+)?$")
        set(${prefix}_ERROR "a version must be a date, as YYYY-MM-DD, or a date and a suffix of letters, digits and dots, as YYYY-MM-DD-beta, not \"${input}\"" PARENT_SCOPE)
        return()
    endif()
    math(EXPR minor "${CMAKE_MATCH_2}")
    math(EXPR patch "${CMAKE_MATCH_3}")
    set(${prefix}_VERSION "${input}" PARENT_SCOPE)
    set(${prefix}_MAJOR "${CMAKE_MATCH_1}" PARENT_SCOPE)
    set(${prefix}_MINOR "${minor}" PARENT_SCOPE)
    set(${prefix}_PATCH "${patch}" PARENT_SCOPE)
endfunction()
