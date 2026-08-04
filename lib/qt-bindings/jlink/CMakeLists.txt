# ----------------------------------------------------------------------------
# Qore.JLink — SEGGER RTT terminal binding plugin (plans/done/rtt-terminal.md).
# One `.so`, two doors:
#   - QML door: declarative QML_NAMED_ELEMENT types (RttSession) the QML engine
#     dlopens on `import Qore.JLink` — works in any host (qoreml, qml), like Tui.
#   - JS door: `qorejs_register_module` entrypoint the qorejs require loader
#     resolves for `require('qore:jlink')`.
#
# NOTE the link line: there is NO build-time dependency on SEGGER's
# `libjlinkarm.so` (plan §D3). It is proprietary, user-installed, and lives in a
# versioned directory (/opt/SEGGER/JLink_V924a/), so `find_library` would bake a
# build-machine path into this `.so` — fatal for a Buildroot image and for any
# user on a different J-Link version. It is located and dlopen'd at RUNTIME via
# QLibrary (jlink-api.cpp). Qt6::Network is here only for the TCP/openocd
# transport. Consequently this plugin ALWAYS builds, on a machine that has never
# seen SEGGER software, and QOREJS_BUILD_JLINK defaults ON — absence of the
# library is a runtime fact, never a build failure.
# ----------------------------------------------------------------------------
file(GLOB QORE_JLINK_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/*.h")

qt_add_library(qore-jlink-module SHARED)
qt_add_qml_module(qore-jlink-module
    URI Qore.JLink
    VERSION 1.0
    PLUGIN_TARGET qore-jlink-module
    OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/qml/Qore/JLink
    SOURCES ${QORE_JLINK_SOURCES}
)
target_link_libraries(qore-jlink-module PRIVATE
    qore-core Qt6::Core Qt6::Qml Qt6::Network)
target_compile_options(qore-jlink-module PRIVATE -Wall -Wextra -Wpedantic)

install(DIRECTORY "${CMAKE_BINARY_DIR}/qml/Qore/JLink/"
        DESTINATION "${QML_INSTALL_DIR}/Qore/JLink"
        PATTERN "*.qrc" EXCLUDE)
