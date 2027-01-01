// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * Xiaomi XMCC / MIFS WMI driver for REDMI Book Pro 14 2026 (TM2426)
 *
 * Derived from ACPI DSDT/SSDT (XMCC1806) analysis of REDMI Book Pro 14 2026.
 * Designed to be cleanly merged back into drivers/platform/x86/bitland-mifs-wmi.c.
 *
 * Features:
 *  - Platform profile control via WMAA 0x0800 (low-power / balanced / performance)
 *    with AC/battery-aware performance mode selection (0x04 on AC, 0x03 on DC)
 *    and safe suspend/resume restoration (never aborts s2idle)
 *  - Standard power_supply battery extension on BAT0 via WMAA 0x1000 / 0x02:
 *      * charge_control_end_threshold (40 / 50 / 60 / 70 / 80 / 90 / 100%)
 *      * charge_types (Standard / Long_Life)
 *  - Standard Linux LED classdev "xiaomi::micmute" (WMAA 0x0A00 / 0x05)
 *    with default_trigger = "audio-micmute" for automatic zero-sudo sync
 *  - kbd_backlight_mode sysfs with sysfs_notify() synchronized from EV20 0x05
 *    (Fn+F10: off/low/high/auto)
 *  - Battery SOH (0x1000 / 0x01) and PD charger wattage (0x1000 / 0x06) sysfs
 *  - WMI EV20 event handling (46C93E13-EE9B-4262-8488-563BCA757FEF):
 *      * 0x25 / 0x26: Top-right Mi PC Manager key -> KEY_PROG1 (press/release)
 *      * 0x23 / 0x24: Fn+F7 XiaoAI key -> KEY_SEARCH (press/release)
 *      * 0x01: Fn+F8 Xiaomi Smart Hub key -> KEY_PROG2
 *      * 0x05: Fn+F10 keyboard backlight -> kbd_backlight_mode sysfs_notify()
 *      * 0x16: Fn+K performance mode switch -> platform_profile_notify()
 *      * 0x06: Touchpad toggle, 0x1B: XiaoAI (legacy), 0x21: Mic mute key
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
#include <linux/wmi.h>
#include <acpi/battery.h>

#define DRIVER_NAME		"xiaomi-xmcc-wmi"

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

/* FUN3 values for XMCC_CMD_PERF_MODE (0x0800) */
#define XMCC_PERF_SILENT	0x0002	/* Low-power / Silent (ODV1=2) */
#define XMCC_PERF_SPEED		0x0003	/* Speed / Turbo (ODV1=1, works on AC & DC) */
#define XMCC_PERF_CRAZY		0x0004	/* Crazy / Full performance (ODV1=4, AC) */
#define XMCC_PERF_SMART_MIN	0x0005	/* AI Smart tuning sub-states 0x05..0x08 */
#define XMCC_PERF_SMART_MAX	0x0008
#define XMCC_PERF_BALANCED	0x0009	/* Balanced / Intelligent default (ODV1=0) */
#define XMCC_PERF_LONG_BATT	0x000A	/* Long battery life low-power (ODV1=2) */

/* FUN3 subcommands for XMCC_CMD_DEV_CTRL (0x0A00) */
#define XMCC_DEV_MIC_MUTE	0x0005

/* FUN3 subcommands for XMCC_CMD_BATTERY (0x1000) */
#define XMCC_BATT_SOH		0x0001	/* Read SOH1 */
#define XMCC_BATT_CHARGE_LIMIT	0x0002	/* Read/Write LONL + HBDA */
#define XMCC_BATT_HIGH_POWER	0x0003	/* Read: 0 if ADPW >= 100W, 1 if < 100W */
#define XMCC_BATT_SCOB		0x0004	/* Read SCOB */
#define XMCC_BATT_OFBI		0x0005	/* Read OFBI */
#define XMCC_BATT_CHARGER_WATT	0x0006	/* Read ADPW (Watts) */

