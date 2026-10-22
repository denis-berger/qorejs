# QoreLog (see README.md). Builds in-tree via add_subdirectory or standalone.
#   core/     libqorelog.so      QoreLog::Core
#   qml/      `import Log`
#   net/      libqorelog-net.so  QoreLog::Net
#   qml-net/  `import Log.Net`
cmake_minimum_required(VERSION 3.21)

# The qorejs version; standalone reads it from the enclosing project.
if(PROJECT_VERSION)
    set(_qorelog_version "${PROJECT_VERSION}")
else()
    set(_qorelog_version "0.0.0")
    set(_qorejs_lists "${CMAKE_CURRENT_SOURCE_DIR}/../../CMakeLists.txt")
    if(EXISTS "${_qorejs_lists}")
        file(READ "${_qorejs_lists}" _txt)
        if(_txt MATCHES "project\\(qorejs[^)]*VERSION[ \t\r\n]+([0-9]+\\.[0-9]+\\.[0-9]+)")
            set(_qorelog_version "${CMAKE_MATCH_1}")
        endif()
    endif()
endif()
project(QoreLog VERSION ${_qorelog_version} LANGUAGES CXX)

option(QORELOG_BUILD_QML "Build the Log / Log.Net QML modules (Qt6::Qml)" ON)
option(QORELOG_BUILD_NET "Build the network log sink (QoreLog::Net + Log.Net; Qt6::Network)" ON)
option(QORELOG_BUILD_TESTS "Build the QoreLog QtTest suite" ${PROJECT_IS_TOP_LEVEL})
if(EMSCRIPTEN)
    set(QORELOG_BUILD_NET OFF)
    set(QORELOG_BUILD_TESTS OFF)
endif()

if(PROJECT_IS_TOP_LEVEL)
    set(CMAKE_CXX_STANDARD 20)
    set(CMAKE_CXX_STANDARD_REQUIRED ON)
    set(CMAKE_CXX_EXTENSIONS OFF)
    set(_qt_components Core)
    if(QORELOG_BUILD_QML)
        list(APPEND _qt_components Qml)
    endif()
    if(QORELOG_BUILD_NET)
        list(APPEND _qt_components Network)
    endif()
    find_package(Qt6 6.5 REQUIRED COMPONENTS ${_qt_components})
    qt_standard_project_setup()
    set(QML_INSTALL_DIR "${CMAKE_INSTALL_LIBDIR}/qt6/qml" CACHE PATH
        "QML import dir for the Log / Log.Net modules, relative to the prefix")
endif()
include(GNUInstallDirs)
include(CMakePackageConfigHelpers)
set(QORELOG_CMAKE_DIR "${CMAKE_INSTALL_LIBDIR}/cmake/QoreLog")

# $ORIGIN-relative RUNPATH: the plugin finds libqorelog.so at any prefix.
function(qorelog_install_qml_plugin target builddir reldir)
    set(dest "${QML_INSTALL_DIR}/${reldir}")
    file(RELATIVE_PATH rel "/${dest}" "/${CMAKE_INSTALL_LIBDIR}")
    set_target_properties(${target} PROPERTIES INSTALL_RPATH "$ORIGIN/${rel};${CMAKE_INSTALL_RPATH}")
    install(TARGETS ${target} LIBRARY DESTINATION "${dest}")
    install(DIRECTORY "${builddir}/"
            DESTINATION "${dest}"
            PATTERN "*.qrc" EXCLUDE
            PATTERN "*.so" EXCLUDE)
endfunction()

add_subdirectory(core)
if(QORELOG_BUILD_QML)
    add_subdirectory(qml)
endif()
if(QORELOG_BUILD_NET)
    add_subdirectory(net)
    if(QORELOG_BUILD_QML)
        add_subdirectory(qml-net)
    endif()
endif()

if(QORELOG_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

# find_package(QoreLog [COMPONENTS Net])
if(NOT EMSCRIPTEN)
    install(EXPORT QoreLogTargets
            NAMESPACE QoreLog::
            DESTINATION "${QORELOG_CMAKE_DIR}")
    configure_package_config_file(
        "${CMAKE_CURRENT_SOURCE_DIR}/cmake/QoreLogConfig.cmake.in"
        "${CMAKE_CURRENT_BINARY_DIR}/QoreLogConfig.cmake"
        INSTALL_DESTINATION "${QORELOG_CMAKE_DIR}")
    write_basic_package_version_file(
        "${CMAKE_CURRENT_BINARY_DIR}/QoreLogConfigVersion.cmake"
        VERSION "${PROJECT_VERSION}"
        COMPATIBILITY SameMinorVersion)
    install(FILES
            "${CMAKE_CURRENT_BINARY_DIR}/QoreLogConfig.cmake"
            "${CMAKE_CURRENT_BINARY_DIR}/QoreLogConfigVersion.cmake"
            DESTINATION "${QORELOG_CMAKE_DIR}")
endif()
