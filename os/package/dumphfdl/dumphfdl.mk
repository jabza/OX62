DUMPHFDL_VERSION = 1.7.0
DUMPHFDL_SITE = $(call github,szpajder,dumphfdl,v$(DUMPHFDL_VERSION))
DUMPHFDL_LICENSE = GPL-3.0+
DUMPHFDL_LICENSE_FILES = LICENSE
DUMPHFDL_DEPENDENCIES = host-pkgconf fftw-single libacars libconfig libglib2 liquid-dsp
# The check runs a program for the radio on this computer, which can't work. Buildroot's liquid-dsp is new enough.
DUMPHFDL_CONF_OPTS = -DLIQUIDDSP_VERSION_CHECK=ON -DSOAPYSDR=OFF -DETSY_STATSD=OFF -DSQLITE=OFF -DZMQ=OFF -DRDKAFKA=OFF

$(eval $(cmake-package))
