################################################################################
#
# JS8Core: only the source, which the ox62 package builds into Digital modes.
#
################################################################################

JS8CORE_VERSION = f609849cbd3ae27e2e9b1223a6668e458556baa6
JS8CORE_SITE = $(call github,JS8Call-improved,JS8Core,$(JS8CORE_VERSION))
JS8CORE_LICENSE = MIT, BSD-3-Clause (PocketFFT, CRC++), MPL-2.0 (Eigen)
JS8CORE_LICENSE_FILES = LICENSE NOTICE
JS8CORE_INSTALL_TARGET = NO

$(eval $(generic-package))
