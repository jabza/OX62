include $(sort $(wildcard $(BR2_EXTERNAL_OX62_PATH)/package/*/*.mk))

# Buildroot offers firmware by chip family. The X6200 has one Wi-Fi and Bluetooth chip, so only its three files go in, beside
# those for network adapters (rtl_nic). The third has the name of a sister chip: Buildroot adds rtl8723d_config.bin as a link
# to it, and Bluetooth doesn't start without that one.
LINUX_FIRMWARE_FILES := rtw88/rtw8723d_fw.bin rtl_bt/rtl8723d_fw.bin rtl_bt/rtl8821c_config.bin \
	$(filter rtl_nic/%,$(LINUX_FIRMWARE_FILES))

# Linux and U-Boot drop an option without a word when something it needs is off. So look whether everything we ask for is
# there, and nothing we turn off.
define OX62_AS_ASKED_FOR
	wrong=$$(grep '^CONFIG_' $($(PKG)_KCONFIG_FILE) | grep -vxF -f $(@D)/.config; \
		sed -n 's/^# \(CONFIG_[A-Z0-9_]*\) is not set$$/^\1=/p' $($(PKG)_KCONFIG_FILE) | grep -f - $(@D)/.config); \
	[ -z "$$wrong" ] || { echo "Not as asked for in $($(PKG)_KCONFIG_FILE):"; echo "$$wrong"; exit 1; }
endef
LINUX_POST_CONFIGURE_HOOKS += OX62_AS_ASKED_FOR
UBOOT_POST_CONFIGURE_HOOKS += OX62_AS_ASKED_FOR