/* FUN4 values for XMCC_BATT_CHARGE_LIMIT (0x1000 / 0x02) */
#define XMCC_CHG_100		0	/* LONL=0, HBDA=0x64 (100%) */
#define XMCC_CHG_80		1	/* LONL=1, HBDA=0x50 (80%)  */
#define XMCC_CHG_90		4	/* LONL=1, HBDA=0x5A (90%)  */
#define XMCC_CHG_70		5	/* LONL=1, HBDA=0x46 (70%)  */
#define XMCC_CHG_60		6	/* LONL=1, HBDA=0x3C (60%)  */
#define XMCC_CHG_50		7	/* LONL=1, HBDA=0x32 (50%)  */
#define XMCC_CHG_40		8	/* LONL=1, HBDA=0x28 (40%)  */

/* EV20 event payload indices */
#define XMCC_EV_TYPE_HOTKEY	0x01
#define XMCC_EV_FN_SMART_HUB	0x01	/* Fn+F8: Xiaomi Smart Hub */
#define XMCC_EV_FN_KBD_BL	0x05	/* Fn+F10: Keyboard backlight state */
#define XMCC_EV_FN_TOUCHPAD	0x06
#define XMCC_EV_FN_FNLOCK	0x07
#define XMCC_EV_FN_CAPSLOCK	0x09
#define XMCC_EV_FN_PERF_MODE	0x16
#define XMCC_EV_FN_XIAOAI	0x1B	/* Legacy XiaoAI hotkey */
#define XMCC_EV_FN_MIC_MUTE	0x21
#define XMCC_EV_FN_XIAOAI_DOWN	0x23	/* Fn+F7: XiaoAI key press */
#define XMCC_EV_FN_XIAOAI_UP	0x24	/* Fn+F7: XiaoAI key release */
#define XMCC_EV_FN_MI_KEY_DOWN	0x25	/* Top-right Mi PC Manager key press */
#define XMCC_EV_FN_MI_KEY_UP	0x26	/* Top-right Mi PC Manager key release */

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
	case XMCC_PERF_SILENT:
	case XMCC_PERF_LONG_BATT:
		*profile = PLATFORM_PROFILE_LOW_POWER;
		return 0;
	case XMCC_PERF_BALANCED:
	case XMCC_PERF_SMART_MIN ... XMCC_PERF_SMART_MAX:
		*profile = PLATFORM_PROFILE_BALANCED;
		return 0;
	case XMCC_PERF_SPEED:
	case XMCC_PERF_CRAZY:
		*profile = PLATFORM_PROFILE_PERFORMANCE;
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
		mode = power_supply_is_system_supplied() > 0 ?
		       XMCC_PERF_CRAZY : XMCC_PERF_SPEED;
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
	case XMCC_CHG_90:
		return 90;
	case XMCC_CHG_80:
		return 80;
	case XMCC_CHG_70:
		return 70;
	case XMCC_CHG_60:
		return 60;
	case XMCC_CHG_50:
		return 50;
	case XMCC_CHG_40:
		return 40;
	default:
		return -EINVAL;
	}
}

static int xmcc_pct_to_charge_code(int pct)
{
	if (pct < 1 || pct > 100)
		return -EINVAL;
	if (pct >= 95)
		return XMCC_CHG_100;
	if (pct >= 85)
		return XMCC_CHG_90;
	if (pct >= 75)
		return XMCC_CHG_80;
	if (pct >= 65)
		return XMCC_CHG_70;
	if (pct >= 55)
		return XMCC_CHG_60;
	if (pct >= 45)
		return XMCC_CHG_50;
	return XMCC_CHG_40;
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
	case POWER_SUPPLY_PROP_CHARGE_CONTROL_END_THRESHOLD:
		ret = xmcc_charge_code_to_pct(raw);
		if (ret < 0)
			return ret;
		val->intval = ret;
		return 0;
	case POWER_SUPPLY_PROP_CHARGE_TYPES:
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
	int code;

	switch (psp) {
	case POWER_SUPPLY_PROP_CHARGE_CONTROL_END_THRESHOLD:
		code = xmcc_pct_to_charge_code(val->intval);
		if (code < 0)
			return code;
		break;
	case POWER_SUPPLY_PROP_CHARGE_TYPES:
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
			     XMCC_BATT_CHARGE_LIMIT, (u32)code, NULL, NULL);
}

