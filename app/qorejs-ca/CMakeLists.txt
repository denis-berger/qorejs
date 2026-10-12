# qorejs-ca — private-CA helper script (#!/usr/bin/env qorejs). Copied next to
# the qorejs binary in the build tree and installed beside it.
configure_file(qorejs-ca ${CMAKE_BINARY_DIR}/qorejs-ca COPYONLY)
install(PROGRAMS qorejs-ca DESTINATION bin)
