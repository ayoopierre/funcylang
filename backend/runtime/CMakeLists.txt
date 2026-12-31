# Boehm garbage collector, built as a static library. CMake downloads the source
# into <build>/_deps/bdwgc-src and never into this repository.
include(FetchContent)

# These must be cache variables: bdwgc ignores plain ones.
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(build_cord OFF CACHE BOOL "" FORCE)
set(enable_docs OFF CACHE BOOL "" FORCE)

FetchContent_Declare(bdwgc
    GIT_REPOSITORY https://github.com/ivmai/bdwgc
    GIT_TAG b5cca9273d23c230fccf2323bdf94b2f0ed21cf5 # v8.2.12
    EXCLUDE_FROM_ALL)
FetchContent_MakeAvailable(bdwgc)

# Next to libfuncyrt.a, where funcyc.sh looks for it.
set_target_properties(gc PROPERTIES
    ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)

# It inherits our strict LLVM warning flags; do not show warnings for its code.
target_compile_options(gc PRIVATE -w)

add_library(funcyrt STATIC rt.c)
add_library(funcyrt_main STATIC main.c)

foreach(t funcyrt funcyrt_main)
    set_target_properties(${t} PROPERTIES
        C_STANDARD 11
        C_STANDARD_REQUIRED ON
        ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)

    target_include_directories(${t} PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>$<INSTALL_INTERFACE:include>)

    target_compile_options(${t} PRIVATE -Wall -Wextra -fPIC)
endforeach()

# Provides <gc.h>, and builds libgc.a together with the runtime.
target_link_libraries(funcyrt PUBLIC gc)

install(TARGETS funcyrt funcyrt_main gc ARCHIVE DESTINATION lib)
install(FILES include/funcy_rt.h DESTINATION include)