static int xmcc_batt_property_is_writeable(struct power_supply *psy,
					   const struct power_supply_ext *ext,
					   void *drvdata,
					   enum power_supply_property psp)
{
	return psp == POWER_SUPPLY_PROP_CHARGE_CONTROL_END_THRESHOLD ||
	       psp == POWER_SUPPLY_PROP_CHARGE_TYPES;
}

static const enum power_supply_property xmcc_batt_props[] = {
	POWER_SUPPLY_PROP_CHARGE_CONTROL_END_THRESHOLD,
	POWER_SUPPLY_PROP_CHARGE_TYPES,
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

static ssize_t charger_wattage_show(struct device *dev,
				    struct device_attribute *attr, char *buf)
{
	struct xmcc_mifs_data *data = dev_get_drvdata(dev);
	u32 watts = 0;
	int ret;

	ret = xmcc_wmi_call(data, XMCC_OP_READ, XMCC_CMD_BATTERY,
			    XMCC_BATT_CHARGER_WATT, 0, NULL, &watts);
	if (ret)
		return ret;

	return sysfs_emit(buf, "%u\n", watts);
}
static DEVICE_ATTR_RO(charger_wattage);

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

	if (mode != XMCC_PERF_SILENT && mode != XMCC_PERF_SPEED &&
	    mode != XMCC_PERF_CRAZY && mode != XMCC_PERF_BALANCED &&
	    mode != XMCC_PERF_LONG_BATT)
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
	&dev_attr_charger_wattage.attr,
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
			  0, 0, &mode, NULL) == 0 &&
	    (mode == XMCC_PERF_SILENT || mode == XMCC_PERF_SPEED ||
	     mode == XMCC_PERF_CRAZY || mode == XMCC_PERF_BALANCED ||
	     mode == XMCC_PERF_LONG_BATT)) {
		data->saved_perf_mode = mode;
		data->has_saved_mode = true;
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
	if (target == XMCC_PERF_CRAZY && power_supply_is_system_supplied() <= 0)
		target = XMCC_PERF_SPEED;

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
	if (ret)
		dev_warn(&wdev->dev,
			 "Initial perf mode read failed (%d)\n", ret);
	else
		dev_info(&wdev->dev,
			 "XMCC MIFS detected (initial perf_mode=0x%02x)\n",
			 cur_mode);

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
	{ KE_KEY, XMCC_EV_FN_SMART_HUB,   { KEY_PROG2 } },
	{ KE_KEY, XMCC_EV_FN_TOUCHPAD,    { KEY_TOUCHPAD_TOGGLE } },
	{ KE_KEY, XMCC_EV_FN_XIAOAI,      { KEY_SEARCH } },
	{ KE_KEY, XMCC_EV_FN_MIC_MUTE,    { KEY_MICMUTE } },
	{ KE_KEY, XMCC_EV_FN_XIAOAI_DOWN, { KEY_SEARCH } },
	{ KE_KEY, XMCC_EV_FN_MI_KEY_DOWN, { KEY_PROG1 } },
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

	data->input_dev->name = "Xiaomi XMCC WMI hotkeys";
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

static void xmcc_event_notify(struct wmi_device *wdev,
			      const struct wmi_buffer *buf)
{
	struct xmcc_event_data *data = dev_get_drvdata(&wdev->dev);
	const u8 *ev = buf->data;
	struct xmcc_mifs_data *mifs;
	unsigned long flags;
	int level;

	if (ev[0] != XMCC_EV_TYPE_HOTKEY) {
		dev_dbg(&wdev->dev, "EV20 type=0x%02x fn=0x%02x val=0x%02x\n",
			ev[0], ev[1], ev[2]);
		return;
	}

	switch (ev[1]) {
	case XMCC_EV_FN_PERF_MODE:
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
		dev_dbg(&wdev->dev, "Performance mode event: 0x%02x\n", ev[2]);
		return;
	case XMCC_EV_FN_KBD_BL:
		level = xmcc_kbd_bl_raw_to_level(ev[2]);
		if (level < 0) {
			dev_dbg(&wdev->dev,
				"Unknown kbd backlight value: 0x%02x\n", ev[2]);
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
			xmcc_kbd_bl_level_to_str(true, level), ev[2]);
		return;
	case XMCC_EV_FN_MIC_MUTE:
		spin_lock_irqsave(&xmcc_pp_lock, flags);
		if (time_before(jiffies, xmcc_micmute_suppress_until)) {
			spin_unlock_irqrestore(&xmcc_pp_lock, flags);
			dev_dbg(&wdev->dev,
				"Suppressed self-triggered mic-mute EV20 echo\n");
			return;
		}
		spin_unlock_irqrestore(&xmcc_pp_lock, flags);
		sparse_keymap_report_event(data->input_dev, ev[1], 1, true);
		return;
	case XMCC_EV_FN_XIAOAI_DOWN:
		input_report_key(data->input_dev, KEY_SEARCH, 1);
		input_sync(data->input_dev);
		return;
	case XMCC_EV_FN_XIAOAI_UP:
		input_report_key(data->input_dev, KEY_SEARCH, 0);
		input_sync(data->input_dev);
		return;
	case XMCC_EV_FN_MI_KEY_DOWN:
		input_report_key(data->input_dev, KEY_PROG1, 1);
		input_sync(data->input_dev);
		return;
	case XMCC_EV_FN_MI_KEY_UP:
		input_report_key(data->input_dev, KEY_PROG1, 0);
		input_sync(data->input_dev);
		return;
	case XMCC_EV_FN_FNLOCK:
	case XMCC_EV_FN_CAPSLOCK:
		dev_dbg(&wdev->dev, "State notify fn=0x%02x val=0x%02x\n",
			ev[1], ev[2]);
		return;
	default:
		if (!sparse_keymap_report_event(data->input_dev, ev[1], 1, true))
			dev_dbg(&wdev->dev,
				"Unhandled EV20 hotkey fn=0x%02x val=0x%02x\n",
				ev[1], ev[2]);
		return;
	}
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
	.min_event_size = 3,
	.no_singleton = true,
	.probe = xmcc_event_probe,
	.notify_new = xmcc_event_notify,
};

static const struct dmi_system_id xmcc_dmi_table[] __initconst = {
	{
		.matches = {
			DMI_MATCH(DMI_SYS_VENDOR, "XIAOMI"),
			DMI_MATCH(DMI_PRODUCT_NAME, "REDMI Book Pro 14 2026"),
		},
	},
	{ }
};
MODULE_DEVICE_TABLE(dmi, xmcc_dmi_table);

static int __init xmcc_wmi_init(void)
{
	int ret;

	if (!dmi_check_system(xmcc_dmi_table))
		pr_info("Loading on untested DMI model (proceeding via WMI GUID match)\n");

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

MODULE_AUTHOR("mangogong");
MODULE_DESCRIPTION("Xiaomi XMCC/MIFS WMI driver for REDMI Book Pro 14 2026 (TM2426)");
MODULE_LICENSE("GPL");
MODULE_ALIAS("wmi:" XMCC_MIFS_GUID);
MODULE_ALIAS("wmi:" XMCC_EVENT_GUID);
