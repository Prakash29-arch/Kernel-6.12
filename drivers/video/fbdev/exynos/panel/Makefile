#
# Copyright (c) 2013 Samsung Electronics Co., Ltd.
#		http://www.samsung.com
#
# Licensed under GPLv2
#

obj-$(CONFIG_EXYNOS_DPU30) += mcd-panel.o

mcd-panel-y += mcd_panel_register.o
mcd-panel-$(CONFIG_EXYNOS_MIPI_DSIM) += timenval.o panel.o panel_bl.o dimming.o panel_drv.o panel_irc.o decon_board.o decon_notify.o decon_void_regulator.o decon_assist.o
mcd-panel-$(CONFIG_EXYNOS_DECON_LCD_SYSFS) += sysfs.o
mcd-panel-$(CONFIG_PANEL_NOTIFY) += panel_notify.o
mcd-panel-$(CONFIG_SUPPORT_I2C) += panel_i2c.o


mcd-panel-$(CONFIG_EXYNOS_DECON_LCD_HX83112F_BOE_A13) += hx83112f_boe_a13/hx83112f_boe.o
mcd-panel-$(CONFIG_EXYNOS_DECON_LCD_NT36672C_CSOT_A13) += nt36672c_csot/nt36672c_csot.o
mcd-panel-$(CONFIG_EXYNOS_DECON_LCD_NT36672C_TIANMA_A13) += nt36672c_tianma/nt36672c_tianma.o
mcd-panel-$(CONFIG_EXYNOS_DECON_LCD_TD4375_BOE_A13) += td4375_boe/td4375_boe.o
