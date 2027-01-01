// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * Xiaomi MIFS WMI driver for Redmi Book Pro 14 2024 (TM2307)
 *
 * Adapted from xiaomi-xmcc-wmi by MangoGong, which targets the same
 * SSDT (OEM Table ID XMCC1806) on the REDMI Book Pro 14 2026 (TM2426).
 * The WMAA method and buffer format are shared; this variant uses the
 * command set actually implemented by the TM2307/TM2309 firmware.
 *
 * TM2307 firmware implements only these WMAA commands:
 *  - 0x08 GET/SET: performance mode (QFAN 1 balanced, 2 quiet,
 *    3 performance/Turbo, 4 full speed). GET returns 0 for anything
 *    else; 0 is not a usable fan mode, so it is read as balanced and
 *    repaired to 1 on probe.
 *  - 0x0a/5 GET/SET: microphone mute (MIUT).
 *  - 0x10/1 GET: SOH1 battery health (battery_soh).
 *  - 0x10/2 GET/SET: fixed 80 % charge limit (LONL bit 0).
 *  - 0x10/3 GET: adapter below the model's high-power threshold
 *    (100 W on TM2307), exposed as charger_high_power.
 *
 * Not implemented by this firmware (so not exposed here):
 *  - 40-90 % charge levels, charger wattage (0x10/6)
 *  - keyboard brightness (0x12), fan speeds/tachometer (0x0d)
 *  - current/voltage sensors, GPU mode, CPU temperature
 *
 * Exposed interfaces:
 *  - platform_profile: low-power / balanced / performance / max-power
 *  - power_supply battery extension: charge_types (Standard / Long Life)
 *  - standard LED classdev "xiaomi::micmute" with audio-micmute trigger
 *  - kbd_backlight_mode (read-only, synced from EV20 0x05)
 *  - battery_soh, charger_high_power, performance_mode_raw, mic_mute_led
 *  - EV20 hotkeys: merged Redmi/bitland keymap (Open App -> KEY_PROG1,
 *    calculator, browser, screenshot, Fn keys, mic mute -> KEY_MICMUTE,
 *    AI key -> KEY_ASSISTANT)
 *
 * Safe suspend/resume restoration never aborts s2idle.
 */

#define pr_fmt(fmt) KBUILD_MODNAME ": " fmt

#include <linux/acpi.h>
#include <linux/bitops.h>
#include <linux/device.h>
#include <linux/dmi.h>
#include <linux/input.h>
#include <linux/input/sparse-keymap.h>
#include <linux/jiffies.h>
#include <linux/kernel.h>
#include <linux/leds.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/platform_profile.h>
#include <linux/pm.h>
#include <linux/power_supply.h>
#include <linux/slab.h>
#include <linux/spinlock.h>
#include <linux/types.h>
#include <linux/unaligned.h>
#include <linux/wmi.h>
#include <acpi/battery.h>

#define DRIVER_NAME		"xiaomi-mifs-wmi"

/* WMI GUIDs from SSDT XMCC1806 */
#define XMCC_MIFS_GUID		"B60BFB48-3E5B-49E4-A0E9-8CFFE1B3434B"
#define XMCC_EVENT_GUID		"46C93E13-EE9B-4262-8488-563BCA757FEF"

/* WMAA method parameters */
#define XMCC_WMI_METHOD_ID	1
#define XMCC_WMI_BUF_SIZE	32

/* FUN1: Read / Write operation */
#define XMCC_OP_READ		0xFA00
#define XMCC_OP_WRITE		0xFB00

/* SGER: Return status */
#define XMCC_RET_OK		0x8000
#define XMCC_RET_UNSUPPORTED	0xE000

/* FUN2: Command IDs implemented in XMCC1806 WMAA */
#define XMCC_CMD_PERF_MODE	0x0800
#define XMCC_CMD_DEV_CTRL	0x0A00
#define XMCC_CMD_ADV_POWER	0x0C00
#define XMCC_CMD_BATTERY	0x1000

/* FUN3 values for XMCC_CMD_PERF_MODE (0x0800) on TM2307 */
#define XMCC_PERF_BALANCED	0x0001	/* Fan curve 1; 0 is invalid */
#define XMCC_PERF_SILENT	0x0002	/* Low-power / Quiet */
#define XMCC_PERF_SPEED		0x0003	/* Performance / Turbo */
#define XMCC_PERF_MAX		0x0004	/* Max-power / Full speed */

/* FUN3 subcommands for XMCC_CMD_DEV_CTRL (0x0A00) */
#define XMCC_DEV_MIC_MUTE	0x0005

/* FUN3 subcommands for XMCC_CMD_BATTERY (0x1000), TM2307-supported */
#define XMCC_BATT_SOH		0x0001	/* Read SOH1 */
#define XMCC_BATT_CHARGE_LIMIT	0x0002	/* Read/Write LONL bit 0 */
#define XMCC_BATT_HIGH_POWER	0x0003	/* Read: 0 if ADPW >= 100W, 1 if < 100W */

/* FUN4 values for XMCC_BATT_CHARGE_LIMIT (0x1000 / 0x02) on TM2307 */
#define XMCC_CHG_100		0	/* LONL=0 */
#define XMCC_CHG_80		1	/* LONL=1 */

/*
 * EV20 event IDs are shared with the merged redmi-wmi/bitland-mifs-wmi
 * event handling. Using the full keymap from upstream master keeps the
 * 2024 Redmi hotkeys (open app, calculator, screenshot, Fn+...) working.
 */
