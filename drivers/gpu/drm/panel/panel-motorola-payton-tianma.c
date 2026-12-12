// SPDX-License-Identifier: GPL-2.0-only
/*
 * Tianma 5.2" 1080x1920 video mode panel of the Motorola Moto X4 (payton).
 * Sequences and timings from the downstream mdss panel description
 * (dsi-panel-mot-tianma-520-1080p-vid).
 */

#include <linux/backlight.h>
#include <linux/delay.h>
#include <linux/gpio/consumer.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/regulator/consumer.h>

#include <video/mipi_display.h>

#include <drm/drm_mipi_dsi.h>
#include <drm/drm_modes.h>
#include <drm/drm_panel.h>

struct payton_tianma {
	struct drm_panel panel;
	struct mipi_dsi_device *dsi;
	struct regulator *vddio;
	struct gpio_desc *reset_gpio;
	bool prepared;
};

static inline struct payton_tianma *to_payton_tianma(struct drm_panel *panel)
{
	return container_of(panel, struct payton_tianma, panel);
}

#define gen_write(dsi, seq...) do {					\
		static const u8 d[] = { seq };				\
		int __ret = mipi_dsi_generic_write(dsi, d, ARRAY_SIZE(d)); \
		if (__ret < 0)						\
			return __ret;					\
	} while (0)

static void payton_tianma_reset(struct payton_tianma *ctx)
{
	/* qcom,mdss-dsi-reset-sequence = <1 3>, <0 3>, <1 5> */
	gpiod_set_value_cansleep(ctx->reset_gpio, 0);
	usleep_range(3000, 4000);
	gpiod_set_value_cansleep(ctx->reset_gpio, 1);
	usleep_range(3000, 4000);
	gpiod_set_value_cansleep(ctx->reset_gpio, 0);
	usleep_range(5000, 6000);
}

static int payton_tianma_on(struct payton_tianma *ctx)
{
	struct mipi_dsi_device *dsi = ctx->dsi;
	struct device *dev = &dsi->dev;
	int ret;

	dsi->mode_flags |= MIPI_DSI_MODE_LPM;

	/* Unlock the vendor registers (FocalTech FT8716 controller) */
	gen_write(dsi, 0x00, 0x00);
	gen_write(dsi, 0xff, 0x87, 0x16, 0x01);
	gen_write(dsi, 0x00, 0x80);
	gen_write(dsi, 0xff, 0x87, 0x16);
	/* CABC settings */
	gen_write(dsi, 0x00, 0xa0);
	gen_write(dsi, 0xd6, 0x18, 0x12, 0x0f, 0x11, 0x12, 0x11, 0x0f, 0x13,
		  0x14, 0x16, 0x1b, 0x1b);
	gen_write(dsi, 0x00, 0xb0);
	gen_write(dsi, 0xd6, 0x7e, 0x92, 0x9a, 0x91, 0x76, 0x70, 0x7a, 0x7d,
		  0x6a, 0x7d, 0x6e, 0x81);
	gen_write(dsi, 0x00, 0xc0);
	gen_write(dsi, 0xd6, 0x6e, 0x81, 0x95, 0x94, 0xc1, 0xcc, 0xd1, 0xb7,
		  0xb8, 0x87, 0x87, 0x72);
	gen_write(dsi, 0x00, 0xd0);
	gen_write(dsi, 0xd6, 0x6b, 0x96, 0x95, 0x9e, 0x9a, 0x9b, 0x8f, 0xa5,
		  0xaa, 0xaa, 0x80, 0x5c);
	gen_write(dsi, 0x91, 0x80);
	gen_write(dsi, 0x00, 0xb4);
	gen_write(dsi, 0xc0, 0x50);

	/* The backlight itself is the PMIC WLED: keep the panel PWM high */
	ret = mipi_dsi_dcs_write(dsi, MIPI_DCS_SET_DISPLAY_BRIGHTNESS,
				 (u8[]){ 0xcc }, 1);
	if (ret < 0)
		return ret;
	ret = mipi_dsi_dcs_write(dsi, MIPI_DCS_WRITE_CONTROL_DISPLAY,
				 (u8[]){ 0x2c }, 1);
	if (ret < 0)
		return ret;
	ret = mipi_dsi_dcs_write(dsi, MIPI_DCS_WRITE_POWER_SAVE,
				 (u8[]){ 0x01 }, 1);
	if (ret < 0)
		return ret;

	ret = mipi_dsi_dcs_exit_sleep_mode(dsi);
	if (ret < 0) {
		dev_err(dev, "Failed to exit sleep mode: %d\n", ret);
		return ret;
	}
	msleep(120);

	ret = mipi_dsi_dcs_set_display_on(dsi);
	if (ret < 0) {
		dev_err(dev, "Failed to set display on: %d\n", ret);
		return ret;
	}

	return 0;
}

