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
