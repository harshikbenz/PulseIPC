cmake_minimum_required(VERSION 3.20)
project(PulseIPC LANGUAGES CXX)

add_executable(pulse_demo apps/pulse_demo.cpp)
target_compile_features(pulse_demo PRIVATE cxx_std_20)
set_target_properties(pulse_demo PROPERTIES CXX_EXTENSIONS OFF)
target_compile_options(pulse_demo PRIVATE -Wall -Wextra -Wpedantic)

include(CTest)
if(BUILD_TESTING)
    add_test(NAME smoke
        COMMAND sh "${CMAKE_CURRENT_SOURCE_DIR}/tests/smoke.sh" "$<TARGET_FILE:pulse_demo>")
    set_tests_properties(smoke PROPERTIES TIMEOUT 30)
endif()
