# Unit tests: a single executable whose tests register themselves (see TestFramework.h).
#   ctest --output-on-failure        run everything
#   ./vayu_tests Wav                 run only the tests whose name contains "Wav"
file(GLOB VAYU_TEST_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp)

add_executable(vayu_tests ${VAYU_TEST_SOURCES})
target_link_libraries(vayu_tests PRIVATE vayu::engine)
target_include_directories(vayu_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
vayu_set_warnings(vayu_tests)

add_test(NAME vayu_tests COMMAND vayu_tests)
