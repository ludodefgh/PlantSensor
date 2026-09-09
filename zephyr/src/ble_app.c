#include "ble_app.h"

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/hci.h>
#include <zephyr/sys/util.h>

#include "device_config.h"
#include "sensors.h"

LOG_MODULE_REGISTER(myco_ble, LOG_LEVEL_INF);

/* ── BTHome v2 ──────────────────────────────────────────────── */
/* Service data : UUID(2) + device_info(1) + objects = 17 bytes */
static uint8_t bthome_sd[17] = {
	0xD2, 0xFC,  /* UUID 0xFCD2 little endian */
	0x40,        /* v2, unencrypted, not trigger-based */
	0x01, 0x00,              /* Battery  uint8  % */
	0x02, 0x00, 0x00,        /* Temp     sint16 ×0.01 °C */
	0x03, 0x00, 0x00,        /* Humidity uint16 ×0.01 % */
	0x05, 0x00, 0x00, 0x00,  /* Lux      uint24 ×0.01 lx */
	0x2F, 0x00,              /* Moisture uint8  % */
};

static const uint8_t bthome_uuid[] = {0xD2, 0xFC};  /* 0xFCD2 LE */

static const struct bt_data ad[] = {
	BT_DATA_BYTES(BT_DATA_FLAGS, BT_LE_AD_GENERAL | BT_LE_AD_NO_BREDR),
	BT_DATA(BT_DATA_UUID16_ALL, bthome_uuid, sizeof(bthome_uuid)),
	BT_DATA(BT_DATA_SVC_DATA16, bthome_sd, sizeof(bthome_sd)),
};

/* Beacon : advertising NON connectable, émis seulement en burst après chaque
 * mesure (voir ble_app_run). ~100-150 ms d'intervalle pendant le burst →
 * ~12 events en 1,5 s, largement assez pour être capté par HA, puis radio OFF.
 * (min 100 ms = plancher spec BLE pour du non-connectable.) */
#define ADV_BURST_MS 1500

static const struct bt_le_adv_param adv_param =
	BT_LE_ADV_PARAM_INIT(BT_LE_ADV_OPT_USE_IDENTITY,
			     BT_GAP_ADV_FAST_INT_MIN_2,   /* 100 ms */
			     BT_GAP_ADV_FAST_INT_MAX_2,   /* 150 ms */
			     NULL);

static void bthome_update(uint8_t bat, float temp, float hum, float lux, uint8_t soil)
{
	int16_t  t  = (int16_t)(temp * 100.0f);
	uint16_t h  = (uint16_t)(hum  * 100.0f);
	uint32_t lx = (uint32_t)(lux  * 100.0f);

	bthome_sd[4]  = bat;
	bthome_sd[6]  = (t  >>  0) & 0xFF;
	bthome_sd[7]  = (t  >>  8) & 0xFF;
	bthome_sd[9]  = (h  >>  0) & 0xFF;
	bthome_sd[10] = (h  >>  8) & 0xFF;
	bthome_sd[12] = (lx >>  0) & 0xFF;
	bthome_sd[13] = (lx >>  8) & 0xFF;
	bthome_sd[14] = (lx >> 16) & 0xFF;
	bthome_sd[16] = soil;
}

static uint8_t soil_percent(const struct device_config *cfg, uint16_t raw)
{
	if (cfg->soil_dry <= cfg->soil_wet) {
		return 0;
	}
	return (uint8_t)CLAMP((int)(cfg->soil_dry - raw) * 100 /
			      (cfg->soil_dry - cfg->soil_wet), 0, 100);
}

int ble_app_run(void)
{
	const struct device_config *cfg = device_config_get();

	int err = bt_enable(NULL);

	if (err) {
		LOG_ERR("bt_enable failed: %d", err);
		return -1;
	}

	bt_addr_le_t addr;
	size_t count = 1;

	bt_id_get(&addr, &count);
	LOG_INF("BLE ready  MAC: %02X:%02X:%02X:%02X:%02X:%02X  (beacon burst, intervalle %us)",
		addr.a.val[5], addr.a.val[4], addr.a.val[3],
		addr.a.val[2], addr.a.val[1], addr.a.val[0], cfg->report_interval_s);

	while (1) {
		/* 1. Mesure (le rail capteurs est coupé à la sortie de sensors_sample). */
		struct myco_sample s;
		int rc = sensors_sample(&s);

		int batt_pct = CLAMP((s.batt_mv - BATT_MV_EMPTY) * 100 /
				     (BATT_MV_FULL - BATT_MV_EMPTY), 0, 100);
		uint8_t soil_pct = soil_percent(cfg, s.soil_raw_avg);

		LOG_INF("T:%.2f C  RH:%.2f %%  Lux:%.2f  |  sol raw s1=%d s2=%d avg=%d -> %d%%  |  bat=%dmV (%d%%)  [sht=%d bh=%d]",
			(double)s.temp_c, (double)s.rh_pct, (double)s.lux,
			s.soil_raw[0], s.soil_raw[1], s.soil_raw_avg, soil_pct,
			s.batt_mv, batt_pct, s.sht_ok, s.bh_ok);

		/* 2. Burst BLE : radio ON → émet ~1 s → radio OFF. Rien entre les mesures. */
		if (rc == 0) {
			bthome_update(batt_pct, s.temp_c, s.rh_pct, s.lux, soil_pct);

			err = bt_le_adv_start(&adv_param, ad, ARRAY_SIZE(ad), NULL, 0);
			if (err) {
				LOG_ERR("bt_le_adv_start: %d", err);
			} else {
				sensors_led_blink_ok();
				k_sleep(K_MSEC(ADV_BURST_MS));
				bt_le_adv_stop();
				LOG_DBG("BTHome burst émis");
			}
		}

		/* 3. Deep sleep — radio et capteurs OFF — jusqu'à la prochaine mesure. */
		uint32_t period_ms = (uint32_t)cfg->report_interval_s * 1000U;

		k_sleep(K_MSEC(period_ms > ADV_BURST_MS ? period_ms - ADV_BURST_MS : 100));
	}

	return 0;
}
