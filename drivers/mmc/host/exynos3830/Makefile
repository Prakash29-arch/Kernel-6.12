# SPDX-License-Identifier: GPL-2.0
obj-$(CONFIG_MMC_DW_EXYNOS3830)	+= dw_mmc-exynos3830.o
dw_mmc-exynos3830-y		:= dw_mmc.o dw_mmc-pltfm.o dw_mmc-exynos.o cqhci-core.o
dw_mmc-exynos3830-$(CONFIG_MMC_DW_EXYNOS_FMP) += dw_mmc-exynos-fmp.o
dw_mmc-exynos3830-$(CONFIG_SEC_MMC_FEATURE) += mmc-sec-feature.o mmc-sec-sysfs.o
dw_mmc-exynos3830-$(CONFIG_MMC_SRPMB) += dw_mmc-srpmb.o
