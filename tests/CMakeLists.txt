add_executable(LooseLettersTests
    test_main.cpp
    test_utils.cpp
    test_editor.cpp
    test_physics.cpp
    test_file_io.cpp
    test_shell_terminal.cpp
    ${CMAKE_SOURCE_DIR}/src/utils.cpp
    ${CMAKE_SOURCE_DIR}/src/editor.cpp
    ${CMAKE_SOURCE_DIR}/src/physics.cpp
    ${CMAKE_SOURCE_DIR}/src/file_io.cpp
    ${CMAKE_SOURCE_DIR}/src/shell_terminal.cpp
)

target_include_directories(LooseLettersTests PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(LooseLettersTests PRIVATE raylib box2d)

# forkpty() lives in libutil on Linux.
if(UNIX AND NOT APPLE)
    target_link_libraries(LooseLettersTests PRIVATE util)
endif()

add_test(NAME LooseLettersTests COMMAND LooseLettersTests)
