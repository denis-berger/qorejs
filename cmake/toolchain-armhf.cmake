# Cross-compile for Debian armhf (ARMv7 hard-float: Raspberry Pi 2 and newer,
# 32-bit OS) on an amd64 Debian with the :armhf Qt -dev packages installed.
#   cmake -B build-armhf -DCMAKE_TOOLCHAIN_FILE=cmake/toolchain-armhf.cmake \
#         -DCMAKE_INSTALL_PREFIX=/usr
# Raspbian's "armhf" is ARMv6; this output does not run on a Pi 1 / Zero (W).
set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR armv7l)

set(CMAKE_C_COMPILER   arm-linux-gnueabihf-gcc)
set(CMAKE_CXX_COMPILER arm-linux-gnueabihf-g++)
set(CMAKE_STRIP        /usr/bin/arm-linux-gnueabihf-strip CACHE FILEPATH "")
set(CMAKE_LIBRARY_ARCHITECTURE arm-linux-gnueabihf)

# GNUInstallDirs picks the multiarch dir only for native builds.
set(CMAKE_INSTALL_LIBDIR lib/arm-linux-gnueabihf CACHE STRING "")

# moc, qmltyperegistrar, ... run on the build machine.
set(QT_HOST_PATH /usr CACHE PATH "")
set(QT_HOST_PATH_CMAKE_DIR /usr/lib/x86_64-linux-gnu/cmake CACHE PATH "")

set(QOREJS_DEB_ARCH armhf)
