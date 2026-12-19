# Debian package via CPack: one `qorejs` package holding the interpreter and
# every plugin. Configure with CMAKE_INSTALL_PREFIX=/usr, build, run `cpack`.
#
# The dependency lists are written by hand, not by dpkg-shlibdeps: it would turn
# every plugin's Qt module into a hard Depends. As Recommends, a plain
# `apt install` brings them all, while --no-install-recommends keeps a Core+Qml
# install where require('qore:<name>') throws, naming the missing library.
# packaging/check-deb.sh fails when a linked library is in neither list.
set(QOREJS_PACKAGE_CONTACT "Denis Berger <denis-berger@users.noreply.github.com>"
    CACHE STRING "Maintainer field of the Debian package")

set(CPACK_GENERATOR DEB)
set(CPACK_PACKAGE_NAME qorejs)
set(CPACK_PACKAGE_CONTACT "${QOREJS_PACKAGE_CONTACT}")
set(CPACK_PACKAGING_INSTALL_PREFIX /usr)
set(CPACK_STRIP_FILES ON)
set(CPACK_INSTALL_DEFAULT_DIRECTORY_PERMISSIONS
    OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE)

set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)
set(CPACK_DEBIAN_PACKAGE_SECTION interpreters)
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "${PROJECT_DESCRIPTION}")
set(CPACK_DEBIAN_PACKAGE_DESCRIPTION
"Runs .js, .mjs and .qml scripts with Qt's own API (QFile, QProcess, signals)
as the scripting API. Includes a REPL, the Tui terminal-UI and Wui web-UI
modules, and plugins for networking, SQL, D-Bus, serial ports, HTTP servers,
Bluetooth LE and J-Link RTT.")

# 6.8 = the Qt of Debian 13, which the released packages are built against.
set(CPACK_DEBIAN_PACKAGE_DEPENDS
    "libc6, libgcc-s1, libstdc++6, libqt6core6t64 (>= ${Qt6_VERSION_MAJOR}.${Qt6_VERSION_MINOR}), libqt6qml6 (>= ${Qt6_VERSION_MAJOR}.${Qt6_VERSION_MINOR}), qml6-module-qtqml")
set(CPACK_DEBIAN_PACKAGE_RECOMMENDS
    "libqt6network6, libqt6dbus6, libqt6sql6, libqt6sql6-sqlite, libqt6serialport6, libqt6httpserver6, libqt6websockets6, libqt6bluetooth6")
set(CPACK_DEBIAN_PACKAGE_SUGGESTS "bluez, openssl")

# CPack asks the build machine's dpkg, which is wrong for a cross build.
if(CMAKE_CROSSCOMPILING AND QOREJS_DEB_ARCH)
    set(CPACK_DEBIAN_PACKAGE_ARCHITECTURE "${QOREJS_DEB_ARCH}")
endif()

set(_pkg_src "${PROJECT_SOURCE_DIR}/packaging/debian")
set(_pkg_bin "${PROJECT_BINARY_DIR}/packaging")
set(CPACK_DEBIAN_PACKAGE_CONTROL_EXTRA "${_pkg_src}/triggers")
set(CPACK_DEBIAN_PACKAGE_CONTROL_STRICT_PERMISSION ON)

install(FILES "${_pkg_src}/copyright" DESTINATION "${CMAKE_INSTALL_DOCDIR}")

# Debian requires a changelog; the real one is the GitHub release notes.
find_program(QOREJS_GZIP gzip)
if(QOREJS_GZIP)
    string(TIMESTAMP _pkg_date "%a, %d %b %Y %H:%M:%S +0000" UTC)
    configure_file("${_pkg_src}/changelog.in" "${_pkg_bin}/changelog" @ONLY)
    execute_process(COMMAND "${QOREJS_GZIP}" -9 -n -k -f "${_pkg_bin}/changelog")
    install(FILES "${_pkg_bin}/changelog.gz" DESTINATION "${CMAKE_INSTALL_DOCDIR}")
endif()

include(CPack)
