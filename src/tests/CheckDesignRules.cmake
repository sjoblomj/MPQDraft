# Checks the rules in docs/design.md that a search can check: the GUI doesn't
# talk to the system, nothing below the GUI knows of it or uses Qt, and code
# that's built everywhere has no Windows code of its own.
#
# cmake -DSOURCES=<src folder> -P CheckDesignRules.cmake

# Reports each line matching the pattern in the files
function(forbid rule pattern)
    foreach(file ${ARGN})
        file(STRINGS "${file}" lines REGEX "${pattern}")
        foreach(line IN LISTS lines)
            file(RELATIVE_PATH name "${SOURCES}" "${file}")
            message(SEND_ERROR "${name}: ${rule}: ${line}")
        endforeach()
    endforeach()
endfunction()

# The sources in these folders of src, or a failure if there are none, so that
# a folder that's moved isn't passed over
function(sources_in result)
    set(found "")
    foreach(folder ${ARGN})
        file(GLOB_RECURSE files "${SOURCES}/${folder}/*.cpp" "${SOURCES}/${folder}/*.h")
        if(NOT files)
            message(SEND_ERROR "No sources in ${folder}")
        endif()
        list(APPEND found ${files})
    endforeach()
    set(${result} "${found}" PARENT_SCOPE)
endfunction()

set(WINDOWS_CODE "^[ \t]*#.*(_WIN32|__MINGW|<windows\\.h>|<shell[a-z]*\\.h>|<shlwapi\\.h>)")

sources_in(gui app/gui)
forbid("the GUI gets what it needs of the system from core" "${WINDOWS_CODE}" ${gui})
forbid("the GUI doesn't use common, dll or the command line" "^[ \t]*#[ \t]*include[ \t]+\"(common|dll|app/cli)/" ${gui})

sources_in(below core sempq common dll app/cli)
forbid("only the GUI uses Qt" "^[ \t]*#[ \t]*include[ \t]+[<\"]Q[A-Z][a-z]" ${below})
forbid("nothing below the GUI knows of it" "^[ \t]*#[ \t]*include[ \t]+\"app/gui/" ${below})

# The Windows halves, the stub, and the plugin interface, which authors compile as it is, are Windows'
sources_in(everywhere core sempq)
list(FILTER everywhere EXCLUDE REGEX "(_win\\.cpp|/sempq/stub/.*|/core/MPQDraftPlugin\\.h)$")
forbid("Windows code goes in a _win.cpp file" "${WINDOWS_CODE}" ${everywhere})