enum mifs_event_id {
	WMI_EVENT_SWITCHVIDEOMODE	= 1,
	WMI_EVENT_SELECTIVE_SCREENSHOT	= 2,
	WMI_EVENT_ALL_APPLICATIONS	= 3,
	WMI_EVENT_AIRPLANE_MODE		= 4,
	WMI_EVENT_KBD_BRIGHTNESS	= 5,
	WMI_EVENT_TOUCHPAD_STATE	= 6,
	WMI_EVENT_FNLOCK_STATE		= 7,
	WMI_EVENT_KBD_MODE		= 8,
	WMI_EVENT_CAPSLOCK_STATE	= 9,
	WMI_EVENT_CALCULATOR_START	= 11,
	WMI_EVENT_BROWSER_START		= 12,
	WMI_EVENT_NUMLOCK_STATE		= 13,
	WMI_EVENT_SCROLLLOCK_STATE	= 14,
	WMI_EVENT_PERFORMANCE_PLAN	= 15,
	WMI_EVENT_FN_J			= 16,
	WMI_EVENT_FN_F			= 17,
	WMI_EVENT_FN_0			= 18,
	WMI_EVENT_FN_1			= 19,
	WMI_EVENT_FN_2			= 20,
	WMI_EVENT_FN_3			= 21,
	WMI_EVENT_PERFORMANCE_PLAN_ALT	= 22,
	WMI_EVENT_FN_5			= 24,
	WMI_EVENT_REFRESH_RATE		= 25,
	WMI_EVENT_CPU_FAN_SPEED		= 26,
	WMI_EVENT_CONFIG		= 27,
	WMI_EVENT_GPU_FAN_SPEED		= 32,
	WMI_EVENT_MIC_MUTE		= 33,
	WMI_EVENT_RESERVED_23		= 34,
	WMI_EVENT_OPEN_APP		= 35,
	WMI_EVENT_PERFORMANCE_CYCLE	= 40,
};

enum mifs_event_type {
	WMI_EVENT_TYPE_HOTKEY	= 1,
};

#define BI_HOTKEY_CODE(id, low, high) \
	(((u32)(high) << 24) | ((u32)(low) << 16) | ((u32)(id) << 8) | WMI_EVENT_TYPE_HOTKEY)
#define AI_KEY_VALUE_MASK	BIT(8)

struct mifs_event {
	u8 event_type;
	u8 event_id;
	u8 value_low;
	u8 value_high;
	u8 reserved[4];
} __packed;

/* EV20 0x05 (Fn+F10) keyboard backlight encoded values from SSDT XMCC1806 */
#define XMCC_KBD_BL_RAW_OFF	0x00
#define XMCC_KBD_BL_RAW_LOW	0x05
#define XMCC_KBD_BL_RAW_HIGH	0x0A
#define XMCC_KBD_BL_RAW_AUTO	0x80

struct xmcc_wmi_in {
	__le16 fun1;
	__le16 fun2;
	__le16 fun3;
	__le32 fun4;
	u8 reserved[22];
} __packed;

struct xmcc_wmi_out {
	__le16 sger;
	__le16 futr;
	__le16 frd0;
	__le32 frd1;
	__le32 frd2;
	__le32 frd3;
	u8 reserved[14];
} __packed;

static_assert(sizeof(struct xmcc_wmi_in) == XMCC_WMI_BUF_SIZE);
static_assert(sizeof(struct xmcc_wmi_out) == XMCC_WMI_BUF_SIZE);

struct xmcc_mifs_data {
	struct wmi_device *wdev;
	struct mutex lock;
	struct device *pp_dev;
	struct acpi_battery_hook battery_hook;
	struct led_classdev micmute_led;
	bool kbd_bl_known;
	u8 kbd_bl_level;
	bool has_saved_mode;
	u16 saved_perf_mode;
};

struct xmcc_event_data {
	struct wmi_device *wdev;
	struct input_dev *input_dev;
};

/*
 * Shared state between the MIFS control driver and the EV20 event driver:
 *  - xmcc_active_mifs: links EV20 notifications (Fn+K perf mode, Fn+F10 kbd
 *    backlight) back to the active MIFS device for platform_profile & LED notify
 *  - xmcc_micmute_suppress_until: suppresses the firmware's self-triggered
 *    EV20 0x21 echo that WMAA 0x0A00/0x05 emits after a 150 ms sleep
 */
static DEFINE_SPINLOCK(xmcc_pp_lock);
static struct xmcc_mifs_data *xmcc_active_mifs;
static unsigned long xmcc_micmute_suppress_until;

static int xmcc_wmi_call(struct xmcc_mifs_data *data, u16 op, u16 cmd,
			 u16 subcmd, u32 val, u16 *out_frd0, u32 *out_frd1)
{
	struct xmcc_wmi_in in_buf = {
		.fun1 = cpu_to_le16(op),
		.fun2 = cpu_to_le16(cmd),
		.fun3 = cpu_to_le16(subcmd),
		.fun4 = cpu_to_le32(val),
	};
	struct acpi_buffer input = { sizeof(in_buf), &in_buf };
	struct acpi_buffer output = { ACPI_ALLOCATE_BUFFER, NULL };
	const struct xmcc_wmi_out *res;
	union acpi_object *obj;
	acpi_status status;
	u16 sger;
	int ret = 0;

	mutex_lock(&data->lock);
	status = wmidev_evaluate_method(data->wdev, 0, XMCC_WMI_METHOD_ID,
					&input, &output);
	mutex_unlock(&data->lock);

	if (ACPI_FAILURE(status)) {
		dev_err(&data->wdev->dev,
			"WMI call failed (op=0x%04x cmd=0x%04x sub=0x%04x): %s\n",
			op, cmd, subcmd, acpi_format_exception(status));
		return -EIO;
	}

	obj = output.pointer;
	if (!obj || obj->type != ACPI_TYPE_BUFFER ||
	    obj->buffer.length < offsetofend(struct xmcc_wmi_out, frd1)) {
		dev_err(&data->wdev->dev,
			"Invalid WMI response (op=0x%04x cmd=0x%04x)\n",
			op, cmd);
		kfree(output.pointer);
		return -EIO;
	}

	res = (const struct xmcc_wmi_out *)obj->buffer.pointer;
	sger = le16_to_cpu(res->sger);
	if (sger == XMCC_RET_UNSUPPORTED) {
		ret = -EOPNOTSUPP;
	} else if (sger != XMCC_RET_OK) {
		dev_warn(&data->wdev->dev,
			 "Unexpected WMI status 0x%04x (op=0x%04x cmd=0x%04x sub=0x%04x)\n",
			 sger, op, cmd, subcmd);
		ret = -EIO;
	} else {
		if (out_frd0)
			*out_frd0 = le16_to_cpu(res->frd0);
		if (out_frd1)
			*out_frd1 = le32_to_cpu(res->frd1);
	}

	kfree(output.pointer);
	return ret;
}

