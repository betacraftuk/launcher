if(NOT BETACRAFT_VERSION)
    set(BETACRAFT_VERSION "dev")
endif()

set(BETACRAFT_FULL_VERSION "${BETACRAFT_VERSION}")

find_package(Git QUIET)
if(GIT_FOUND)
    execute_process(
        COMMAND "${GIT_EXECUTABLE}" rev-parse --short=7 HEAD
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
        OUTPUT_VARIABLE git_hash
        OUTPUT_STRIP_TRAILING_WHITESPACE
        ERROR_QUIET
    )
    execute_process(
        COMMAND "${GIT_EXECUTABLE}" rev-parse --git-path logs/HEAD
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
        OUTPUT_VARIABLE git_head_log
        OUTPUT_STRIP_TRAILING_WHITESPACE
        ERROR_QUIET
    )
    get_filename_component(git_head_log "${git_head_log}" ABSOLUTE BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
    if(EXISTS "${git_head_log}" AND NOT IS_DIRECTORY "${git_head_log}")
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${git_head_log}")
    endif()

    if(git_hash AND NOT BETACRAFT_VERSION MATCHES "-${git_hash}$")
        string(APPEND BETACRAFT_FULL_VERSION "-${git_hash}")
    endif()
endif()
