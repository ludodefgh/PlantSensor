/*
 * Myco Mini — firmware unique BLE + Zigbee pour le HOST PCB v1.0.0 (module
 * Raytac AN54LQ-15 sur breakout, enfiché sur J1/J2). Le protocole actif est
 * choisi au boot via un flag persisté en NVS (voir protocol_mode.h) —
 * changer de protocole nécessite un reboot ("reboot to apply"), pas de
 * bascule à chaud entre les deux radios.
 *
 * Init capteurs (rail commuté SENSOR_EN, DVI, sonde RC 2 segments, pont
 * batterie) centralisée dans src/sensors.c, puis dispatch vers
 * ble_app_run() / zigbee_app_run() / ble_config_app_run().
 */

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#include "ble_app.h"
#include "ble_config_app.h"
#include "protocol_mode.h"
#include "sensors.h"
#include "zigbee_app.h"

LOG_MODULE_REGISTER(myco, LOG_LEVEL_INF);

int main(void)
{
	LOG_INF("Myco booting on nRF54L15 (host PCB v1.0.0)...");

	int rc = sensors_init();

	if (rc) {
		LOG_ERR("sensors_init: %d — on continue quand même (radio/logs OK)", rc);
	}

	enum protocol_mode mode = protocol_mode_get();

	LOG_INF("Mode protocole sélectionné : %s (shell RTT : 'protocol show|set|reboot')",
		protocol_mode_name(mode));

	switch (mode) {
	case PROTOCOL_MODE_ZIGBEE:
		return zigbee_app_run();
	case PROTOCOL_MODE_BLE_CONFIG:
		return ble_config_app_run();
	case PROTOCOL_MODE_BLE:
	default:
		return ble_app_run();
	}
}