static int payton_tianma_off(struct payton_tianma *ctx)
{
	struct mipi_dsi_device *dsi = ctx->dsi;
	struct device *dev = &dsi->dev;
	int ret;

	dsi->mode_flags &= ~MIPI_DSI_MODE_LPM;

	ret = mipi_dsi_dcs_set_display_off(dsi);
	if (ret < 0) {
		dev_err(dev, "Failed to set display off: %d\n", ret);
		return ret;
	}
	msleep(35);

	ret = mipi_dsi_dcs_enter_sleep_mode(dsi);
	if (ret < 0) {
		dev_err(dev, "Failed to enter sleep mode: %d\n", ret);
		return ret;
	}
	msleep(120);

	return 0;
}

static int payton_tianma_prepare(struct drm_panel *panel)
{
	struct payton_tianma *ctx = to_payton_tianma(panel);
	struct device *dev = &ctx->dsi->dev;
	int ret;

	if (ctx->prepared)
		return 0;

	/*
	 * The LCD bias (PM660L LCDB, "lab"/"ibb" downstream) has no mainline
	 * driver: it stays as the bootloader left it, on.
	 */
	ret = regulator_enable(ctx->vddio);
	if (ret < 0) {
		dev_err(dev, "Failed to enable vddio: %d\n", ret);
		return ret;
	}
	usleep_range(2000, 3000);

	payton_tianma_reset(ctx);

	ret = payton_tianma_on(ctx);
	if (ret < 0) {
		dev_err(dev, "Failed to initialize panel: %d\n", ret);
		gpiod_set_value_cansleep(ctx->reset_gpio, 1);
		regulator_disable(ctx->vddio);
		return ret;
	}

	ctx->prepared = true;
	return 0;
}

/*
 * The panel runs in video mode, where the DSI host sends commands in the
 * blanking of the video stream. By the time .unprepare runs the MDP has
 * already stopped the stream, so the commands never go out: switch the
 * panel off from .disable, while the stream still runs.
 */
static int payton_tianma_disable(struct drm_panel *panel)
{
	struct payton_tianma *ctx = to_payton_tianma(panel);
	struct device *dev = &ctx->dsi->dev;
	int ret;

	if (!ctx->prepared)
		return 0;

	ret = payton_tianma_off(ctx);
	if (ret < 0)
		dev_err(dev, "Failed to un-initialize panel: %d\n", ret);

	return 0;
}

static int payton_tianma_unprepare(struct drm_panel *panel)
{
	struct payton_tianma *ctx = to_payton_tianma(panel);

	if (!ctx->prepared)
		return 0;

	gpiod_set_value_cansleep(ctx->reset_gpio, 1);
	usleep_range(15000, 16000);
	regulator_disable(ctx->vddio);

	ctx->prepared = false;
	return 0;
}

static const struct drm_display_mode payton_tianma_mode = {
	.clock = (1080 + 96 + 2 + 96) * (1920 + 16 + 2 + 16) * 60 / 1000,
	.hdisplay = 1080,
	.hsync_start = 1080 + 96,
	.hsync_end = 1080 + 96 + 2,
	.htotal = 1080 + 96 + 2 + 96,
	.vdisplay = 1920,
	.vsync_start = 1920 + 16,
	.vsync_end = 1920 + 16 + 2,
	.vtotal = 1920 + 16 + 2 + 16,
	.width_mm = 64,
	.height_mm = 115,
};

