# Resolves the firmware version from Git tags and branch names.
#
# Sets the following variables in the caller's scope:
#   GREENCLOCK_VERSION_MAJOR
#   GREENCLOCK_VERSION_MINOR
#   GREENCLOCK_VERSION_PATCH
#   GREENCLOCK_VERSION_NUMERIC  (e.g. "0.1.0")
#   GREENCLOCK_VERSION          (full version string without leading 'v',
#                                e.g. "0.1.0", "0.1.0-3-g8286df0", "0.1.0-dirty")
#
# Resolution order:
#   1. Exact tag matching v<X>.<Y>.<Z> on HEAD       -> <X>.<Y>.<Z>[-dirty]
#   2. Branch named release/<X>.<Y>.<Z> or release-* -> <X>.<Y>.<Z>-g<sha>[-dirty]
#   3. Nearest reachable tag matching v<X>.<Y>.<Z>   -> <X>.<Y>.<Z>-<N>-g<sha>[-dirty]
#   4. Fallback when no matching tags exist          -> 0.0.0-<commits>-g<sha>[-dirty]

set(_gc_repo_dir "${CMAKE_CURRENT_LIST_DIR}/..")

set(GREENCLOCK_VERSION_MAJOR 0)
set(GREENCLOCK_VERSION_MINOR 0)
set(GREENCLOCK_VERSION_PATCH 0)
set(GREENCLOCK_VERSION_NUMERIC "0.0.0")
set(GREENCLOCK_VERSION "0.0.0-unknown")

