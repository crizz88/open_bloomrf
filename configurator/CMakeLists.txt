add_library(open_bloomrf_configurator STATIC
        src/planner.cpp
        src/fpr_model.cpp
)

target_include_directories(open_bloomrf_configurator
        PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(open_bloomrf_configurator
        PUBLIC
        open_bloomrf
)

target_compile_features(open_bloomrf_configurator PUBLIC cxx_std_23)


if(MSVC)
    target_compile_options(open_bloomrf_configurator PRIVATE /arch:AVX2 /O2 /openmp:experimental)
else()
    target_compile_options(open_bloomrf_configurator PRIVATE -march=native -O3 -fopenmp-simd)
endif()


target_compile_options(open_bloomrf_configurator PRIVATE
        $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Wopenmp-simd>
        $<$<CXX_COMPILER_ID:MSVC>:/W4>
)
