################################################################################
#
# libtsm: only the source, which the ox62 package builds into Display.
#
################################################################################

LIBTSM_VERSION = 4.8.1
LIBTSM_SITE = $(call github,kmscon,libtsm,v$(LIBTSM_VERSION))
LIBTSM_LICENSE = MIT
LIBTSM_LICENSE_FILES = COPYING
LIBTSM_INSTALL_TARGET = NO

$(eval $(generic-package))