/* ========================= Platform Profile ========================= */

static int xmcc_profile_probe(void *drvdata, unsigned long *choices)
{
	set_bit(PLATFORM_PROFILE_LOW_POWER, choices);
	set_bit(PLATFORM_PROFILE_BALANCED, choices);
	set_bit(PLATFORM_PROFILE_PERFORMANCE, choices);
	set_bit(PLATFORM_PROFILE_MAX_POWER, choices);
	return 0;
}

static int xmcc_profile_get(struct device *dev,
			    enum platform_profile_option *profile)
{
	struct xmcc_mifs_data *data = dev_get_drvdata(dev);
	u16 mode = 0;
	int ret;

	ret = xmcc_wmi_call(data, XMCC_OP_READ, XMCC_CMD_PERF_MODE, 0, 0,
			    &mode, NULL);
	if (ret)
		return ret;

	switch (mode) {
	case 0:
	case XMCC_PERF_BALANCED:
		*profile = PLATFORM_PROFILE_BALANCED;
		return 0;
	case XMCC_PERF_SILENT:
		*profile = PLATFORM_PROFILE_LOW_POWER;
		return 0;
	case XMCC_PERF_SPEED:
		*profile = PLATFORM_PROFILE_PERFORMANCE;
		return 0;
	case XMCC_PERF_MAX:
		*profile = PLATFORM_PROFILE_MAX_POWER;
		return 0;
	default:
		dev_warn(&data->wdev->dev,
			 "Unknown firmware performance mode: 0x%04x\n", mode);
		return -EINVAL;
	}
}

static int xmcc_profile_set(struct device *dev,
			    enum platform_profile_option profile)
{
	struct xmcc_mifs_data *data = dev_get_drvdata(dev);
	u16 mode;

	switch (profile) {
	case PLATFORM_PROFILE_LOW_POWER:
		mode = XMCC_PERF_SILENT;
		break;
	case PLATFORM_PROFILE_BALANCED:
		mode = XMCC_PERF_BALANCED;
		break;
	case PLATFORM_PROFILE_PERFORMANCE:
		mode = XMCC_PERF_SPEED;
		break;
	case PLATFORM_PROFILE_MAX_POWER:
		mode = XMCC_PERF_MAX;
		break;
	default:
		return -EOPNOTSUPP;
	}

	return xmcc_wmi_call(data, XMCC_OP_WRITE, XMCC_CMD_PERF_MODE,
			     mode, 0, NULL, NULL);
}

static const struct platform_profile_ops xmcc_profile_ops = {
	.probe = xmcc_profile_probe,
	.profile_get = xmcc_profile_get,
	.profile_set = xmcc_profile_set,
};

/* ========================= Mic-Mute LED Classdev ========================= */

static enum led_brightness xmcc_micmute_led_get(struct led_classdev *led_cdev)
{
	struct xmcc_mifs_data *data =
		container_of(led_cdev, struct xmcc_mifs_data, micmute_led);
	u32 unmuted = 1;
	int ret;

	/* Firmware returns 0 when muted (MIUT==1), 1 when unmuted */
	ret = xmcc_wmi_call(data, XMCC_OP_READ, XMCC_CMD_DEV_CTRL,
			    XMCC_DEV_MIC_MUTE, 0, NULL, &unmuted);
	if (ret)
		return LED_OFF;

	return unmuted == 0 ? LED_ON : LED_OFF;
}

static int xmcc_micmute_led_write(struct xmcc_mifs_data *data, bool muted)
{
	unsigned long flags;
	int ret;

	/*
	 * Firmware WMAA 0x0A00/0x05 sleeps 150 ms and emits QV20(1, 0x21),
	 * which uses the same EV20 code as the physical mic-mute key (_Q04).
	 * Suppress the resulting echo so audio-micmute LED sync never loops.
	 */
	spin_lock_irqsave(&xmcc_pp_lock, flags);
	xmcc_micmute_suppress_until = jiffies + msecs_to_jiffies(600);
	spin_unlock_irqrestore(&xmcc_pp_lock, flags);

	/* Firmware: FUN4==1 clears MIUT (unmute), FUN4==0 sets MIUT (mute) */
	ret = xmcc_wmi_call(data, XMCC_OP_WRITE, XMCC_CMD_DEV_CTRL,
			    XMCC_DEV_MIC_MUTE, muted ? 0 : 1, NULL, NULL);

	spin_lock_irqsave(&xmcc_pp_lock, flags);
	xmcc_micmute_suppress_until = jiffies + msecs_to_jiffies(350);
	spin_unlock_irqrestore(&xmcc_pp_lock, flags);

	return ret;
}

