# Source packages.
#
# Each package is a Git checkout in ${IDP_PACKAGES_DIR}/<name> (third_party/
# by default), shared by every build directory and kept when a build
# directory is deleted:
#
#   - missing:      cloned at the newest revision of its ref
#   - present:      moved to the newest revision of its ref when the remote
#                   is reachable (IDP_UPDATE_PACKAGES)
#   - unreachable:  the cached checkout is used as it is
#
# A ref is a branch, a tag or a commit. Pass -DIDP_<NAME>_REF=<ref> to pin one.
# A package directory without .git (for example an unpacked archive) is used
# as it is and never updated.

include_guard(GLOBAL)

set(IDP_PACKAGES_DIR "${CMAKE_SOURCE_DIR}/third_party" CACHE PATH
    "Directory that holds the fetched source packages")
option(IDP_UPDATE_PACKAGES
    "Update source packages to the newest revision of their ref when configuring" ON)
set(IDP_PACKAGES_TIMEOUT 120 CACHE STRING
    "Seconds allowed for one package clone or update")
mark_as_advanced(IDP_PACKAGES_DIR IDP_UPDATE_PACKAGES IDP_PACKAGES_TIMEOUT)

find_package(Git QUIET)

# Run git in DIR. Sets _idp_git_result and _idp_git_output in the caller.
macro(_idp_package_git dir)
    execute_process(
        COMMAND "${GIT_EXECUTABLE}" -C "${dir}" ${ARGN}
        RESULT_VARIABLE _idp_git_result
        OUTPUT_VARIABLE _idp_git_output
        ERROR_VARIABLE _idp_git_error
        OUTPUT_STRIP_TRAILING_WHITESPACE
        ERROR_STRIP_TRAILING_WHITESPACE
        TIMEOUT ${IDP_PACKAGES_TIMEOUT})
    if(NOT _idp_git_result EQUAL 0 AND _idp_git_error)
        set(_idp_git_output "${_idp_git_error}")
    endif()
endmacro()

# idp_fetch_package(<name> <git-url> <ref> <out-var>)
# Makes ${IDP_PACKAGES_DIR}/<name> available and stores its path in <out-var>.
function(idp_fetch_package name url ref out_var)
    set(dir "${IDP_PACKAGES_DIR}/${name}")
    set(${out_var} "${dir}" PARENT_SCOPE)

    if(EXISTS "${dir}" AND NOT EXISTS "${dir}/.git")
        message(STATUS "Package ${name}: using unmanaged copy in ${dir}")
        return()
    endif()

    if(NOT GIT_FOUND)
        if(EXISTS "${dir}")
            message(STATUS "Package ${name}: Git not found, using cached copy")
            return()
        endif()
        message(FATAL_ERROR
            "Package ${name} is missing from ${dir} and Git is not installed to fetch it.")
    endif()

    if(NOT EXISTS "${dir}")
        # Clone into a temporary directory and move it into place only when
        # complete, so an interrupted download never leaves a broken package.
        set(tmp "${dir}.partial")
        file(REMOVE_RECURSE "${tmp}")
        file(MAKE_DIRECTORY "${tmp}")
        message(STATUS "Package ${name}: fetching ${ref} from ${url}")
        _idp_package_git("${tmp}" init -q)
        _idp_package_git("${tmp}" remote add origin "${url}")
        _idp_package_git("${tmp}" fetch -q --depth 1 origin "${ref}")
        if(_idp_git_result EQUAL 0)
            _idp_package_git("${tmp}" checkout -q --detach FETCH_HEAD)
        endif()
        if(NOT _idp_git_result EQUAL 0)
            file(REMOVE_RECURSE "${tmp}")
            message(FATAL_ERROR
                "Could not fetch package ${name} (${ref}) from ${url}:\n"
                "${_idp_git_output}")
        endif()
        file(RENAME "${tmp}" "${dir}")
    elseif(IDP_UPDATE_PACKAGES)
        _idp_package_git("${dir}" fetch -q --depth 1 origin "${ref}")
        if(NOT _idp_git_result EQUAL 0)
            message(WARNING
                "Could not update package ${name} from ${url}; "
                "building with the cached copy.\n${_idp_git_output}")
        else()
            _idp_package_git("${dir}" rev-parse HEAD)
            set(old "${_idp_git_output}")
            _idp_package_git("${dir}" rev-parse "FETCH_HEAD^{commit}")
            set(new "${_idp_git_output}")
            if(NOT old STREQUAL new)
                _idp_package_git("${dir}" checkout -q --detach "${new}")
                if(NOT _idp_git_result EQUAL 0)
                    message(WARNING
                        "Could not update package ${name} to ${ref} "
                        "(local changes in ${dir}?); building with the cached copy.\n"
                        "${_idp_git_output}")
                endif()
            endif()
        endif()
    endif()

    _idp_package_git("${dir}" log -1 "--format=%h %cs")
    message(STATUS "Package ${name}: ${ref} at ${_idp_git_output}")
endfunction()
