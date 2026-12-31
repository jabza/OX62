################################################################################
#
# wsjt-codec: one program out of WSJT-X, built by a CMakeLists.txt of our own.
#
################################################################################

WSJT_CODEC_VERSION = 70cbf732fa41e1fbe00746afaf083b750ef8fd7c
WSJT_CODEC_SITE = $(call github,WSJTX,wsjtx,$(WSJT_CODEC_VERSION))
WSJT_CODEC_LICENSE = GPL-3.0
WSJT_CODEC_LICENSE_FILES = COPYING
WSJT_CODEC_DEPENDENCIES = boost fftw-single

define WSJT_CODEC_OUR_OWN_BUILD
	cp $(WSJT_CODEC_PKGDIR)/CMakeLists.txt $(WSJT_CODEC_PKGDIR)/f77fftw.c $(@D)/
endef
WSJT_CODEC_POST_PATCH_HOOKS += WSJT_CODEC_OUR_OWN_BUILD

$(eval $(cmake-package))