static int xmcc_micmute_led_set(struct led_classdev *led_cdev,
				enum led_brightness brightness)
{
	struct xmcc_mifs_data *data =
		container_of(led_cdev, struct xmcc_mifs_data, micmute_led);

	return xmcc_micmute_led_write(data, brightness != LED_OFF);
}

/* ==================== Keyboard Backlight State Helpers ==================== */

static int xmcc_kbd_bl_raw_to_level(u8 raw)
{
	switch (raw) {
	case XMCC_KBD_BL_RAW_OFF:
		return 0;
	case XMCC_KBD_BL_RAW_LOW:
		return 1;
	case XMCC_KBD_BL_RAW_HIGH:
		return 2;
	case XMCC_KBD_BL_RAW_AUTO:
		return 3;
	default:
		return -EINVAL;
	}
}

static const char *xmcc_kbd_bl_level_to_str(bool known, u8 level)
{
	if (!known)
		return "unknown";

	switch (level) {
	case 0:
		return "off";
	case 1:
		return "low";
	case 2:
		return "high";
	case 3:
		return "auto";
	default:
		return "unknown";
	}
}

/* ========================= Battery Charge Limit ========================= */

static int xmcc_charge_code_to_pct(u32 code)
{
	switch (code) {
	case XMCC_CHG_100:
		return 100;
	case XMCC_CHG_80:
		return 80;
	default:
		return -EINVAL;
	}
}

static int xmcc_batt_get_property(struct power_supply *psy,
				  const struct power_supply_ext *ext,
				  void *drvdata,
				  enum power_supply_property psp,
				  union power_supply_propval *val)
{
	struct xmcc_mifs_data *data = drvdata;
	u32 raw = 0;
	int ret;

	ret = xmcc_wmi_call(data, XMCC_OP_READ, XMCC_CMD_BATTERY,
			    XMCC_BATT_CHARGE_LIMIT, 0, NULL, &raw);
	if (ret)
		return ret;

	switch (psp) {
	case POWER_SUPPLY_PROP_CHARGE_TYPES:
	case POWER_SUPPLY_PROP_CHARGE_TYPE:
		val->intval = (raw == XMCC_CHG_100) ?
			      POWER_SUPPLY_CHARGE_TYPE_STANDARD :
			      POWER_SUPPLY_CHARGE_TYPE_LONGLIFE;
		return 0;
	default:
		return -EINVAL;
	}
}

static int xmcc_batt_set_property(struct power_supply *psy,
				  const struct power_supply_ext *ext,
				  void *drvdata,
				  enum power_supply_property psp,
				  const union power_supply_propval *val)
{
	struct xmcc_mifs_data *data = drvdata;
	u32 code;

	switch (psp) {
	case POWER_SUPPLY_PROP_CHARGE_TYPE:
		if (val->intval == POWER_SUPPLY_CHARGE_TYPE_STANDARD)
			code = XMCC_CHG_100;
		else if (val->intval == POWER_SUPPLY_CHARGE_TYPE_LONGLIFE)
			code = XMCC_CHG_80;
		else
			return -EINVAL;
		break;
	default:
		return -EINVAL;
	}

	return xmcc_wmi_call(data, XMCC_OP_WRITE, XMCC_CMD_BATTERY,
			     XMCC_BATT_CHARGE_LIMIT, code, NULL, NULL);
}

static int xmcc_batt_property_is_writeable(struct power_supply *psy,
					   const struct power_supply_ext *ext,
					   void *drvdata,
					   enum power_supply_property psp)
{
	return psp == POWER_SUPPLY_PROP_CHARGE_TYPE;
}

static const enum power_supply_property xmcc_batt_props[] = {
	POWER_SUPPLY_PROP_CHARGE_TYPES,
	POWER_SUPPLY_PROP_CHARGE_TYPE,
};

static const struct power_supply_ext xmcc_battery_ext = {
	.name = DRIVER_NAME,
	.properties = xmcc_batt_props,
	.num_properties = ARRAY_SIZE(xmcc_batt_props),
	.charge_types = BIT(POWER_SUPPLY_CHARGE_TYPE_STANDARD) |
			BIT(POWER_SUPPLY_CHARGE_TYPE_LONGLIFE),
	.get_property = xmcc_batt_get_property,
	.set_property = xmcc_batt_set_property,
	.property_is_writeable = xmcc_batt_property_is_writeable,
};

static int xmcc_battery_add(struct power_supply *battery,
			    struct acpi_battery_hook *hook)
{
	struct xmcc_mifs_data *data =
		container_of(hook, struct xmcc_mifs_data, battery_hook);

	return power_supply_register_extension(battery, &xmcc_battery_ext,
					       &data->wdev->dev, data);
}

static int xmcc_battery_remove(struct power_supply *battery,
			       struct acpi_battery_hook *hook)
{
	power_supply_unregister_extension(battery, &xmcc_battery_ext);
	return 0;
}

/* ========================= Extra Sysfs Attributes ========================= */

static ssize_t battery_soh_show(struct device *dev,
				struct device_attribute *attr, char *buf)
{
	struct xmcc_mifs_data *data = dev_get_drvdata(dev);
	u32 soh = 0;
	int ret;

	ret = xmcc_wmi_call(data, XMCC_OP_READ, XMCC_CMD_BATTERY,
			    XMCC_BATT_SOH, 0, NULL, &soh);
	if (ret)
		return ret;

	return sysfs_emit(buf, "%u\n", soh);
}
static DEVICE_ATTR_RO(battery_soh);

static ssize_t charger_high_power_show(struct device *dev,
				       struct device_attribute *attr, char *buf)
{
	struct xmcc_mifs_data *data = dev_get_drvdata(dev);
	u32 low_flag = 0;
	int ret;

