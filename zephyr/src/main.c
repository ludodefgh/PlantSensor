/*
 * Myco Mini — firmware unique BLE + Zigbee pour le HOST PCB v1.0.0 (module
 * Raytac AN54LQ-15 sur breakout, enfiché sur J1/J2). Le protocole actif est
 * choisi au boot via un flag persisté en NVS (voir protocol_mode.h) —
 * changer de protocole nécessite un reboot ("reboot to apply"), pas de
 * bascule à chaud entre les deux radios.
 *
 * Override : DIP switch pos.1 (P2.00) fermé au boot → mode config forcé,
 * quel que soit le NVS — pour ouvrir l'app compagnon sans shell RTT.
 *
 * Init capteurs (rail commuté SENSOR_EN, DVI, sonde RC 2 segments, pont
 * batterie) centralisée dans src/sensors.c, puis dispatch vers
 * ble_app_run() / zigbee_app_run() / ble_config_app_run().
 */

#include <zephyr/drivers/gpio.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#include "ble_app.h"
#include "ble_config_app.h"
#include "protocol_mode.h"
#include "sensors.h"
#if defined(CONFIG_ZIGBEE_ADD_ON)
#include "zigbee_app.h"
#endif

LOG_MODULE_REGISTER(myco, LOG_LEVEL_INF);

static const struct gpio_dt_spec dip_cfg =
	GPIO_DT_SPEC_GET_OR(DT_ALIAS(dip_cfg), gpios, {0});

/* DIP pos.1 fermé au boot ? (ACTIVE_LOW + pull-up : fermé = LOW = logique 1) */
static bool dip_config_forced(void)
{
	if (dip_cfg.port == NULL || !gpio_is_ready_dt(&dip_cfg)) {
		return false;
	}

	gpio_pin_configure_dt(&dip_cfg, GPIO_INPUT);
	return gpio_pin_get_dt(&dip_cfg) == 1;
}

int main(void)
{
	LOG_INF("Myco booting on nRF54L15 (host PCB v1.0.0)...");

	int rc = sensors_init();

	if (rc) {
		LOG_ERR("sensors_init: %d — on continue quand même (radio/logs OK)", rc);
	}

	/* Témoin visuel de boot (pas de log en prod) : R → V → B. */
	sensors_led_boot_sequence();

	enum protocol_mode mode;

	if (dip_config_forced()) {
		mode = PROTOCOL_MODE_BLE_CONFIG;
		LOG_INF("DIP switch pos.1 ON → mode config forcé (NVS ignoré)");
	} else {
		mode = protocol_mode_get();
		LOG_INF("Mode protocole sélectionné : %s "
			"(shell RTT : 'protocol show|set|reboot', ou DIP1 ON = config)",
			protocol_mode_name(mode));
	}

	switch (mode) {
#if defined(CONFIG_ZIGBEE_ADD_ON)
	case PROTOCOL_MODE_ZIGBEE:
		return zigbee_app_run();
#endif
	case PROTOCOL_MODE_BLE_CONFIG:
		return ble_config_app_run();
	case PROTOCOL_MODE_BLE:
	default:
#if !defined(CONFIG_ZIGBEE_ADD_ON)
		if (mode == PROTOCOL_MODE_ZIGBEE) {
			LOG_WRN("NVS demande Zigbee mais ce build est BLE-only → BLE");
		}
#endif
		return ble_app_run();
	}
}
