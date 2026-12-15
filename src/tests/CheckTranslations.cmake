# Fails if a text in MPQDraft's GUI has no translation in one of its languages.
#
# cmake -DLUPDATE=<lupdate> -DSOURCES=<src/app/gui> -DWORK=<folder to use> -P CheckTranslations.cmake
#
# lupdate compares the texts in the source with the translation files, and marks
# those without a finished translation. It's run on copies, so the files in the
# source tree are left as they are.

file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}")
file(GLOB translations "${SOURCES}/translations/*.ts")
if(NOT translations)
    message(FATAL_ERROR "No translation files in ${SOURCES}/translations")
endif()
file(COPY ${translations} DESTINATION "${WORK}")
file(GLOB copies "${WORK}/*.ts")

execute_process(
    COMMAND "${LUPDATE}" "${SOURCES}" -ts ${copies} -no-obsolete -locations none
    RESULT_VARIABLE exit_code
    OUTPUT_VARIABLE output
    ERROR_VARIABLE output
)
if(NOT exit_code EQUAL 0)
    message(FATAL_ERROR "lupdate failed (${exit_code}):\n${output}")
endif()

set(missing "")
foreach(copy ${copies})
    get_filename_component(name "${copy}" NAME)
    file(READ "${copy}" text)
    # CMake's lists are split at semicolons, which the texts have too
    string(REPLACE ";" "," text "${text}")
    string(REGEX MATCHALL "<source>[^<]*</source>[^<]*(<comment>[^<]*</comment>[^<]*)?<translation type=\"unfinished\"" unfinished "${text}")
    foreach(message ${unfinished})
        string(REGEX REPLACE "^<source>([^<]*)</source>.*" "\\1" source "${message}")
        string(REPLACE "&apos," "'" source "${source}")
        string(APPEND missing "  ${name}: ${source}\n")
    endforeach()
    # In case one is written in a way the above doesn't expect
    if(NOT unfinished AND text MATCHES "type=\"unfinished\"")
        string(APPEND missing "  ${name}: see ${copy}\n")
    endif()
endforeach()
if(missing)
    message(FATAL_ERROR "Not translated (see Updating a translation in README.md):\n${missing}")
endif()