	ret = xmcc_wmi_call(data, XMCC_OP_READ, XMCC_CMD_BATTERY,
			    XMCC_BATT_HIGH_POWER, 0, NULL, &low_flag);
	if (ret)
		return ret;

	return sysfs_emit(buf, "%u\n", low_flag == 0 ? 1 : 0);
}
static DEVICE_ATTR_RO(charger_high_power);

static ssize_t performance_mode_raw_show(struct device *dev,
					 struct device_attribute *attr,
					 char *buf)
{
	struct xmcc_mifs_data *data = dev_get_drvdata(dev);
	u16 mode = 0;
	int ret;

	ret = xmcc_wmi_call(data, XMCC_OP_READ, XMCC_CMD_PERF_MODE,
			    0, 0, &mode, NULL);
	if (ret)
		return ret;

	return sysfs_emit(buf, "0x%02x\n", mode);
}

static ssize_t performance_mode_raw_store(struct device *dev,
					  struct device_attribute *attr,
					  const char *buf, size_t count)
{
	struct xmcc_mifs_data *data = dev_get_drvdata(dev);
	u16 mode;
	int ret;

	ret = kstrtou16(buf, 0, &mode);
	if (ret)
		return ret;

	if (mode != XMCC_PERF_BALANCED && mode != XMCC_PERF_SILENT &&
	    mode != XMCC_PERF_SPEED && mode != XMCC_PERF_MAX)
		return -EINVAL;

	ret = xmcc_wmi_call(data, XMCC_OP_WRITE, XMCC_CMD_PERF_MODE,
			    mode, 0, NULL, NULL);
	if (ret)
		return ret;

	if (data->pp_dev)
		platform_profile_notify(data->pp_dev);

	return count;
}
static DEVICE_ATTR_RW(performance_mode_raw);

static ssize_t mic_mute_led_show(struct device *dev,
				 struct device_attribute *attr, char *buf)
{
	struct xmcc_mifs_data *data = dev_get_drvdata(dev);
	u32 unmuted = 0;
	int ret;

	ret = xmcc_wmi_call(data, XMCC_OP_READ, XMCC_CMD_DEV_CTRL,
			    XMCC_DEV_MIC_MUTE, 0, NULL, &unmuted);
	if (ret)
		return ret;

	return sysfs_emit(buf, "%u\n", unmuted == 0 ? 1 : 0);
}

static ssize_t mic_mute_led_store(struct device *dev,
				  struct device_attribute *attr,
				  const char *buf, size_t count)
{
	struct xmcc_mifs_data *data = dev_get_drvdata(dev);
	bool muted;
	int ret;

	ret = kstrtobool(buf, &muted);
	if (ret)
		return ret;

	ret = xmcc_micmute_led_write(data, muted);
	if (ret)
		return ret;

	return count;
}
static DEVICE_ATTR_RW(mic_mute_led);

static ssize_t kbd_backlight_mode_show(struct device *dev,
				       struct device_attribute *attr, char *buf)
{
	struct xmcc_mifs_data *data = dev_get_drvdata(dev);
	unsigned long flags;
	bool known;
	u8 level;

	spin_lock_irqsave(&xmcc_pp_lock, flags);
	known = data->kbd_bl_known;
	level = data->kbd_bl_level;
	spin_unlock_irqrestore(&xmcc_pp_lock, flags);

	return sysfs_emit(buf, "%s\n", xmcc_kbd_bl_level_to_str(known, level));
}
static DEVICE_ATTR_RO(kbd_backlight_mode);

static struct attribute *xmcc_attrs[] = {
	&dev_attr_battery_soh.attr,
	&dev_attr_charger_high_power.attr,
	&dev_attr_performance_mode_raw.attr,
	&dev_attr_mic_mute_led.attr,
	&dev_attr_kbd_backlight_mode.attr,
	NULL
};
ATTRIBUTE_GROUPS(xmcc);

/* ========================= MIFS Control WMI Driver ========================= */

static void xmcc_clear_mifs_ref(void *ptr)
{
	unsigned long flags;

	spin_lock_irqsave(&xmcc_pp_lock, flags);
	if (xmcc_active_mifs == ptr)
		xmcc_active_mifs = NULL;
	spin_unlock_irqrestore(&xmcc_pp_lock, flags);
}

static int xmcc_mifs_suspend(struct device *dev)
{
	struct xmcc_mifs_data *data = dev_get_drvdata(dev);
	u16 mode = 0;

	/*
	 * Save current EC performance mode so resume can restore it.
	 * NEVER fail suspend even if firmware returns an unexpected code.
	 */
	if (xmcc_wmi_call(data, XMCC_OP_READ, XMCC_CMD_PERF_MODE,
			  0, 0, &mode, NULL) == 0) {
		if (mode == 0)
			mode = XMCC_PERF_BALANCED;

		if (mode == XMCC_PERF_BALANCED || mode == XMCC_PERF_SILENT ||
		    mode == XMCC_PERF_SPEED || mode == XMCC_PERF_MAX) {
			data->saved_perf_mode = mode;
			data->has_saved_mode = true;
		} else {
			data->has_saved_mode = false;
		}
	} else {
		data->has_saved_mode = false;
	}

	return 0;
}

static int xmcc_mifs_resume(struct device *dev)
{
	struct xmcc_mifs_data *data = dev_get_drvdata(dev);
	u16 target;

	if (!data->has_saved_mode)
		return 0;

	target = data->saved_perf_mode;

	if (xmcc_wmi_call(data, XMCC_OP_WRITE, XMCC_CMD_PERF_MODE,
			  target, 0, NULL, NULL) == 0 && data->pp_dev)
		platform_profile_notify(data->pp_dev);

	return 0;
}

