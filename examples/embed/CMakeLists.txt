# qorejs inside of other programs, by the library qore-runtime (docs/qorejs/11-embedding.md).
# The last two need a Qt module that qorejs does not, and are left out without it.
add_executable(qore-embed-demo shared-tracker.cpp)
set_target_properties(qore-embed-demo PROPERTIES
    AUTOMOC ON
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
target_link_libraries(qore-embed-demo PRIVATE qore-runtime)
target_compile_options(qore-embed-demo PRIVATE -Wall -Wextra -Wpedantic)

# Not an example: what tests/test-shared-tracker.sh checks of the same interface.
add_executable(qore-embed-check "${CMAKE_SOURCE_DIR}/tests/embed-check.cpp")
set_target_properties(qore-embed-check PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
target_link_libraries(qore-embed-check PRIVATE qore-runtime)
target_compile_options(qore-embed-check PRIVATE -Wall -Wextra -Wpedantic)

find_package(Qt6 COMPONENTS Network QUIET)
if(Qt6Network_FOUND)
    add_executable(qore-console-server console-server.cpp)
    set_target_properties(qore-console-server PROPERTIES
        AUTOMOC ON
        RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
    target_link_libraries(qore-console-server PRIVATE qore-runtime Qt6::Network)
    target_compile_options(qore-console-server PRIVATE -Wall -Wextra -Wpedantic)
else()
    message(STATUS "qorejs: Qt6 Network not found — skipping qore-console-server example")
endif()

find_package(Qt6 COMPONENTS Widgets QUIET)
if(Qt6Widgets_FOUND)
    add_executable(qore-embed-gui repl-window.cpp)
    set_target_properties(qore-embed-gui PROPERTIES
        AUTOMOC ON
        RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
    target_link_libraries(qore-embed-gui PRIVATE qore-runtime Qt6::Widgets)
    target_compile_options(qore-embed-gui PRIVATE -Wall -Wextra -Wpedantic)
else()
    message(STATUS "qorejs: Qt6 Widgets not found — skipping qore-embed-gui example")
endif()
