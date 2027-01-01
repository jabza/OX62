# The OX62 programs, built from this repository.

OX62_VERSION = local
OX62_SITE = $(realpath $(BR2_EXTERNAL_OX62_PATH)/..)
OX62_SITE_METHOD = local
OX62_LICENSE = GPL-3.0
OX62_LICENSE_FILES = LICENSE
OX62_OVERRIDE_SRCDIR_RSYNC_EXCLUSIONS = --exclude /os --exclude /docs --exclude '/build*'
OX62_DEPENDENCIES = boost fftw-single jpeg js8core json-for-modern-cpp libcurl libdrm libpng libtsm libxkbcommon liquid-dsp \
	lvgl mesa3d openssl pipewire sqlite systemd zlib
# The computer's own Python makes the station lists, because Buildroot's can't open databases.
OX62_CONF_OPTS = \
	-DJS8CORE_DIR=$(JS8CORE_DIR) \
	-DLIBTSM_DIR=$(LIBTSM_DIR) \
	-DLVGL_DIR=$(LVGL_DIR) \
	-DOX62_STATION_INPUTS=$(OX62_STATION_INPUTS) \
	-DOX62_TESTS=OFF \
	-DPython3_EXECUTABLE=/usr/bin/python3

# The users are listed once, in system/ox62.sysusers. Their numbers have to be in the image, because /etc is read-only,
# and this is the list Buildroot reads them from (BR2_ROOTFS_USERS_TABLES).
define OX62_LIST_USERS
	awk '$$1 == "u" && $$2 ~ /^ox62-/ { split($$3, id, ":"); print $$2, id[1], "ox62", id[2], "* - - - OX62" } \
		$$1 == "g" { print "- -", $$2, $$3, "* - - - OX62" }' \
		$(@D)/system/ox62.sysusers > $(BUILD_DIR)/ox62-users
endef
OX62_POST_INSTALL_TARGET_HOOKS += OX62_LIST_USERS

# How PipeWire and WirePlumber are set up on the radio.
define OX62_INSTALL_SOUND
	$(INSTALL) -D -m 644 $(@D)/system/pipewire/pipewire.conf $(TARGET_DIR)/etc/pipewire/pipewire.conf
	$(INSTALL) -D -m 644 $(@D)/system/pipewire/pipewire.conf.d/card.conf $(TARGET_DIR)/etc/pipewire/pipewire.conf.d/card.conf
	$(INSTALL) -D -m 644 $(@D)/system/pipewire/wireplumber.conf.d/ox62.conf $(TARGET_DIR)/etc/wireplumber/wireplumber.conf.d/ox62.conf
	$(INSTALL) -D -m 644 $(@D)/system/pipewire/sound-levels $(TARGET_DIR)/usr/share/ox62/sound-levels
endef
OX62_POST_INSTALL_TARGET_HOOKS += OX62_INSTALL_SOUND

# A program that hasn't been written yet gets a stand-in that only says it is alive, so that the system can be
# started and tested without it. CMake's own list says what it has installed, so as soon as it has a program's service file,
# the program is used. A release never has a stand-in. This can go when all of them exist.
define OX62_INSTALL_STAND_INS
	$(TARGET_CC) $(TARGET_CFLAGS) $(TARGET_LDFLAGS) $(OX62_PKGDIR)/stand-in.c -o $(@D)/stand-in -lsystemd
	for p in radio sound display digital morse scanner antenna online system web mcp usb; do \
		grep -q "/ox62-$$p[.]service$$" $(@D)/install_manifest.txt && continue; \
		echo "ox62-$$p isn't written yet, so a stand-in takes its place"; \
		[ -z "$$OX62_RELEASE" ] || exit 1; \
		$(INSTALL) -m 755 $(@D)/stand-in $(TARGET_DIR)/usr/bin/ox62-$$p || exit 1; \
		sed 's/NAME/'$$p'/; s/User=ox62-system/User=root/' $(OX62_PKGDIR)/stand-in.service \
			> $(TARGET_DIR)/usr/lib/systemd/system/ox62-$$p.service || exit 1; \
	done
endef
OX62_POST_INSTALL_TARGET_HOOKS += OX62_INSTALL_STAND_INS

# Buildroot turns this on for systemd, which also works without. The reason is in board/x6200/linux/x6200_defconfig.
define OX62_LINUX_CONFIG_FIXUPS
	$(call KCONFIG_DISABLE_OPT,CONFIG_USER_NS)
endef

$(eval $(cmake-package))