static DEFINE_SIMPLE_DEV_PM_OPS(xmcc_mifs_pm_ops,
				xmcc_mifs_suspend, xmcc_mifs_resume);

static int xmcc_mifs_probe(struct wmi_device *wdev, const void *context)
{
	struct xmcc_mifs_data *data;
	unsigned long flags;
	u16 cur_mode = 0;
	u32 cur_chg = 0;
	int ret;

	data = devm_kzalloc(&wdev->dev, sizeof(*data), GFP_KERNEL);
	if (!data)
		return -ENOMEM;

	data->wdev = wdev;
	mutex_init(&data->lock);
	dev_set_drvdata(&wdev->dev, data);

	ret = xmcc_wmi_call(data, XMCC_OP_READ, XMCC_CMD_PERF_MODE,
			    0, 0, &cur_mode, NULL);
	if (ret) {
		dev_warn(&wdev->dev,
			 "Initial perf mode read failed (%d)\n", ret);
	} else {
		if (cur_mode == 0) {
			int wret = xmcc_wmi_call(data, XMCC_OP_WRITE,
						 XMCC_CMD_PERF_MODE,
						 XMCC_PERF_BALANCED, 0,
						 NULL, NULL);
			if (!wret)
				cur_mode = XMCC_PERF_BALANCED;
			else
				dev_warn(&wdev->dev,
					 "Failed to repair invalid perf mode 0 (%d)\n",
					 wret);
		}
		dev_info(&wdev->dev,
			 "MIFS control detected (perf_mode=0x%02x)\n",
			 cur_mode);
	}

	data->pp_dev = devm_platform_profile_register(&wdev->dev, DRIVER_NAME,
						      data, &xmcc_profile_ops);
	if (IS_ERR(data->pp_dev)) {
		dev_err(&wdev->dev, "Failed to register platform_profile: %ld\n",
			PTR_ERR(data->pp_dev));
		return PTR_ERR(data->pp_dev);
	}

	/* Register standard audio-micmute LED classdev (auto-syncs with ALSA/PipeWire) */
	data->micmute_led.name = "xiaomi::micmute";
	data->micmute_led.max_brightness = 1;
	data->micmute_led.default_trigger = "audio-micmute";
	data->micmute_led.brightness_set_blocking = xmcc_micmute_led_set;
	data->micmute_led.brightness_get = xmcc_micmute_led_get;
	data->micmute_led.flags = LED_CORE_SUSPENDRESUME;

	ret = devm_led_classdev_register(&wdev->dev, &data->micmute_led);
	if (ret)
		dev_warn(&wdev->dev,
			 "Failed to register micmute LED: %d\n", ret);

	spin_lock_irqsave(&xmcc_pp_lock, flags);
	xmcc_active_mifs = data;
	spin_unlock_irqrestore(&xmcc_pp_lock, flags);

	ret = devm_add_action_or_reset(&wdev->dev, xmcc_clear_mifs_ref, data);
	if (ret)
		return ret;

	/* Register battery charge limit extension if firmware supports 0x1000/0x02 */
	ret = xmcc_wmi_call(data, XMCC_OP_READ, XMCC_CMD_BATTERY,
			    XMCC_BATT_CHARGE_LIMIT, 0, NULL, &cur_chg);
	if (!ret && xmcc_charge_code_to_pct(cur_chg) > 0) {
		data->battery_hook.name = DRIVER_NAME;
		data->battery_hook.add_battery = xmcc_battery_add;
		data->battery_hook.remove_battery = xmcc_battery_remove;

		ret = devm_battery_hook_register(&wdev->dev,
						 &data->battery_hook);
		if (ret)
			dev_warn(&wdev->dev,
				 "Failed to register battery hook: %d\n", ret);
		else
			dev_info(&wdev->dev,
				 "Battery charge limit enabled (current=%d%%)\n",
				 xmcc_charge_code_to_pct(cur_chg));
	} else {
		dev_warn(&wdev->dev,
			 "Battery charge limit not supported (ret=%d raw=%u)\n",
			 ret, cur_chg);
	}

	return 0;
}

static const struct wmi_device_id xmcc_mifs_id_table[] = {
	{ XMCC_MIFS_GUID, NULL },
	{ }
};

static struct wmi_driver xmcc_mifs_driver = {
	.driver = {
		.name = DRIVER_NAME,
		.dev_groups = xmcc_groups,
		.pm = pm_sleep_ptr(&xmcc_mifs_pm_ops),
	},
	.id_table = xmcc_mifs_id_table,
	.no_singleton = true,
	.probe = xmcc_mifs_probe,
};

/* ========================= EV20 Hotkey / Event Driver ========================= */

