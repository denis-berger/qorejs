################################################################################
#
# qorejs
#
################################################################################

QOREJS_VERSION = 0.11.0
QOREJS_SITE = $(BR2_EXTERNAL_QOREJS_PATH)
QOREJS_SITE_METHOD = local

QOREJS_LICENSE = MIT
QOREJS_LICENSE_FILES = LICENSE

QOREJS_DEPENDENCIES = qt6base qt6declarative

$(eval $(cmake-package))
