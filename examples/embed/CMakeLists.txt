# ----------------------------------------------------------------------------
# C++ embedding examples. These demonstrate hosting the qorejs runtime inside a
# plain QCoreApplication via the reusable qore-runtime lib (installRuntimeOn).
# ----------------------------------------------------------------------------
# Console demo (QCoreApplication): multiple engines, one shared tracker.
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

# TCP console demo (QCoreApplication): embed the runtime behind a QTcpServer
# REPL — the C++ analog of examples/telnet-repl.js. Opt-in: Qt6 Network is NOT
# a qorejs dependency, so probe and skip if absent (like the Widgets GUI demo).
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

# GUI demo (QApplication + QWidgets): a JS REPL window embedding the runtime.
# Opt-in only — Qt Widgets is NOT a qorejs dependency, so we probe for it and
# skip the example (rather than fail the build) when it's absent. The qorejs
# binary and qore-runtime lib never link Widgets; only this example does.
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
