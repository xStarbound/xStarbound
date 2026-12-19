if(UNIX)
    find_package(PkgConfig QUIET)
    pkg_check_modules(re2 QUIET re2)
endif()

if(NOT re2_FOUND)
    find_path(re2_INCLUDE_DIRS re2/re2.h)
    find_library(re2_LIBRARY re2)
else()
    set(re2_LIBRARY ${pkgcfg_lib_re2_re2})
endif()

include(FindPackageHandleStandardArgs)
find_package_handle_standard_args(re2
        REQUIRED_VARS re2_INCLUDE_DIRS re2_LIBRARY
)

if(re2_FOUND AND NOT TARGET re2::re2)
    add_library(re2::re2 UNKNOWN IMPORTED)
    set_target_properties(re2::re2 PROPERTIES
            IMPORTED_LOCATION "${re2_LIBRARY}"
            INTERFACE_INCLUDE_DIRECTORIES "${re2_INCLUDE_DIRS}"
    )
endif()

mark_as_advanced(re2_LIBRARIES)
mark_as_advanced(re2_INCLUDE_DIRS)
mark_as_advanced(re2_FOUND)
