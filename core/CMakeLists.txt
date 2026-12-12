add_library(open_bloomrf STATIC
        src/open_bloomrf.cpp
        include/open_bloomrf/dyadic/trace_level.hpp
        include/open_bloomrf/dyadic/decomposer.hpp
        include/open_bloomrf/dyadic/interval.hpp
        src/dyadic/decomposer.cpp
        src/dyadic/trace_level.cpp
        include/open_bloomrf/open_bloomrf.hpp
        include/open_bloomrf/storage/storage_layout.hpp
        include/open_bloomrf/dyadic/dyadic_trace_tree.hpp
        src/storage/storage_layout.cpp
        include/open_bloomrf/storage/bit_array.hpp
        include/open_bloomrf/storage/cache_line_block.hpp
        include/open_bloomrf/access/trace_accessor.hpp
        include/open_bloomrf/access/trace_mask_strategy.hpp
        include/open_bloomrf/access/trace_mask.hpp
        include/open_bloomrf/access/piecewise_monotone_trace_mask_strategy.hpp
        include/open_bloomrf/access/encoded_key.hpp
        include/open_bloomrf/access/reverse_piecewise_monotone_mask_strategy.hpp
        include/open_bloomrf/access/dyadic_trace_tree_accessor.hpp
)


target_include_directories(open_bloomrf
        PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(open_bloomrf
        PRIVATE
        open_bloomrf_configurator
)

if(MSVC)
    target_compile_options(open_bloomrf PRIVATE /arch:AVX2 /O2 /openmp:experimental)
else()
    target_compile_options(open_bloomrf PRIVATE -march=native -O3 -fopenmp-simd)
endif()

target_compile_features(open_bloomrf PUBLIC cxx_std_23)

target_compile_options(open_bloomrf PRIVATE
        $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Wopenmp-simd>
        #;-fsanitize=address,undefined;-fno-omit-frame-pointer>#;-Wopenmp-simd; -fopt-info-vec-optimized;-fopt-info-vec-missed>
        $<$<CXX_COMPILER_ID:MSVC>:/W4>
)

add_link_options(-fsanitize=address,undefined)