find_package(Git QUIET)
if(GIT_FOUND)
    execute_process(
        COMMAND "${GIT_EXECUTABLE}" rev-parse --is-inside-work-tree
        WORKING_DIRECTORY "${_gc_repo_dir}"
        OUTPUT_VARIABLE _gc_is_git
        ERROR_QUIET
        OUTPUT_STRIP_TRAILING_WHITESPACE
    )

    if(_gc_is_git STREQUAL "true")
        set(_gc_dirty "")
        execute_process(
            COMMAND "${GIT_EXECUTABLE}" status --porcelain
            WORKING_DIRECTORY "${_gc_repo_dir}"
            OUTPUT_VARIABLE _gc_status
            ERROR_QUIET
            OUTPUT_STRIP_TRAILING_WHITESPACE
        )
        if(NOT _gc_status STREQUAL "")
            set(_gc_dirty "-dirty")
        endif()

        execute_process(
            COMMAND "${GIT_EXECUTABLE}" rev-parse --short=7 HEAD
            WORKING_DIRECTORY "${_gc_repo_dir}"
            OUTPUT_VARIABLE _gc_sha
            ERROR_QUIET
            OUTPUT_STRIP_TRAILING_WHITESPACE
        )

        # 1. Exact tag on HEAD (e.g. v0.1.0)
        execute_process(
            COMMAND "${GIT_EXECUTABLE}" describe --tags --exact-match --match "v[0-9]*"
            WORKING_DIRECTORY "${_gc_repo_dir}"
            RESULT_VARIABLE _gc_exact_rc
            OUTPUT_VARIABLE _gc_exact_tag
            ERROR_QUIET
            OUTPUT_STRIP_TRAILING_WHITESPACE
        )

        if(_gc_exact_rc EQUAL 0 AND _gc_exact_tag MATCHES "^v([0-9]+)\\.([0-9]+)\\.([0-9]+)(.*)$")
            set(GREENCLOCK_VERSION_MAJOR "${CMAKE_MATCH_1}")
            set(GREENCLOCK_VERSION_MINOR "${CMAKE_MATCH_2}")
            set(GREENCLOCK_VERSION_PATCH "${CMAKE_MATCH_3}")
            set(_gc_suffix "${CMAKE_MATCH_4}")
            set(GREENCLOCK_VERSION_NUMERIC "${GREENCLOCK_VERSION_MAJOR}.${GREENCLOCK_VERSION_MINOR}.${GREENCLOCK_VERSION_PATCH}")
            set(GREENCLOCK_VERSION "${GREENCLOCK_VERSION_NUMERIC}${_gc_suffix}${_gc_dirty}")
        else()
            # 2. Release branch (e.g. release/0.2.0 or release-0.2.0)
            execute_process(
                COMMAND "${GIT_EXECUTABLE}" symbolic-ref --quiet --short HEAD
                WORKING_DIRECTORY "${_gc_repo_dir}"
                RESULT_VARIABLE _gc_branch_rc
                OUTPUT_VARIABLE _gc_branch
                ERROR_QUIET
                OUTPUT_STRIP_TRAILING_WHITESPACE
            )

            if(_gc_branch_rc EQUAL 0 AND _gc_branch MATCHES "^release[/-]v?([0-9]+)\\.([0-9]+)\\.([0-9]+)$")
                set(GREENCLOCK_VERSION_MAJOR "${CMAKE_MATCH_1}")
                set(GREENCLOCK_VERSION_MINOR "${CMAKE_MATCH_2}")
                set(GREENCLOCK_VERSION_PATCH "${CMAKE_MATCH_3}")
                set(GREENCLOCK_VERSION_NUMERIC "${GREENCLOCK_VERSION_MAJOR}.${GREENCLOCK_VERSION_MINOR}.${GREENCLOCK_VERSION_PATCH}")
                set(GREENCLOCK_VERSION "${GREENCLOCK_VERSION_NUMERIC}-g${_gc_sha}${_gc_dirty}")
            else()
                # 3. Nearest reachable tag (e.g. v0.1.0-3-g8286df0)
                execute_process(
                    COMMAND "${GIT_EXECUTABLE}" describe --tags --long --match "v[0-9]*"
                    WORKING_DIRECTORY "${_gc_repo_dir}"
                    RESULT_VARIABLE _gc_desc_rc
                    OUTPUT_VARIABLE _gc_desc
                    ERROR_QUIET
                    OUTPUT_STRIP_TRAILING_WHITESPACE
                )

                if(_gc_desc_rc EQUAL 0 AND _gc_desc MATCHES "^v([0-9]+)\\.([0-9]+)\\.([0-9]+)(.*)$")
                    set(GREENCLOCK_VERSION_MAJOR "${CMAKE_MATCH_1}")
                    set(GREENCLOCK_VERSION_MINOR "${CMAKE_MATCH_2}")
                    set(GREENCLOCK_VERSION_PATCH "${CMAKE_MATCH_3}")
                    set(_gc_suffix "${CMAKE_MATCH_4}")
                    set(GREENCLOCK_VERSION_NUMERIC "${GREENCLOCK_VERSION_MAJOR}.${GREENCLOCK_VERSION_MINOR}.${GREENCLOCK_VERSION_PATCH}")
                    set(GREENCLOCK_VERSION "${GREENCLOCK_VERSION_NUMERIC}${_gc_suffix}${_gc_dirty}")
                elseif(NOT _gc_sha STREQUAL "")
                    # 4. No matching tags yet
                    execute_process(
                        COMMAND "${GIT_EXECUTABLE}" rev-list --count HEAD
                        WORKING_DIRECTORY "${_gc_repo_dir}"
                        OUTPUT_VARIABLE _gc_count
                        ERROR_QUIET
                        OUTPUT_STRIP_TRAILING_WHITESPACE
                    )
                    if(_gc_count STREQUAL "")
                        set(GREENCLOCK_VERSION "0.0.0-g${_gc_sha}${_gc_dirty}")
                    else()
                        set(GREENCLOCK_VERSION "0.0.0-${_gc_count}-g${_gc_sha}${_gc_dirty}")
                    endif()
                endif()
            endif()
        endif()
    endif()
endif()

message(STATUS "Greenclock version: ${GREENCLOCK_VERSION}")
