################################################################################
#
# yoga
#
################################################################################

YOGA_VERSION = 3.2.1
YOGA_SITE = $(call github,facebook,yoga,v$(YOGA_VERSION))
YOGA_LICENSE = MIT
YOGA_LICENSE_FILES = LICENSE
YOGA_INSTALL_STAGING = YES
# A static library: nothing of it is needed at run time.
YOGA_INSTALL_TARGET = NO

$(eval $(cmake-package))
