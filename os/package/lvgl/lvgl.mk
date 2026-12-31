################################################################################
#
# lvgl: only the source, which the ox62 package builds into Display.
#
################################################################################

LVGL_VERSION = 9.6.1
LVGL_SITE = $(call github,lvgl,lvgl,v$(LVGL_VERSION))
LVGL_LICENSE = MIT
LVGL_LICENSE_FILES = LICENCE.txt
LVGL_INSTALL_TARGET = NO

$(eval $(generic-package))
