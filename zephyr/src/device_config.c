#include "device_config.h"

#include <stdlib.h>
#include <string.h>

#include <zephyr/logging/log.h>
#include <zephyr/settings/settings.h>
#include <zephyr/shell/shell.h>

LOG_MODULE_REGISTER(device_config, LOG_LEVEL_INF);

/* Sous-arbre distinct de celui de protocol_mode.c ("myco") — Settings
 * n'autorise qu'un seul handler par nom de sous-arbre. */
#define SETTINGS_SUBTREE "mycocfg"
#define SETTINGS_KEY     "mycocfg/data"

static struct device_config current_cfg = DEVICE_CONFIG_DEFAULT;
static bool loaded;

static int cfg_set_cb(const char *name, size_t len, settings_read_cb read_cb, void *cb_arg)
{
	ARG_UNUSED(name);

	if (len != sizeof(current_cfg)) {
		return -EINVAL;
	}

	ssize_t ret = read_cb(cb_arg, &current_cfg, sizeof(current_cfg));

	return ret < 0 ? (int)ret : 0;
}

SETTINGS_STATIC_HANDLER_DEFINE(myco_cfg, SETTINGS_SUBTREE, NULL, cfg_set_cb, NULL, NULL);

const struct device_config *device_config_get(void)
{
	if (!loaded) {
		settings_subsys_init();
		settings_load();
		loaded = true;
		LOG_INF("Config chargee depuis NVS : sec=%u humide=%u intervalle=%us",
			current_cfg.soil_dry, current_cfg.soil_wet, current_cfg.report_interval_s);
	}

	return &current_cfg;
}

int device_config_set(const struct device_config *cfg)
{
	current_cfg = *cfg;
	loaded = true;

	return settings_save_one(SETTINGS_KEY, &current_cfg, sizeof(current_cfg));
}

/* ── Commande shell (RTT) : calibration sol / intervalle sans l'app compagnon.
 * `ble_app`/`zigbee_app` gardent un pointeur sur current_cfg et le relisent à
 * chaque cycle → effet LIVE, pas besoin de reboot (mais persiste aussi en NVS).
 * Build dev seulement — en prod (CONFIG_SHELL=n) : app compagnon / cluster Zigbee. */
#if defined(CONFIG_SHELL)

static int cmd_config_show(const struct shell *sh, size_t argc, char **argv)
{
	ARG_UNUSED(argc);
	ARG_UNUSED(argv);

	const struct device_config *c = device_config_get();

	shell_print(sh, "soil_dry=%u  soil_wet=%u  interval=%us",
		    c->soil_dry, c->soil_wet, c->report_interval_s);
	return 0;
}

static int cmd_config_set(const struct shell *sh, size_t argc, char **argv)
{
	if (argc != 3) {
		shell_error(sh, "Usage: config set <dry|wet|interval> <n>");
		return -EINVAL;
	}

	struct device_config c = *device_config_get();
	long v = strtol(argv[2], NULL, 10);

	if (strcmp(argv[1], "dry") == 0) {
		c.soil_dry = (uint16_t)v;
	} else if (strcmp(argv[1], "wet") == 0) {
		c.soil_wet = (uint16_t)v;
	} else if (strcmp(argv[1], "interval") == 0) {
		c.report_interval_s = (uint16_t)v;
	} else {
		shell_error(sh, "Clé inconnue : %s (dry, wet ou interval)", argv[1]);
		return -EINVAL;
	}

	if (c.soil_dry <= c.soil_wet) {
		shell_error(sh, "Refuse : soil_dry (%u) doit etre > soil_wet (%u)",
			    c.soil_dry, c.soil_wet);
		return -EINVAL;
	}
	if (c.report_interval_s == 0) {
		shell_error(sh, "Refuse : intervalle nul");
		return -EINVAL;
	}

	int rc = device_config_set(&c);

	shell_print(sh, "OK (nvs rc=%d) — effet immediat. soil_dry=%u soil_wet=%u interval=%us",
		    rc, c.soil_dry, c.soil_wet, c.report_interval_s);
	return 0;
}

SHELL_STATIC_SUBCMD_SET_CREATE(config_cmds,
	SHELL_CMD(show, NULL, "Affiche la calibration sol / l'intervalle", cmd_config_show),
	SHELL_CMD(set, NULL, "config set <dry|wet|interval> <n>", cmd_config_set),
	SHELL_SUBCMD_SET_END);

SHELL_CMD_REGISTER(config, &config_cmds, "Calibration sol / intervalle de report", NULL);

#endif /* CONFIG_SHELL */