static const struct key_entry xmcc_keymap[] = {
	{ KE_KEY, BI_HOTKEY_CODE(WMI_EVENT_OPEN_APP, 1, 0), { KEY_PROG1 } },

	{ KE_KEY, BI_HOTKEY_CODE(WMI_EVENT_CALCULATOR_START, 1, 0), { KEY_CALC } },

	{ KE_KEY, BI_HOTKEY_CODE(WMI_EVENT_BROWSER_START, 1, 0), { KEY_WWW } },

	{ KE_IGNORE, BI_HOTKEY_CODE(WMI_EVENT_FN_J, 0, 0), {} },
	{ KE_IGNORE, BI_HOTKEY_CODE(WMI_EVENT_FN_F, 0, 0), {} },
	{ KE_IGNORE, BI_HOTKEY_CODE(WMI_EVENT_FN_0, 0, 0), {} },
	{ KE_IGNORE, BI_HOTKEY_CODE(WMI_EVENT_FN_1, 0, 0), {} },
	{ KE_IGNORE, BI_HOTKEY_CODE(WMI_EVENT_FN_2, 0, 0), {} },
	{ KE_IGNORE, BI_HOTKEY_CODE(WMI_EVENT_FN_3, 0, 0), {} },
	{ KE_IGNORE, BI_HOTKEY_CODE(WMI_EVENT_FN_5, 0, 0), {} },

	{ KE_KEY, BI_HOTKEY_CODE(WMI_EVENT_SELECTIVE_SCREENSHOT, 0, 0),
		{ KEY_SELECTIVE_SCREENSHOT } },
	{ KE_KEY, BI_HOTKEY_CODE(WMI_EVENT_ALL_APPLICATIONS, 0, 0), { KEY_ALL_APPLICATIONS } },
	{ KE_KEY, BI_HOTKEY_CODE(WMI_EVENT_CONFIG, 0, 0), { KEY_CONFIG } },
	{ KE_KEY, BI_HOTKEY_CODE(WMI_EVENT_CONFIG, 1, 0), { KEY_CONFIG } },
	{ KE_KEY, BI_HOTKEY_CODE(WMI_EVENT_SWITCHVIDEOMODE, 1, 0), { KEY_SWITCHVIDEOMODE } },
	{ KE_KEY, BI_HOTKEY_CODE(WMI_EVENT_SWITCHVIDEOMODE, 0, 0), { KEY_SWITCHVIDEOMODE } },
	{ KE_KEY, BI_HOTKEY_CODE(WMI_EVENT_REFRESH_RATE, 0, 0), { KEY_REFRESH_RATE_TOGGLE } },

	/* Mic-mute key */
	{ KE_KEY,    BI_HOTKEY_CODE(WMI_EVENT_MIC_MUTE, 0, 0), { KEY_MICMUTE } },
	{ KE_KEY,    BI_HOTKEY_CODE(WMI_EVENT_MIC_MUTE, 1, 0), { KEY_MICMUTE } },

	/* AI button has code for each position */
	{ KE_KEY, BI_HOTKEY_CODE(WMI_EVENT_FN_5, 1, 0), { KEY_ASSISTANT } },

	{ KE_KEY, BI_HOTKEY_CODE(0x19, 1, 0), { KEY_ASSISTANT } },

	{ KE_KEY, BI_HOTKEY_CODE(WMI_EVENT_KBD_BRIGHTNESS, 0, 0), { KEY_KBDILLUMTOGGLE } },
	{ KE_KEY, BI_HOTKEY_CODE(WMI_EVENT_KBD_BRIGHTNESS, 0x80, 0), { KEY_KBDILLUMTOGGLE } },
	{ KE_KEY, BI_HOTKEY_CODE(WMI_EVENT_KBD_BRIGHTNESS, 5, 0), { KEY_KBDILLUMTOGGLE } },
	{ KE_KEY, BI_HOTKEY_CODE(WMI_EVENT_KBD_BRIGHTNESS, 0x0a, 0), { KEY_KBDILLUMTOGGLE } },

	/* Xiaomi G Command Center */
	{ KE_KEY, BI_HOTKEY_CODE(0x0a, 1, 0), { KEY_VENDOR } },

	/* Fn Lock state */
	{ KE_KEY, BI_HOTKEY_CODE(WMI_EVENT_FNLOCK_STATE, 0, 0), { KEY_FN_ESC } },
	{ KE_KEY, BI_HOTKEY_CODE(WMI_EVENT_FNLOCK_STATE, 1, 0), { KEY_FN_ESC } },

	/* Fn+`/1/2/3/4 */
	{ KE_KEY, BI_HOTKEY_CODE(WMI_EVENT_FN_F, 1, 0), { KEY_F13 } },
	{ KE_KEY, BI_HOTKEY_CODE(WMI_EVENT_FN_0, 1, 0), { KEY_F14 } },
	{ KE_KEY, BI_HOTKEY_CODE(WMI_EVENT_FN_1, 1, 0), { KEY_F15 } },
	{ KE_KEY, BI_HOTKEY_CODE(WMI_EVENT_FN_2, 1, 0), { KEY_F16 } },
	{ KE_KEY, BI_HOTKEY_CODE(WMI_EVENT_FN_3, 1, 0), { KEY_F17 } },

	{ KE_END, 0 }
};

static int xmcc_event_probe(struct wmi_device *wdev, const void *context)
{
	struct xmcc_event_data *data;
	int ret;

	data = devm_kzalloc(&wdev->dev, sizeof(*data), GFP_KERNEL);
	if (!data)
		return -ENOMEM;

	data->wdev = wdev;
	data->input_dev = devm_input_allocate_device(&wdev->dev);
	if (!data->input_dev)
		return -ENOMEM;

	data->input_dev->name = "Xiaomi MIFS WMI hotkeys (TM2307)";
	data->input_dev->phys = "wmi/input0";
	data->input_dev->id.bustype = BUS_HOST;

	ret = sparse_keymap_setup(data->input_dev, xmcc_keymap, NULL);
	if (ret)
		return ret;

	ret = input_register_device(data->input_dev);
	if (ret)
		return ret;

	dev_set_drvdata(&wdev->dev, data);
	return 0;
}

static bool xmcc_is_ai_key_scancode(unsigned int code)
{
	return code == BI_HOTKEY_CODE(WMI_EVENT_FN_5, 1, 0) ||
	       code == BI_HOTKEY_CODE(0x19, 1, 0);
}

