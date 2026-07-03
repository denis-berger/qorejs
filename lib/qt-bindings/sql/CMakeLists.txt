# ----------------------------------------------------------------------------
# Qore.Sql — host-portable SQL bindings plugin. One `.so`, two doors:
#   - QML door: declarative QML_NAMED_ELEMENT types (SqlDatabase; SqlQuery is
#     uncreatable in QML — built via new QSqlQuery(db) in JS) the QML engine
#     dlopens on `import Qore.Sql`.
#   - JS door: `qorejs_register_module` entrypoint the qorejs require loader
#     resolves for `require('qore:sql')`.
# Links libqore-core.so (the shared plugin contract: EventTracker + the helpers
# that were qt-bindings-base) + Qt6::Sql. The qorejs binary does NOT link this
# — it dlopens it via the QML import path.
# ----------------------------------------------------------------------------
file(GLOB QORE_SQL_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/*.h")

qt_add_library(qore-sql-module SHARED)
qt_add_qml_module(qore-sql-module
    URI Qore.Sql
    VERSION 1.0
    PLUGIN_TARGET qore-sql-module
    OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/qml/Qore/Sql
    SOURCES ${QORE_SQL_SOURCES}
)
target_link_libraries(qore-sql-module PRIVATE
    qore-core Qt6::Core Qt6::Qml Qt6::Sql)
target_compile_options(qore-sql-module PRIVATE -Wall -Wextra -Wpedantic)

install(DIRECTORY "${CMAKE_BINARY_DIR}/qml/Qore/Sql/"
        DESTINATION "${QML_INSTALL_DIR}/Qore/Sql"
        PATTERN "*.qrc" EXCLUDE)
