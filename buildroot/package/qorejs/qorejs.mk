################################################################################
#
# qorejs
#
################################################################################

QOREJS_VERSION = 0.15.2
# The external tree is the folder buildroot/ of the sources.
QOREJS_SITE = $(BR2_EXTERNAL_QOREJS_PATH)/..
QOREJS_SITE_METHOD = local
QOREJS_OVERRIDE_SRCDIR_RSYNC_EXCLUSIONS = --exclude /build --exclude "/build-*" --exclude /dist

# The sources are found with GLOB, which would take generated files for them.
QOREJS_SUPPORTS_IN_SOURCE_BUILD = NO

QOREJS_LICENSE = MIT
QOREJS_LICENSE_FILES = LICENSE

QOREJS_DEPENDENCIES = qt6base qt6declarative yoga

QOREJS_CONF_OPTS = \
	-DQT_HOST_PATH=$(HOST_DIR) \
	-DQOREJS_CCACHE=OFF \
	-DQOREJS_BUILD_EXAMPLES=OFF

# The Qore.* plugins. Each needs its Qt module only if it is built.
ifeq ($(BR2_PACKAGE_QOREJS_NETWORK),y)
QOREJS_CONF_OPTS += -DQOREJS_BUILD_NETWORK=ON
else
QOREJS_CONF_OPTS += -DQOREJS_BUILD_NETWORK=OFF
endif

ifeq ($(BR2_PACKAGE_QOREJS_SQL),y)
QOREJS_CONF_OPTS += -DQOREJS_BUILD_SQL=ON
else
QOREJS_CONF_OPTS += -DQOREJS_BUILD_SQL=OFF
endif

ifeq ($(BR2_PACKAGE_QOREJS_DBUS),y)
QOREJS_CONF_OPTS += -DQOREJS_BUILD_DBUS=ON
else
QOREJS_CONF_OPTS += -DQOREJS_BUILD_DBUS=OFF
endif

ifeq ($(BR2_PACKAGE_QOREJS_SERIAL),y)
QOREJS_CONF_OPTS += -DQOREJS_BUILD_SERIAL=ON
QOREJS_DEPENDENCIES += qt6serialport
else
QOREJS_CONF_OPTS += -DQOREJS_BUILD_SERIAL=OFF
endif

ifeq ($(BR2_PACKAGE_QOREJS_HTTPSERVER),y)
QOREJS_CONF_OPTS += -DQOREJS_BUILD_HTTPSERVER=ON
QOREJS_DEPENDENCIES += qt6httpserver
else
QOREJS_CONF_OPTS += -DQOREJS_BUILD_HTTPSERVER=OFF
endif

ifeq ($(BR2_PACKAGE_QOREJS_LOGNET),y)
QOREJS_CONF_OPTS += -DQOREJS_BUILD_LOGNET=ON
else
QOREJS_CONF_OPTS += -DQOREJS_BUILD_LOGNET=OFF
endif

# libjlinkarm.so is opened at run time, from what the user has installed.
ifeq ($(BR2_PACKAGE_QOREJS_JLINK),y)
QOREJS_CONF_OPTS += -DQOREJS_BUILD_JLINK=ON
else
QOREJS_CONF_OPTS += -DQOREJS_BUILD_JLINK=OFF
endif

ifeq ($(BR2_PACKAGE_QOREJS_BLUETOOTH),y)
QOREJS_CONF_OPTS += -DQOREJS_BUILD_BLUETOOTH=ON
QOREJS_DEPENDENCIES += qt6connectivity
else
QOREJS_CONF_OPTS += -DQOREJS_BUILD_BLUETOOTH=OFF
endif

$(eval $(cmake-package))
