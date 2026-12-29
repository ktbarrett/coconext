include_guard(GLOBAL)

option(
    COCONEXT_DEVELOPER_MODE
    "Enable strict warnings, debug information, and coverage for coconext targets"
    OFF
)

function(coconext_enable_developer_mode target)
    if(NOT COCONEXT_DEVELOPER_MODE)
        return()
    endif()

    if(MSVC)
        target_compile_options(${target} PRIVATE /Od /W4 /WX /Zi)
    elseif(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang|AppleClang")
        target_compile_options(
            ${target}
            PRIVATE --coverage -g -Og -Wall -Wextra -Wpedantic -Werror
        )
        target_link_options(${target} PRIVATE --coverage)
        coconext_map_installed_headers_to_source(${target})
    else()
        message(WARNING
            "COCONEXT_DEVELOPER_MODE has no flags for ${CMAKE_CXX_COMPILER_ID}"
        )
    endif()
endfunction()

# A test project compiles the copy of the headers that the package installs. Without the map, the coverage of that copy has the installed paths and does not merge with the coverage of the source headers from the library build.
function(coconext_map_installed_headers_to_source target)
    if(NOT TARGET coconext::coconext)
        return()
    endif()
    get_target_property(imported coconext::coconext IMPORTED)
    if(NOT imported)
        return()
    endif()

    get_target_property(installed coconext::coconext INTERFACE_INCLUDE_DIRECTORIES)
    get_filename_component(source "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../cpp" ABSOLUTE)
    target_compile_options(
        ${target}
        PRIVATE
            "-ffile-prefix-map=${installed}/coconext/=${source}/coconext/include/coconext/"
            "-ffile-prefix-map=${installed}/coconext_nb/=${source}/coconext_nb/include/coconext_nb/"
    )
endfunction()
