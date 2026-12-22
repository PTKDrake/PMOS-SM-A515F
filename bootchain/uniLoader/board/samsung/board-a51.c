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

/*
 * The way back first: from here on any reset ends in Download mode, and the
 * watchdog causes one if the next stage does not get as far as taking it
 * over. An orderly restart writes "normal" instead.
 */
static void a51_arm(void)
{
	wr(PMU_INFORM3, SEC_RESET_DOWNLOAD);

	wr(WTCON, 0);
	wr(WTDAT, 0xffff);
	wr(WTCNT, 0xffff);
	wr(WTCON, WTCON_ARMED);
	wr(PMU_WDT_DISABLE, rd(PMU_WDT_DISABLE) & ~CL0_WDTRESET);
	wr(PMU_WDT_MASK_RESET, rd(PMU_WDT_MASK_RESET) & ~CL0_WDTRESET);
}

static int a51_init(void)
{
	a51_arm();

	/* Allow framebuffer to be written to */
	wr(DECON_F_BASE + HW_SW_TRIG_CONTROL, 0x1281);
	return 0;
}

#ifdef CONFIG_CHAINLOAD
#include <main/chainload.h>

#define PMU_RST_STAT		(PMU_BASE + 0x0404)

/* Volume Down: gpa1-6, active low; gpa1 is the bank at +0x40 of 0x11850000 */
#define GPA1_DAT		(0x11850000 + 0x40 + 0x04)
#define KEY_VOLDOWN		(1U << 6)

/* Linux after a watchdog reset or with Volume Down held, else U-Boot */
static int a51_chain_select(struct chain_info *ci)
{
	int i, held = 1;

	ci->rst_stat = rd(PMU_RST_STAT);
	ci->keys = rd(GPA1_DAT);
	/* "held" only if every sample reads low */
	for (i = 0; i < 2000; i++)
		if (rd(GPA1_DAT) & KEY_VOLDOWN)
			held = 0;

	if (ci->rst_stat & CL0_WDTRESET)
		ci->reason |= CHAIN_R_WDT_RESET;
	if (held)
		ci->reason |= CHAIN_R_KEY;

	return !(ci->reason & (CHAIN_R_WDT_RESET | CHAIN_R_KEY));
}

/* Arm, then see the counter move: without it nothing would catch a hang */
static void a51_chain_arm(struct chain_info *ci)
{
	uint32_t c0;
	int i, moved = 0;

	a51_arm();
	ci->wdt_ctrl = rd(WTCON);
	ci->reason |= CHAIN_N_WDT_ARMED;

	c0 = rd(WTCNT);
	for (i = 0; i < 2000000 && !moved; i++)
		moved = rd(WTCNT) != c0;
	if (!moved || ci->wdt_ctrl != WTCON_ARMED ||
	    (rd(PMU_WDT_DISABLE) & CL0_WDTRESET) ||
	    (rd(PMU_WDT_MASK_RESET) & CL0_WDTRESET))
		ci->reason |= CHAIN_R_WDT_FAIL;
}

/* The bring-up Linux takes the armed watchdog over */
static void a51_fallback_arm(struct chain_info *ci)
{
	a51_arm();
	ci->wdt_ctrl = rd(WTCON);
}
#endif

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
#ifdef CONFIG_CHAINLOAD
		.chain_select = a51_chain_select,
		.chain_arm = a51_chain_arm,
		.fallback_arm = a51_fallback_arm,
#endif
	},
	.devices = a51_devices,
	.num_devices = ARRAY_SIZE(a51_devices),
	.quirks = 0
};
