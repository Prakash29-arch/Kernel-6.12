# SPDX-License-Identifier: GPL-2.0
#
# The bootloader passes nfc_sec.* parameters, so the module must have this name.
# Built in, the files stay apart and take the name from pn547.c.
#
samsung-nfc-$(CONFIG_SEC_NFC)			+= sec_nfc.o
samsung-nfc-$(CONFIG_SEC_MX_NFC)		+= sec_nfc.o
samsung-nfc-$(CONFIG_ESE_P3_LSI)		+= ese_p3.o
samsung-nfc-$(CONFIG_NFC_PN547)			+= pn547.o
samsung-nfc-$(CONFIG_NFC_FEATURE_SN100U)	+= cold_reset.o
samsung-nfc-$(CONFIG_SEC_NFC_LOGGER)		+= ../nfc_logger/nfc_logger.o

ifeq ($(CONFIG_SAMSUNG_NFC),m)
obj-m		+= nfc_sec.o
nfc_sec-y	:= $(samsung-nfc-y) $(samsung-nfc-m)
else
obj-y		+= $(samsung-nfc-y)
endif

ccflags-$(CONFIG_NFC_DEBUG) := -DDEBUG
