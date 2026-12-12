include(FetchContent)
set(BENCHMARK_ENABLE_TESTING OFF CACHE BOOL "" FORCE)
set(BENCHMARK_ENABLE_GTEST_TESTS OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
        benchmark
        GIT_REPOSITORY https://github.com/google/benchmark.git
        GIT_TAG v1.10.0
)
FetchContent_MakeAvailable(benchmark)



add_executable(open_bloomrf_bench open_bloomrf_tps_fpr.cpp)
target_link_libraries(open_bloomrf_bench PRIVATE open_bloomrf open_bloomrf_configurator benchmark::benchmark)

if(MSVC)
    target_compile_options(open_bloomrf_bench PRIVATE /arch:AVX2 /O2 /openmp:experimental)
else()
    target_compile_options(open_bloomrf_bench PRIVATE -march=native -O3 -fopenmp-simd)
endif()


target_compile_options(open_bloomrf_bench PRIVATE
        $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Wopenmp-simd>
        #;-fsanitize=address,undefined;-fno-omit-frame-pointer>#; -fopt-info-vec-optimized;-fopt-info-vec-missed>
        $<$<CXX_COMPILER_ID:MSVC>:/W4>
)