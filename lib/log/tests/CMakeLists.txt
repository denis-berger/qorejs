# ----------------------------------------------------------------------------
# QoreLog native tests (QtTest, run by ctest). The qorejs-driven tests under
# tests/ (test-log.sh, test-lognet*.js, ...) stay as integration coverage.
# The QML test drives the Log / Log.Net modules through a bare QQmlEngine —
# no QtQuick, no qmltestrunner.
# ----------------------------------------------------------------------------
find_package(Qt6 6.5 REQUIRED COMPONENTS Test)

function(qorelog_add_test name)
    qt_add_executable(${name} ${name}.cpp)
    target_link_libraries(${name} PRIVATE Qt6::Test ${ARGN})
    target_compile_options(${name} PRIVATE -Wall -Wextra -Wpedantic)
    add_test(NAME ${name} COMMAND ${name})
    # Offscreen, no stray QT_LOGGING_RULES / message pattern from the caller's env.
    set_tests_properties(${name} PROPERTIES
        ENVIRONMENT "QT_LOGGING_RULES=;QT_MESSAGE_PATTERN=")
endfunction()

qorelog_add_test(tst_logfilter QoreLog::Core)
qorelog_add_test(tst_logcore   QoreLog::Core)

if(QORELOG_BUILD_NET)
    qorelog_add_test(tst_networkbackend QoreLog::Net Qt6::Network)
endif()

if(QORELOG_BUILD_QML)
    qorelog_add_test(tst_logqml QoreLog::Core Qt6::Qml)
    # The build-tree import dir holding Log/ (and Log/Net/).
    target_compile_definitions(tst_logqml PRIVATE
        QORELOG_QML_DIR="${CMAKE_BINARY_DIR}/qml")
    add_dependencies(tst_logqml log-module)
    if(QORELOG_BUILD_NET)
        target_link_libraries(tst_logqml PRIVATE QoreLog::Net)
        target_compile_definitions(tst_logqml PRIVATE QORELOG_HAVE_NET)
        add_dependencies(tst_logqml log-net-module)
    endif()
endif()
