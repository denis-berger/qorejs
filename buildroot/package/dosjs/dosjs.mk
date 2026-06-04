################################################################################
#
# dosjs
#
################################################################################

DOSJS_VERSION = 0.9.0
DOSJS_SITE = $(BR2_EXTERNAL_DOSJS_PATH)
DOSJS_SITE_METHOD = local

DOSJS_LICENSE = MIT
DOSJS_LICENSE_FILES = LICENSE

DOSJS_DEPENDENCIES = qt6base qt6declarative

$(eval $(cmake-package))
