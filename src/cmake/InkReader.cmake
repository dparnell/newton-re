# The ink reader (docs/recognition/ink-reader.md), our own reader of
# handwritten words, which has a repository of its own.
#
#   -DNEWTON_INKREADER=ON     newton is built with it.  Off (the default)
#                             nothing of it is built, and no choice offers it
#   -DNEWTON_INKREADER_SOURCE=<folder>    where it is; else a folder
#                             ink-reader beside the one newton-re is in, or
#                             beside newton-re; else the version below is
#                             fetched into the build folder
#
# Each build folder remembers both.  Sets INKREADER_ROOT, and makes the library
# inkreader_full, which carries NEWTON_INKREADER=1 to what is linked with it.
# (Its word list is made and its network put beside newton: host/CMakeLists.txt.)
option(NEWTON_INKREADER "build newton with the ink reader (a repository of its own)" OFF)
set(NEWTON_INKREADER_SOURCE "" CACHE PATH "the ink reader's folder; empty: ink-reader beside newton-re, else fetched")
# (the version newton-re was last tested with)
set(INKREADER_URL https://github.com/shaarkster/ink-reader.git)
set(INKREADER_VERSION d4acc82e7d310a15a164dc43607a1c64f5912de4)

if(NEWTON_INKREADER)
    set(INKREADER_ROOT "")
    if(NEWTON_INKREADER_SOURCE)
        set(INKREADER_ROOT "${NEWTON_INKREADER_SOURCE}")
    else()
        foreach(near ../../ink-reader ../../../ink-reader)
            get_filename_component(near "${CMAKE_CURRENT_SOURCE_DIR}/${near}" ABSOLUTE)
            if(NOT INKREADER_ROOT AND EXISTS "${near}/full/InkReader.h")
                set(INKREADER_ROOT "${near}")
            endif()
        endforeach()
    endif()
    find_package(Git QUIET)
    if(NOT INKREADER_ROOT)
        set(INKREADER_ROOT "${CMAKE_BINARY_DIR}/ink-reader-${INKREADER_VERSION}")
        if(NOT EXISTS "${INKREADER_ROOT}/full/InkReader.h")
            set(failed "git was not found")
            if(GIT_EXECUTABLE)
                message(STATUS "NEWTON_INKREADER: fetching ${INKREADER_URL}")
                foreach(step "init;-q;${INKREADER_ROOT}"
                             "-C;${INKREADER_ROOT};fetch;-q;--depth;1;${INKREADER_URL};${INKREADER_VERSION}"
                             "-C;${INKREADER_ROOT};checkout;-q;FETCH_HEAD")
                    # (it must not stop to ask for a name and a password)
                    execute_process(COMMAND ${CMAKE_COMMAND} -E env GIT_TERMINAL_PROMPT=0 GIT_ASKPASS= ${GIT_EXECUTABLE} ${step}
                                    TIMEOUT 60 RESULT_VARIABLE result ERROR_VARIABLE failed)
                    if(NOT result EQUAL 0)
                        break()
                    endif()
                endforeach()
            endif()
        endif()
        if(NOT EXISTS "${INKREADER_ROOT}/full/InkReader.h")
            message(FATAL_ERROR "NEWTON_INKREADER is ON, but the ink reader is not here and could not be fetched from "
                "${INKREADER_URL}:\n${failed}\nPut it in a folder ink-reader beside newton-re, or say where it is with "
                "-DNEWTON_INKREADER_SOURCE=<folder>, or build without it (-DNEWTON_INKREADER=OFF).")
        endif()
    elseif(NOT EXISTS "${INKREADER_ROOT}/full/InkReader.h")
        message(FATAL_ERROR "NEWTON_INKREADER_SOURCE: no ink reader in ${INKREADER_ROOT} (it has no full/InkReader.h)")
    elseif(GIT_EXECUTABLE)
        execute_process(COMMAND ${GIT_EXECUTABLE} -C "${INKREADER_ROOT}" rev-parse HEAD
                        OUTPUT_VARIABLE version OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
        execute_process(COMMAND ${GIT_EXECUTABLE} -C "${INKREADER_ROOT}" status --porcelain -- full network small/SmallReader.h package/rules.inc package/cut.inc CMakeLists.txt
                        OUTPUT_VARIABLE changed OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
        if(NOT version STREQUAL INKREADER_VERSION OR changed)
            if(changed)
                string(APPEND version ", with changes")
            endif()
            message(WARNING "The ink reader in ${INKREADER_ROOT} (${version}) is not the version newton-re was "
                "tested with (${INKREADER_VERSION}): run its tests and recognition.InkReader, then change src/cmake/InkReader.cmake.")
        endif()
    endif()
    message(STATUS "NEWTON_INKREADER: ${INKREADER_ROOT}")
    add_subdirectory("${INKREADER_ROOT}" "${CMAKE_BINARY_DIR}/ink-reader" EXCLUDE_FROM_ALL)
    target_compile_definitions(inkreader_full INTERFACE NEWTON_INKREADER=1)
    target_include_directories(inkreader_full INTERFACE "${INKREADER_ROOT}")
endif()
