# Host tools over the recognition engine (not tests).

# a record of the Rosetta engine's calls played through it again
# (recognition/RosettaCalls.h; docs/recognition/README.md, "Rosetta against the ROM")
add_executable(rosettacalls rosettacalls.cpp)
target_link_libraries(rosettacalls PRIVATE recognition memory)
target_compile_definitions(rosettacalls PRIVATE "NEWTON_OBJECTS=\"${NEWTON_OBJECTS_FILE}\"")

# the record written by test_Reading's synthetic words, played back through
# rosettacalls (and, where `unicorn` is installed, through the ROM's own
# engine by rosettarom.py): tools/newton-rom/tests/test_rosettacalls.py
find_package(Python3 COMPONENTS Interpreter)
if(Python3_FOUND)
    # NEWTON_UNICORN_PYTHON: the command that runs a Python which has
    # `unicorn`, when the plain one does not - e.g.
    # "<repo>/tools/newton-rom/analysis/unicorn-local.sh;python" (that
    # script's header).  Without unicorn the ROM side is skipped, and the
    # test says so.
    set(NEWTON_UNICORN_PYTHON "${Python3_EXECUTABLE}" CACHE STRING
        "command running a Python with the unicorn package (tools.RosettaCalls' ROM side)")
    add_test(NAME tools.RosettaCalls
             COMMAND ${NEWTON_UNICORN_PYTHON} ${CMAKE_SOURCE_DIR}/../tools/newton-rom/tests/test_rosettacalls.py
                     $<TARGET_FILE:test_Reading> $<TARGET_FILE:rosettacalls> ${NEWTON_ROM_BUILD_DIR})
    set_tests_properties(tools.RosettaCalls PROPERTIES PASS_REGULAR_EXPRESSION "test_rosettacalls: all passed")
endif()

# readink: our own handwriting reader on files of strokes - its answers and
# how long each took (docs/recognition/ink-reader.md)
if(NEWTON_INKREADER)
    add_executable(readink ${INKREADER_ROOT}/full/readink.cpp)
    target_link_libraries(readink PRIVATE inkreader_full)
endif()
