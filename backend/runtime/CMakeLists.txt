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

install(TARGETS funcyrt funcyrt_main ARCHIVE DESTINATION lib)
install(FILES include/funcy_rt.h DESTINATION include)