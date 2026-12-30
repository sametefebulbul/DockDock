set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS Test)

add_executable(test_trigger test_trigger.cpp)
target_include_directories(test_trigger PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../src")
target_compile_features(test_trigger PRIVATE cxx_std_20)
target_link_libraries(test_trigger PRIVATE Qt6::Test)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND TARGET dockdock_search)
  add_executable(test_search test_search.cpp)
  target_compile_features(test_search PRIVATE cxx_std_20)
  target_link_libraries(test_search PRIVATE Qt6::Test dockdock_search)
endif()

enable_testing()
add_test(NAME test_trigger COMMAND test_trigger)
if(TARGET test_search)
  add_test(NAME test_search COMMAND test_search)
endif()
