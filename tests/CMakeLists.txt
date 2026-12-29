set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS Test)

add_executable(test_trigger test_trigger.cpp)
target_include_directories(test_trigger PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../src")
target_compile_features(test_trigger PRIVATE cxx_std_20)
target_link_libraries(test_trigger PRIVATE Qt6::Test)

enable_testing()
add_test(NAME test_trigger COMMAND test_trigger)
