# cmake/cpack/ExtractDebugSymbols.cmake
# Splits debug info out of each given binary into a build-id-keyed
# .debug file (same /usr/lib/debug/.build-id/xx/yyyy.debug layout
# Debian's own dh_strip uses for -dbgsym packages - gdb/coredumpctl find
# it automatically via the binary's own build-id note, no extra config
# needed on the box that installs it). The binary itself is left
# stripped, with a .gnu_debuglink section pointing at the split-out file.
#
# Called as a cmake script (-P) at build time, see CMakeLists.txt's own
# extract_debug_symbols target.
#
# Parameters (passed via -D):
#   DEBUG_ROOT - where to write usr/lib/debug/.build-id/... (packaged as
#                its own CPack "Debug" component, see DebianPackage.cmake)
#   BINARIES   - semicolon-separated list of built binaries/libraries

find_program(OST_OBJCOPY objcopy)
find_program(OST_READELF readelf)
if(NOT OST_OBJCOPY OR NOT OST_READELF)
    message(FATAL_ERROR "ExtractDebugSymbols: objcopy/readelf not found (binutils missing?)")
endif()

foreach(_bin ${BINARIES})
    if(NOT EXISTS "${_bin}")
        message(FATAL_ERROR "ExtractDebugSymbols: ${_bin} does not exist")
    endif()

    execute_process(
        COMMAND "${OST_READELF}" -n "${_bin}"
        OUTPUT_VARIABLE _notes
    )
    string(REGEX MATCH "Build ID: ([0-9a-f]+)" _ "${_notes}")
    if(NOT CMAKE_MATCH_1)
        message(FATAL_ERROR "ExtractDebugSymbols: no build-id note in ${_bin} - check -Wl,--build-id is on")
    endif()
    set(_id "${CMAKE_MATCH_1}")
    string(SUBSTRING "${_id}" 0 2 _id_dir)
    string(SUBSTRING "${_id}" 2 -1 _id_rest)

    set(_debug_dir "${DEBUG_ROOT}/usr/lib/debug/.build-id/${_id_dir}")
    set(_debug_file "${_debug_dir}/${_id_rest}.debug")
    file(MAKE_DIRECTORY "${_debug_dir}")

    execute_process(
        COMMAND "${OST_OBJCOPY}" --only-keep-debug "${_bin}" "${_debug_file}"
        RESULT_VARIABLE _rc
    )
    if(NOT _rc EQUAL 0)
        message(FATAL_ERROR "ExtractDebugSymbols: objcopy --only-keep-debug failed on ${_bin}")
    endif()

    execute_process(
        COMMAND "${OST_OBJCOPY}" --strip-debug "--add-gnu-debuglink=${_debug_file}" "${_bin}"
        RESULT_VARIABLE _rc2
    )
    if(NOT _rc2 EQUAL 0)
        message(FATAL_ERROR "ExtractDebugSymbols: objcopy --strip-debug/--add-gnu-debuglink failed on ${_bin}")
    endif()
endforeach()
