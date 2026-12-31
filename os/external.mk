include $(sort $(wildcard $(BR2_EXTERNAL_OX62_PATH)/package/*/*.mk))

# Buildroot offers firmware by chip family. The X6200 has one chip, so only its three files go in. The third has the name
# of a sister chip: Buildroot adds rtl8723d_config.bin as a link to it, and Bluetooth doesn't start without that one.
LINUX_FIRMWARE_FILES = rtw88/rtw8723d_fw.bin rtl_bt/rtl8723d_fw.bin rtl_bt/rtl8821c_config.bin
