# ----------------------------------------------------------------------------
# qt-bindings-base — Core+Qml-only helpers shared by the in-binary bindings
# (qt-bindings, linked into the qorejs host) AND every dlopen'd Qore.* binding
# plugin (qore-serial, qore-network, ...). Keeping these here lets a plugin
# reuse the enum-mirror base (JsIoDevice) and the enum-copy helper without
# dragging in the monolithic qt-bindings (which links Network/Sql/DBus).
#
# Links only Qt6::Core + Qt6::Qml — no optional Qt modules, so it stays
# loadable in any host.
# ----------------------------------------------------------------------------
file(GLOB QT_BINDINGS_BASE_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/*.h")

add_library(qt-bindings-base STATIC ${QT_BINDINGS_BASE_SOURCES})
target_include_directories(qt-bindings-base PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(qt-bindings-base PUBLIC Qt6::Core Qt6::Qml)
# Built into plugin .so files, so the static objects must be -fPIC.
set_target_properties(qt-bindings-base PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_compile_options(qt-bindings-base PRIVATE -Wall -Wextra -Wpedantic)
