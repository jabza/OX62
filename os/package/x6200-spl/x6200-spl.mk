# The first thing the X6200's processor runs from the card. It sets up the clocks, the power chip and the memory, and then
# loads the second stage, which is a new U-Boot.
#
# This one has to be old. Some X6200s stay dark with the first stage of a newer U-Boot, and nobody knows why yet. All of
# them start with Xiegu's, which is U-Boot 2017.11 without a change. So this builds that one from its source, and stops if
# a single byte is different. OpenX6X00 found this out and worked out how to build it (its issue 47): this is its recipe.
#
# Only this compiler gives those bytes, so it comes with it.
X6200_SPL_VERSION = 2017.11
X6200_SPL_SOURCE = u-boot-$(X6200_SPL_VERSION).tar.bz2
X6200_SPL_SITE = https://ftp.denx.de/pub/u-boot
X6200_SPL_COMPILER = armv7-eabihf--glibc--stable-2020.02-2
X6200_SPL_EXTRA_DOWNLOADS = \
	https://toolchains.bootlin.com/downloads/releases/toolchains/armv7-eabihf/tarballs/$(X6200_SPL_COMPILER).tar.bz2
X6200_SPL_LICENSE = GPL-2.0+
X6200_SPL_LICENSE_FILES = Licenses/gpl-2.0.txt
X6200_SPL_ADD_TOOLCHAIN_DEPENDENCY = NO
X6200_SPL_INSTALL_TARGET = NO
X6200_SPL_INSTALL_IMAGES = YES

define X6200_SPL_EXTRACT_COMPILER
	$(call suitable-extractor,$(X6200_SPL_EXTRA_DOWNLOADS)) $(X6200_SPL_DL_DIR)/$(X6200_SPL_COMPILER).tar.bz2 | \
		$(TAR) -C $(@D) $(TAR_OPTIONS) -
endef
X6200_SPL_POST_EXTRACT_HOOKS += X6200_SPL_EXTRACT_COMPILER

# Nothing of the caller's environment, which could change the bytes. The date is the one in Xiegu's.
# U-Boot 2017.11's own tools need two things on a computer of today: -fcommon, which was normal before 2020, and to be kept
# away from the computer's libfdt, in case that is installed. They bring their own.
X6200_SPL_MAKE = env -i PATH="$(BR_PATH)" LC_ALL=C TZ=UTC SOURCE_DATE_EPOCH=1758034441 \
	$(BR2_MAKE) -j$(PARALLEL_JOBS) -C $(@D) HOSTCC="gcc -fcommon -DLIBFDT_ENV_H" \
	CROSS_COMPILE=$(@D)/$(X6200_SPL_COMPILER)/bin/arm-buildroot-linux-gnueabihf-

# Only the name of the device tree ends up in this stage, so any one with this processor will do as its contents.
define X6200_SPL_CONFIGURE_CMDS
	cp $(X6200_SPL_PKGDIR)/x6200_2017.11_defconfig $(@D)/configs/
	cp $(@D)/arch/arm/dts/sun8i-r16-parrot.dts $(@D)/arch/arm/dts/sun8i-r16-x6200.dts
	$(X6200_SPL_MAKE) x6200_2017.11_defconfig
endef

define X6200_SPL_BUILD_CMDS
	$(X6200_SPL_MAKE) spl/sunxi-spl.bin
	echo "97343d7dd317cca5910d5c0f04283ea3b5bac1ab90ee1d39d4aa39e820e8bb68  $(@D)/spl/sunxi-spl.bin" | sha256sum -c
endef

define X6200_SPL_INSTALL_IMAGES_CMDS
	$(INSTALL) -D -m 0644 $(@D)/spl/sunxi-spl.bin $(BINARIES_DIR)/x6200-spl.bin
endef

$(eval $(generic-package))
