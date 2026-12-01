cmake_minimum_required(VERSION 3.20)
project(microjit VERSION 1.0.0 LANGUAGES CXX)

option(MICROJIT_BUILD_EXAMPLES "Build the examples" ON)
option(MICROJIT_BUILD_TESTS "Build the test suite" ON)

add_library(microjit src/x64.cpp)
add_library(microjit::microjit ALIAS microjit)
target_include_directories(microjit PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
)
target_compile_features(microjit PUBLIC cxx_std_20)

if(MSVC)
  target_compile_options(microjit PRIVATE /W4 /permissive-)
else()
  target_compile_options(microjit PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(MICROJIT_BUILD_EXAMPLES)
  add_executable(bfjit examples/bfjit.cpp examples/bfjit_main.cpp)
  target_link_libraries(bfjit PRIVATE microjit)
  target_include_directories(bfjit PRIVATE examples)
  if(MSVC)
    target_compile_options(bfjit PRIVATE /W4 /permissive-)
  else()
    target_compile_options(bfjit PRIVATE -Wall -Wextra -Wpedantic)
  endif()
endif()

if(MICROJIT_BUILD_TESTS)
  enable_testing()
  add_executable(microjit-tests
    tests/test_main.cpp
    tests/test_golden.cpp
    tests/test_exec.cpp
    tests/test_bf.cpp
    examples/bfjit.cpp
  )
  target_link_libraries(microjit-tests PRIVATE microjit)
  target_include_directories(microjit-tests PRIVATE examples)
  if(MSVC)
    target_compile_options(microjit-tests PRIVATE /W4 /permissive-)
    target_compile_definitions(microjit-tests PRIVATE _CRT_SECURE_NO_WARNINGS)
  else()
    target_compile_options(microjit-tests PRIVATE -Wall -Wextra -Wpedantic)
  endif()
  add_test(NAME microjit-tests COMMAND microjit-tests)

  if(MICROJIT_BUILD_EXAMPLES AND
     (CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64|amd64"))
    add_test(NAME bfjit-hello
      COMMAND bfjit ${CMAKE_CURRENT_SOURCE_DIR}/examples/hello.bf)
    set_tests_properties(bfjit-hello PROPERTIES
      PASS_REGULAR_EXPRESSION "Hello World!")
  endif()
endif()

install(TARGETS microjit
  RUNTIME DESTINATION bin
  ARCHIVE DESTINATION lib
  LIBRARY DESTINATION lib
)
install(DIRECTORY include/ DESTINATION include)
install(FILES LICENSE DESTINATION share/doc/microjit)