#include <mi_common.h>
#include <mi_sensor.h>
#include <mi_sys.h>
#include <isp/ispahan/mi_isp.h>
#include <plugin.h>

/* ---- Exposure control via CUS3A ---- */

static int apply_exposure(unsigned int shutter_us, unsigned int sensor_gain,
			  unsigned int isp_gain) {
	/* Enable custom AE (takes over from stock) */
	Cus3AEnable_t en = { .bAE = 1, .bAWB = 0, .bAF = 0 };
	if (MI_ISP_CUS3A_Enable(0, &en))
		return -1;

	/* Read current state so we preserve values the user didn't specify */
	CusAEInfo_t info;
	memset(&info, 0, sizeof(info));
	info.Size = sizeof(info);
	MI_ISP_CUS3A_GetAeStatus(0, &info);

	CusAEResult_t r;
	memset(&r, 0, sizeof(r));
	r.Size = sizeof(CusAEResult_t);
	r.Change = 1;
	r.Shutter = (MI_U32)shutter_us * 1000; /* us -> ns */
	r.SensorGain = sensor_gain ? sensor_gain : info.SensorGain;
	r.IspGain = isp_gain ? isp_gain : info.IspGain;
	r.u4BVx16384 = 16384;
	r.HdrRatio = 1024;

	return MI_ISP_CUS3A_SetAeParam(0, &r);
}

static void set_exposure(const char *value) {
	if (!strlen(value)) {
		/* Read current AE status */
		CusAEInfo_t info;
		memset(&info, 0, sizeof(info));
		info.Size = sizeof(info);
		if (MI_ISP_CUS3A_GetAeStatus(0, &info)) {
			RETURN("MI_ISP_CUS3A_GetAeStatus failed");
		}
		RETURN("shutter=%u ns, sensor_gain=%u, isp_gain=%u, fps=%u",
		       info.Shutter, info.SensorGain, info.IspGain,
		       info.CurFPS);
	}

	unsigned int shutter_us = 0, sensor_gain = 0, isp_gain = 0;
	int n = sscanf(value, "%u %u %u", &shutter_us, &sensor_gain, &isp_gain);
	if (n < 1 || shutter_us == 0) {
		RETURN("Usage: exposure <shutter_us> [sensor_gain] [isp_gain]");
	}

	if (apply_exposure(shutter_us, sensor_gain, isp_gain)) {
		RETURN("Failed to set exposure");
	}

	RETURN("Set exposure: shutter=%u us, sensor_gain=%u, isp_gain=%u",
	       shutter_us, sensor_gain, isp_gain);
}

static void get_ae_init(const char *value) {
	CusAEInitParam_t init;
	memset(&init, 0, sizeof(init));
	init.Size = sizeof(init);
	if (MI_ISP_CUS3A_GetAeInitStatus(0, &init)) {
		RETURN("MI_ISP_CUS3A_GetAeInitStatus failed");
	}
	RETURN("sensor=%s shutter=%u/%u/%u(cur/min/max us) "
	       "gain=%u/%u/%u(cur/min/max) isp_gain_max=%u fps=%u",
	       init.sensor_id,
	       init.shutter / 1000, init.shutter_min, init.shutter_max,
	       init.sensor_gain, init.sensor_gain_min, init.sensor_gain_max,
	       init.isp_gain_max, init.fps);
}

static void set_ae_restore(const char *value) {
	Cus3AEnable_t en = { .bAE = 0, .bAWB = 0, .bAF = 0 };
	if (MI_ISP_CUS3A_Enable(0, &en)) {
		RETURN("MI_ISP_CUS3A_Enable(disable) failed");
	}
	RETURN("Stock AE restored");
}

/* ---- Constructor: apply exposure from yaml on plugin load ---- */

__attribute__((constructor))
static void plugin_init(void) {
	FILE *fp = popen("cli -g .isp.exposure 2>/dev/null", "r");
	if (!fp)
		return;

	char buf[64] = {0};
	if (fgets(buf, sizeof(buf), fp)) {
		unsigned int exposure_us = atoi(buf);
		if (exposure_us > 0) {
			fprintf(stderr, "[plugin] Applying fixed exposure: %u us\n",
				exposure_us);
			apply_exposure(exposure_us, 0, 0);
		}
	}
	pclose(fp);
}

/* ---- Original plugin commands ---- */

static void set_blackwhite(const char *value) {
	bool index = strlen(value) ? atoi(value) : false;

	MI_ISP_IQ_COLORTOGRAY_TYPE_t color;
	color.bEnable = index;

	if (MI_ISP_IQ_SetColorToGray(0, &color)) {
		RETURN("MI_ISP_IQ_SetColorToGray failed");
	}

	RETURN("Set blackwhite: %d", index);
}

static void set_brightness(const char *value) {
	MI_ISP_IQ_BRIGHTNESS_TYPE_t brightness;
	if (MI_ISP_IQ_GetBrightness(0, &brightness)) {
		RETURN("MI_ISP_IQ_GetBrightness failed");
	}

	if (!strlen(value)) {
		RETURN("Get brightness: %d", brightness.stManual.stParaAPI.u32Lev);
	}

	int index = atoi(value);
	brightness.bEnable = SS_TRUE;
	brightness.enOpType = SS_OP_TYP_MANUAL;
	brightness.stManual.stParaAPI.u32Lev = index;

	if (MI_ISP_IQ_SetBrightness(0, &brightness)) {
		RETURN("MI_ISP_IQ_SetBrightness failed");
	}

	RETURN("Set brightness: %d", index);
}

static void set_contrast(const char *value) {
	MI_ISP_IQ_CONTRAST_TYPE_t contrast;
	if (MI_ISP_IQ_GetContrast(0, &contrast)) {
		RETURN("MI_ISP_IQ_GetContrast failed");
	}

	if (!strlen(value)) {
		RETURN("Get contrast: %d", contrast.stManual.stParaAPI.u32Lev);
	}

	int index = atoi(value);
	contrast.bEnable = SS_TRUE;
	contrast.enOpType = SS_OP_TYP_MANUAL;
	contrast.stManual.stParaAPI.u32Lev = index;

	if (MI_ISP_IQ_SetContrast(0, &contrast)) {
		RETURN("MI_ISP_IQ_SetContrast failed");
	}

	RETURN("Set contrast: %d", index);
}

static void set_rotation(const char *value) {
	int index = strlen(value) ? atoi(value) : -1;
	bool mirror, flip;

	switch (index) {
		case 0:
			mirror = false;
			flip = false;
			break;

		case 1:
			mirror = true;
			flip = false;
			break;

		case 2:
			mirror = false;
			flip = true;
			break;

		case 3:
			mirror = true;
			flip = true;
			break;

		default:
			RETURN("Unknown rotation: %d", index);
	}

	if (MI_SNR_SetOrien(0, mirror, flip)) {
		RETURN("MI_SNR_SetOrien failed");
	}

	RETURN("Set rotation: %d", index);
}

static void get_version() {
	MI_SYS_Version_t version;
	if (MI_SYS_GetVersion(&version)) {
		RETURN("MI_SYS_GetVersion failed");
	}

	RETURN("%s", version.u8Version);
}

static table custom[] = {
	{ "exposure", &set_exposure },
	{ "aeinit", &get_ae_init },
	{ "aerestore", &set_ae_restore },
	{ "blackwhite", &set_blackwhite },
	{ "brightness", &set_brightness },
	{ "contrast", &set_contrast },
	{ "rotation", &set_rotation },
	{ "version", &get_version },
	{ "help", &get_usage },
};

config common = {
	.list = custom,
	.size = sizeof(custom) / sizeof(table),
};