static void xmcc_report_key(struct wmi_device *wdev, u32 payload)
{
	struct xmcc_event_data *data = dev_get_drvdata(&wdev->dev);
	struct key_entry *entry;
	bool autorelease = true;
	int value = 1;

	entry = sparse_keymap_entry_from_scancode(data->input_dev, payload);
	if (!entry) {
		dev_dbg(&wdev->dev,
			"Unknown WMI hotkey with payload 0x%08x\n", payload);
		return;
	}

	if (xmcc_is_ai_key_scancode(entry->code)) {
		value = !(payload & AI_KEY_VALUE_MASK);
		autorelease = false;
	}

	sparse_keymap_report_entry(data->input_dev, entry, value, autorelease);
}

static void xmcc_event_notify(struct wmi_device *wdev,
			      const struct wmi_buffer *buf)
{
	const struct mifs_event *event = buf->data;
	struct xmcc_mifs_data *mifs;
	unsigned long flags;
	int level;
	u32 payload;

	if (event->event_type != WMI_EVENT_TYPE_HOTKEY)
		return;

	switch (event->event_id) {
	case WMI_EVENT_KBD_BRIGHTNESS:
		level = xmcc_kbd_bl_raw_to_level(event->value_low);
		if (level < 0) {
			dev_dbg(&wdev->dev,
				"Unknown kbd backlight value: 0x%02x\n",
				event->value_low);
			return;
		}

		spin_lock_irqsave(&xmcc_pp_lock, flags);
		mifs = xmcc_active_mifs;
		if (mifs) {
			mifs->kbd_bl_known = true;
			mifs->kbd_bl_level = level;
			get_device(&mifs->wdev->dev);
		}
		spin_unlock_irqrestore(&xmcc_pp_lock, flags);

		if (mifs) {
			sysfs_notify(&mifs->wdev->dev.kobj, NULL,
				     "kbd_backlight_mode");
			put_device(&mifs->wdev->dev);
		}
		dev_dbg(&wdev->dev, "Kbd backlight state: %s (raw=0x%02x)\n",
			xmcc_kbd_bl_level_to_str(true, level), event->value_low);
		return;

	case WMI_EVENT_PERFORMANCE_PLAN:
	case WMI_EVENT_PERFORMANCE_PLAN_ALT:
	case WMI_EVENT_PERFORMANCE_CYCLE:
		spin_lock_irqsave(&xmcc_pp_lock, flags);
		mifs = xmcc_active_mifs;
		if (mifs)
			get_device(&mifs->wdev->dev);
		spin_unlock_irqrestore(&xmcc_pp_lock, flags);

		if (mifs) {
			if (mifs->pp_dev)
				platform_profile_notify(mifs->pp_dev);
			put_device(&mifs->wdev->dev);
		}
		return;

	case WMI_EVENT_MIC_MUTE:
		/* WMAA 0x0a/5 emits an EV20 echo after changing MIUT. */
		spin_lock_irqsave(&xmcc_pp_lock, flags);
		if (time_before(jiffies, xmcc_micmute_suppress_until)) {
			spin_unlock_irqrestore(&xmcc_pp_lock, flags);
			dev_dbg(&wdev->dev,
				"Suppressed self-triggered mic-mute EV20 echo\n");
			return;
		}
		spin_unlock_irqrestore(&xmcc_pp_lock, flags);
		break;

	case WMI_EVENT_CPU_FAN_SPEED:
		/* Redmi refresh-rate toggle quirk */
		if (event->value_low == 0 && event->value_high == 0) {
			payload = BI_HOTKEY_CODE(WMI_EVENT_REFRESH_RATE, 0, 0);
			xmcc_report_key(wdev, payload);
		}
		return;

	case WMI_EVENT_GPU_FAN_SPEED:
		return;

	default:
		break;
	}

	payload = get_unaligned_le32(buf->data);
	xmcc_report_key(wdev, payload);
}

static const struct wmi_device_id xmcc_event_id_table[] = {
	{ XMCC_EVENT_GUID, NULL },
	{ }
};

static struct wmi_driver xmcc_event_driver = {
	.driver = {
		.name = DRIVER_NAME "-event",
	},
	.id_table = xmcc_event_id_table,
	.min_event_size = sizeof(struct mifs_event),
	.no_singleton = true,
	.probe = xmcc_event_probe,
	.notify_new = xmcc_event_notify,
};

static const struct dmi_system_id xmcc_dmi_table[] __initconst = {
	{
		.matches = {
			DMI_MATCH(DMI_SYS_VENDOR, "XIAOMI"),
			DMI_MATCH(DMI_BOARD_NAME, "TM2307"),
		},
	},
	{ }
};
MODULE_DEVICE_TABLE(dmi, xmcc_dmi_table);

static int __init xmcc_wmi_init(void)
{
	int ret;

	if (!dmi_check_system(xmcc_dmi_table)) {
		pr_err("Unsupported model (this build is for XIAOMI/TM2307 only)\n");
		return -ENODEV;
	}

	ret = wmi_driver_register(&xmcc_event_driver);
	if (ret)
		return ret;

	ret = wmi_driver_register(&xmcc_mifs_driver);
	if (ret) {
		wmi_driver_unregister(&xmcc_event_driver);
		return ret;
	}

	return 0;
}

static void __exit xmcc_wmi_exit(void)
{
	wmi_driver_unregister(&xmcc_mifs_driver);
	wmi_driver_unregister(&xmcc_event_driver);
}

module_init(xmcc_wmi_init);
module_exit(xmcc_wmi_exit);

MODULE_AUTHOR("MangoGong (xiaomi-xmcc-wmi); TM2307 adaptation");
MODULE_DESCRIPTION("Xiaomi MIFS WMI driver for Redmi Book Pro 14 2024 (TM2307)");
MODULE_LICENSE("GPL");
MODULE_ALIAS("wmi:" XMCC_MIFS_GUID);
MODULE_ALIAS("wmi:" XMCC_EVENT_GUID);
