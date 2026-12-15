add_executable(open_bloomrf_tests
        trace_tree_test.cpp
        dtt_storage_layout_test.cpp
        dyadic_trace_tree_test.cpp
        storage_test.cpp
        trace_accessor_test.cpp
        key_encoding_test.cpp
        trace_mask_test.cpp
        dyadic_decomposer_test.cpp
        configurator_test.cpp
        bloomrf_h_test.cpp
        bloomrf_hpp_test.cpp
        serializable_test.cpp
)

target_link_libraries(open_bloomrf_tests
        PRIVATE
        open_bloomrf
        open_bloomrf_configurator
        GTest::gtest
        GTest::gtest_main
)

if(MSVC)
    target_compile_options(open_bloomrf_tests PRIVATE /arch:AVX2 /O2 /openmp:experimental)
else()
    target_compile_options(open_bloomrf_tests PRIVATE -march=native -O3 -fopenmp-simd)
endif()


target_compile_options(open_bloomrf_tests PRIVATE
        $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Wopenmp-simd>
        #;-fsanitize=address,undefined;-fno-omit-frame-pointer>#; -fopt-info-vec-optimized;-fopt-info-vec-missed>
        $<$<CXX_COMPILER_ID:MSVC>:/W4>
)

add_link_options(-fsanitize=address,undefined)

include(GoogleTest)
gtest_discover_tests(open_bloomrf_tests)