static int payton_tianma_get_modes(struct drm_panel *panel,
				   struct drm_connector *connector)
{
	struct drm_display_mode *mode;

	mode = drm_mode_duplicate(connector->dev, &payton_tianma_mode);
	if (!mode)
		return -ENOMEM;

	drm_mode_set_name(mode);

	mode->type = DRM_MODE_TYPE_DRIVER | DRM_MODE_TYPE_PREFERRED;
	connector->display_info.width_mm = mode->width_mm;
	connector->display_info.height_mm = mode->height_mm;
	drm_mode_probed_add(connector, mode);

	return 1;
}

static const struct drm_panel_funcs payton_tianma_panel_funcs = {
	.prepare = payton_tianma_prepare,
	.disable = payton_tianma_disable,
	.unprepare = payton_tianma_unprepare,
	.get_modes = payton_tianma_get_modes,
};

static int payton_tianma_probe(struct mipi_dsi_device *dsi)
{
	struct device *dev = &dsi->dev;
	struct payton_tianma *ctx;
	int ret;

	ctx = devm_kzalloc(dev, sizeof(*ctx), GFP_KERNEL);
	if (!ctx)
		return -ENOMEM;

	ctx->vddio = devm_regulator_get(dev, "vddio");
	if (IS_ERR(ctx->vddio))
		return dev_err_probe(dev, PTR_ERR(ctx->vddio),
				     "Failed to get vddio\n");

	/* The bootloader left the panel on: don't reset it before prepare */
	ctx->reset_gpio = devm_gpiod_get(dev, "reset", GPIOD_ASIS);
	if (IS_ERR(ctx->reset_gpio))
		return dev_err_probe(dev, PTR_ERR(ctx->reset_gpio),
				     "Failed to get reset-gpios\n");

	ctx->dsi = dsi;
	mipi_dsi_set_drvdata(dsi, ctx);

	dsi->lanes = 4;
	dsi->format = MIPI_DSI_FMT_RGB888;
	dsi->mode_flags = MIPI_DSI_MODE_VIDEO | MIPI_DSI_MODE_VIDEO_BURST |
			  MIPI_DSI_CLOCK_NON_CONTINUOUS;

	drm_panel_init(&ctx->panel, dev, &payton_tianma_panel_funcs,
		       DRM_MODE_CONNECTOR_DSI);

	ret = drm_panel_of_backlight(&ctx->panel);
	if (ret)
		return dev_err_probe(dev, ret, "Failed to get backlight\n");

	/*
	 * Since 6.x the panel bridge is prepared before the DSI host bridge is
	 * powered unless the panel asks for the opposite; the msm DSI host
	 * returns -EINVAL to every command sent before it is on.
	 */
	ctx->panel.prepare_prev_first = true;

	drm_panel_add(&ctx->panel);

	ret = mipi_dsi_attach(dsi);
	if (ret < 0) {
		dev_err(dev, "Failed to attach to DSI host: %d\n", ret);
		drm_panel_remove(&ctx->panel);
		return ret;
	}

	return 0;
}

static void payton_tianma_remove(struct mipi_dsi_device *dsi)
{
	struct payton_tianma *ctx = mipi_dsi_get_drvdata(dsi);
	int ret;

	ret = mipi_dsi_detach(dsi);
	if (ret < 0)
		dev_err(&dsi->dev, "Failed to detach from DSI host: %d\n", ret);

	drm_panel_remove(&ctx->panel);
}

static const struct of_device_id payton_tianma_of_match[] = {
	{ .compatible = "motorola,payton-panel-tianma" },
	{ /* sentinel */ }
};
MODULE_DEVICE_TABLE(of, payton_tianma_of_match);

static struct mipi_dsi_driver payton_tianma_driver = {
	.probe = payton_tianma_probe,
	.remove = payton_tianma_remove,
	.driver = {
		.name = "panel-motorola-payton-tianma",
		.of_match_table = payton_tianma_of_match,
	},
};
module_mipi_dsi_driver(payton_tianma_driver);

MODULE_DESCRIPTION("DRM driver for the Tianma 1080p panel of the Moto X4");
MODULE_LICENSE("GPL");
