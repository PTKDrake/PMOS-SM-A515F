// SPDX-License-Identifier: GPL-2.0
/*
 * Samsung Galaxy A51 (SM-A515F). Framebuffer and DECON setup based on
 * board/samsung/board-a51.c from baoanh1123/uniloader-a51 at 69eec0ec086e,
 * Copyright (c) 2026, Antigravity; the watchdog follows board-gtactive3wifi.c.
 */
#include <board.h>
#include <util.h>
#include <drivers/framework.h>
#include <lib/simplefb.h>
#include <soc/exynos9610.h>
#include <stdint.h>

/*
 * Exynos 9610 PMU (stock DT system-controller@11860000). Registers as in
 * Samsung's s3c2410_wdt.c drv_data_exynos7 (bit 23 = watchdog_cl0) and
 * sec_reboot.c (INFORM3 = what S-Boot does after a reset).
 */
#define PMU_BASE		0x11860000
#define PMU_WDT_DISABLE		(PMU_BASE + 0x0408)
#define PMU_WDT_MASK_RESET	(PMU_BASE + 0x040c)
#define PMU_INFORM3		(PMU_BASE + 0x080c)
#define CL0_WDTRESET		(1U << 23)
#define SEC_RESET_DOWNLOAD	0x12345671

/* Stock DT watchdog_cl0@10050000 */
#define WDT_BASE		0x10050000
#define WTCON			(WDT_BASE + 0x00)
#define WTDAT			(WDT_BASE + 0x04)
#define WTCNT			(WDT_BASE + 0x08)
/* prescaler 255 + 1, divider 128, enable, reset: 26 MHz -> ~82 s for 0xffff */
#define WTCON_ARMED		((0xff << 8) | (3 << 3) | (1 << 5) | (1 << 0))

static inline uint32_t rd(unsigned long a) { return *(volatile uint32_t *)a; }
static inline void wr(unsigned long a, uint32_t v) { *(volatile uint32_t *)a = v; }

static int a51_init(void)
{
	/*
	 * The way back first: from here on any reset ends in Download mode,
	 * and the watchdog causes one if Linux does not get as far as taking
	 * it over. An orderly restart from Linux writes "normal" instead.
	 */
	wr(PMU_INFORM3, SEC_RESET_DOWNLOAD);

	wr(WTCON, 0);
	wr(WTDAT, 0xffff);
	wr(WTCNT, 0xffff);
	wr(WTCON, WTCON_ARMED);
	wr(PMU_WDT_DISABLE, rd(PMU_WDT_DISABLE) & ~CL0_WDTRESET);
	wr(PMU_WDT_MASK_RESET, rd(PMU_WDT_MASK_RESET) & ~CL0_WDTRESET);

	/* Allow framebuffer to be written to */
	wr(DECON_F_BASE + HW_SW_TRIG_CONTROL, 0x1281);
	return 0;
}

static struct video_info a51_fb = {
	.format = FB_FORMAT_ARGB8888,
	.width = 1080,
	.height = 2400,
	.stride = 4,
	.scale = 2,
	.address = (void *)0xca000000
};

static const struct device a51_devices[] = {
	{ "simplefb", &a51_fb, "fb" },
};

struct board_data board_ops = {
	.name = "samsung-a51",
	.ops = {
		.early_init = a51_init,
	},
	.devices = a51_devices,
	.num_devices = ARRAY_SIZE(a51_devices),
	.quirks = 0
};
