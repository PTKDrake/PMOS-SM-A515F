// SPDX-License-Identifier: GPL-2.0-only
/*
 * UFS PHY driver data for the Samsung Exynos9610/9611 SoCs
 *
 * Values from Samsung's ufs-cal-9610.c, whose PMA register addresses are
 * byte offsets with a 0x140 byte lane stride. Same tables as the Linux
 * driver (drivers/phy/samsung/phy-exynos9610-ufs.c).
 */

#include <linux/delay.h>
#include <linux/io.h>
#include <dm/device_compat.h>

#include "phy-samsung-ufs.h"

#define EXYNOS9610_EMBEDDED_COMBO_PHY_CTRL	0x724

/* PMA registers are 32-bit wide: offsets below are in units of registers */
#define EXYNOS9610_TRSV_LANE_OFFSET		0x50	/* 0x140 bytes */
#define E9610_COMN(o, v)	PHY_COMN_REG_CFG((o) >> 2, v, PWR_MODE_ANY)
#define E9610_TRSV(o, v)	\
	PHY_TRSV_REG_CFG_OFFSET((o) >> 2, v, PWR_MODE_ANY, EXYNOS9610_TRSV_LANE_OFFSET)

#define EXYNOS9610_TRSV_CDR_AFC		0x1fc
#define EXYNOS9610_TRSV_CDR_AFC_DONE	BIT(6)

static const struct samsung_ufs_phy_cfg exynos9610_pre_init_cfg[] = {
	E9610_COMN(0x08c, 0x80),
	E9610_COMN(0x074, 0x10),
	E9610_TRSV(0x110, 0xb5),
	E9610_TRSV(0x134, 0x43),
	E9610_TRSV(0x16c, 0x20),
	E9610_TRSV(0x178, 0xc0),
	E9610_TRSV(0x1b0, 0x94),
	E9610_TRSV(0x0e0, 0x12),
	E9610_TRSV(0x164, 0x58),
	E9610_COMN(0x08c, 0xc0),
	E9610_COMN(0x08c, 0x00),
	END_UFS_PHY_CFG
};

/* HS series B, gear 3: the only fast mode the board runs in */
static const struct samsung_ufs_phy_cfg exynos9610_pre_pwr_hs_cfg[] = {
	E9610_TRSV(0x0c8, 0xbc),
	E9610_TRSV(0x0f0, 0x7f),
	E9610_TRSV(0x120, 0xc0),
	E9610_TRSV(0x128, 0x00),
	E9610_TRSV(0x12c, 0x00),
	E9610_TRSV(0x134, 0x63),
	END_UFS_PHY_CFG
};

static const struct samsung_ufs_phy_cfg exynos9610_post_pwr_hs_cfg[] = {
	END_UFS_PHY_CFG
};

static const struct samsung_ufs_phy_cfg *exynos9610_ufs_phy_cfgs[CFG_TAG_MAX] = {
	[CFG_PRE_INIT]		= exynos9610_pre_init_cfg,
	[CFG_PRE_PWR_HS]	= exynos9610_pre_pwr_hs_cfg,
	[CFG_POST_PWR_HS]	= exynos9610_post_pwr_hs_cfg,
};

static const char * const exynos9610_ufs_phy_clks[] = {
	"ref_clk",
};

/* Samsung CAL: 200 us settle after the PMA init sequence */
static int exynos9610_ufs_phy_wait_for_cal(struct phy *phy, u8 lane)
{
	udelay(300);
	return 0;
}

/* A missed lock is reported, not fatal, as in Linux */
static int exynos9610_ufs_phy_wait_for_cdr(struct phy *phy, u8 lane)
{
	struct samsung_ufs_phy *ufs_phy = get_samsung_ufs_phy(phy);
	int i;

	for (i = 0; i < 10000; i++) {
		if (readl(ufs_phy->reg_pma + EXYNOS9610_TRSV_CDR_AFC) &
		    EXYNOS9610_TRSV_CDR_AFC_DONE)
			return 0;
		udelay(10);
	}

	dev_err(ufs_phy->dev, "failed to get CDR AFC lock\n");
	return -ETIMEDOUT;
}

const struct samsung_ufs_phy_drvdata exynos9610_ufs_phy = {
	.cfgs = exynos9610_ufs_phy_cfgs,
	.isol = {
		.offset = EXYNOS9610_EMBEDDED_COMBO_PHY_CTRL,
		.mask = BIT(0),
		.en = BIT(0),
	},
	.clk_list = exynos9610_ufs_phy_clks,
	.num_clks = ARRAY_SIZE(exynos9610_ufs_phy_clks),
	.wait_for_cal = exynos9610_ufs_phy_wait_for_cal,
	.wait_for_cdr = exynos9610_ufs_phy_wait_for_cdr,
};
