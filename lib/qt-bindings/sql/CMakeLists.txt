# Qore.Sql: QSqlDatabase and QSqlQuery. A plugin like all in this folder, see ../CLAUDE.md.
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

qore_install_qml_module(qore-sql-module Qore/Sql)
