#include "sensors.h"

#include <stdlib.h>
#include <string.h>

#include <zephyr/drivers/adc.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/i2c.h>
#include <zephyr/drivers/sensor.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/pm/device.h>
#include <hal/nrf_twim.h>

LOG_MODULE_REGISTER(myco_sensors, LOG_LEVEL_INF);

/* ── Devicetree ────────────────────────────────────────────────── */
static const struct device *const sht4x  = DEVICE_DT_GET(DT_NODELABEL(sht4x));
static const struct device *const bh1750 = DEVICE_DT_GET(DT_NODELABEL(bh1750));
static const struct device *const i2c22  = DEVICE_DT_GET(DT_NODELABEL(i2c22));
static const struct device *const gpio1  = DEVICE_DT_GET(DT_NODELABEL(gpio1));

static NRF_TWIM_Type *const twim22 = (NRF_TWIM_Type *)DT_REG_ADDR(DT_NODELABEL(i2c22));

/* SDA/SCL = P1.10/P1.11 (cf. pinctrl i2c22 de l'overlay). Forcées basses via
 * GPIO pendant le power-cycle du rail pour décharger vite SENSOR_3V3. */
#define SDA_PIN 10
#define SCL_PIN 11

static const struct gpio_dt_spec sensor_en  = GPIO_DT_SPEC_GET(DT_ALIAS(sensor_en), gpios);
static const struct gpio_dt_spec bh_dvi     = GPIO_DT_SPEC_GET(DT_ALIAS(bh_dvi), gpios);
static const struct gpio_dt_spec soil_drive = GPIO_DT_SPEC_GET(DT_ALIAS(soil_drive), gpios);
static const struct gpio_dt_spec led_r      = GPIO_DT_SPEC_GET(DT_ALIAS(led_r), gpios);
static const struct gpio_dt_spec led_g      = GPIO_DT_SPEC_GET(DT_ALIAS(led_g), gpios);
static const struct gpio_dt_spec led_b      = GPIO_DT_SPEC_GET(DT_ALIAS(led_b), gpios);

/* idx 0/1 = sonde sol seg1/seg2, idx 2 = batterie (cf. overlay). */
static const struct adc_dt_spec adc_soil[2] = {
	ADC_DT_SPEC_GET_BY_IDX(DT_PATH(zephyr_user), 0),
	ADC_DT_SPEC_GET_BY_IDX(DT_PATH(zephyr_user), 1),
};
static const struct adc_dt_spec adc_batt = ADC_DT_SPEC_GET_BY_IDX(DT_PATH(zephyr_user), 2);

/* ── Réglages temporels ────────────────────────────────────────────
 * SENSOR_3V3 : découplage local C7/C8 (100nF) + C9 (1µF), commuté par Q3.
 * SOIL_* : front-end RC, R3/R4 = 220kΩ, C sonde ~15-500pF selon humidité
 * (docs/pcb-design-decisions.md §2.6). τ ≈ 4µs (sec) → ~110µs (saturé).
 * SOIL_CHARGE_US est le point d'échantillonnage sur la charge. Calé par
 * `soil sweep` (2026-09-24) : à l'air la sonde sature à ~3688 dès 5 µs (le
 * temps d'acquisition ADC suffit à charger le nœud), côté mouillé le raw
 * monte avec la durée (1887 @5µs → 2334 @30µs → 2704 @60µs, mouchoir
 * détrempé). L'écart air/mouillé est donc maximal au plus court : 5 µs =
 * +33 % de plage vs 30 µs. Changer cette valeur impose de recalibrer. */
#define SENSOR_OFF_MS       40   /* power-cycle du rail en début de cycle : POR
				  * garanti des capteurs (SDA/SCL tirées basses via
				  * GPIO → R1/R2 vident SENSOR_3V3 en ~ms) */
#define SENSOR_RETRY_OFF_MS 250  /* 2e power-cycle, plus long, si SHT40 ET BH1750
				  * ont échoué (wedge I2C après reset soft) */
#define RAIL_SETTLE_MS      3
#define DVI_RESET_MARGIN_US 5    /* DVI reste bas ≥1µs après VCC (large ici) */
#define DVI_RELEASE_US      20   /* laisse le BH1750 sortir de reset */
#define SOIL_CHARGE_US      5    /* défaut ; réglable en dev via `soil charge` */
#define SOIL_DISCHARGE_US   600  /* décharge active entre échantillons/segments */
#define SOIL_SAMPLES        16   /* médiane — rejette les outliers (bursts BLE, contact intermittent) */

#define BATT_DIVIDER_NUM 2  /* R11/R12 = 1M/1M → la broche lit Vbat/2 */
#define BATT_DIVIDER_DEN 1

/* ── PM device sur le bus I2C uniquement : quand le driver TWIM est
 * suspendu, l'état pinctrl "sleep" (low-power-enable) déconnecte SDA/SCL —
 * c'est ce que demande l'issue #19 tant que SENSOR_3V3 (et donc les
 * pull-ups) est coupé. Les drivers SHT4x/BH1750 n'ont pas besoin de PM ici :
 * leur commande de mesure est autonome (pas de reset requis), et le BH1750
 * one-shot se ré-alimente tout seul sur réception de l'opcode.
 * -EALREADY/-ENOSYS/-ENOTSUP tolérés. ─────────────────────────────────── */
static void i2c_bus_pm(enum pm_device_action action)
{
	int rc = pm_device_action_run(i2c22, action);

	if (rc && rc != -EALREADY && rc != -ENOSYS && rc != -ENOTSUP) {
		LOG_WRN("pm_device %s(i2c22) = %d",
			action == PM_DEVICE_ACTION_RESUME ? "resume" : "suspend", rc);
	}
}

/* ── ADC ──────────────────────────────────────────────────────── */
static int adc_read_raw(const struct adc_dt_spec *spec, int16_t *raw)
{
	struct adc_sequence seq = {
		.buffer      = raw,
		.buffer_size = sizeof(*raw),
	};

	int rc = adc_sequence_init_dt(spec, &seq);

	if (rc == 0) {
		rc = adc_read_dt(spec, &seq);
	}
	return rc;
}

static int adc_read_mv(const struct adc_dt_spec *spec, int *mv)
{
	int16_t raw = 0;
	int rc = adc_read_raw(spec, &raw);

	if (rc) {
		return rc;
	}

	int32_t v = raw;

	adc_raw_to_millivolts_dt(spec, &v);
	*mv = v;
	return 0;
}

/* Point d'échantillonnage de la charge RC — variable pour pouvoir le balayer
 * depuis le shell (dev). La sonde peut être lue depuis le thread de l'app ET
 * le thread shell : soil_lock sérialise l'accès à P1.08 + ADC sonde. */
static uint32_t soil_charge_us = SOIL_CHARGE_US;
static K_MUTEX_DEFINE(soil_lock);

static int cmp_u16(const void *a, const void *b)
{
	return (int)*(const uint16_t *)a - (int)*(const uint16_t *)b;
}

/* Charge le nœud RC via P1.08 pendant SOIL_CHARGE_US, échantillonne, décharge —
 * répété SOIL_SAMPLES fois, renvoie la MÉDIANE. Sol humide → C grand → V plus
 * bas au même instant → raw sec > raw humide (même sens que soil_dry > soil_wet).
 * La médiane écarte les échantillons pollués par un burst TX BLE (nœud haute-Z,
 * cf. journal §2.6) ou un contact intermittent. */
static uint16_t soil_read_segment(const struct adc_dt_spec *spec, uint32_t charge_us)
{
	uint16_t s[SOIL_SAMPLES];

	for (int i = 0; i < SOIL_SAMPLES; i++) {
		int16_t raw = 0;

		gpio_pin_set_dt(&soil_drive, 1);         /* charge */
		k_busy_wait(charge_us);
		(void)adc_read_raw(spec, &raw);
		gpio_pin_set_dt(&soil_drive, 0);         /* décharge active */
		k_busy_wait(SOIL_DISCHARGE_US);

		s[i] = raw < 0 ? 0 : (uint16_t)raw;
	}

	qsort(s, SOIL_SAMPLES, sizeof(s[0]), cmp_u16);
	return (uint16_t)(((uint32_t)s[SOIL_SAMPLES / 2 - 1] + s[SOIL_SAMPLES / 2]) / 2);
}

/* ── API ──────────────────────────────────────────────────────── */
int sensors_init(void)
{
	int rc = 0;

	/* GPIO en tout premier, INCONDITIONNEL — rien d'autre ne configure ces
	 * broches (pas de driver gpio-leds compilé), il ne faut PAS qu'elles
	 * flottent : LED côté cathode = conduction (~1.5-6mA), SENSOR_EN flottant
	 * = rail capteurs indéfini. Rail COUPÉ, DVI bas, sonde déchargée, LED OFF.
	 * (Au boot le rail est de toute façon coupé côté HW : SENSOR_EN active-low
	 * + pull-up R13 → l'init du driver SHT4x échoue sur son reset I2C, non
	 * bloquant, la lecture se fera rail alimenté.) */
	gpio_pin_configure_dt(&led_r, GPIO_OUTPUT_INACTIVE);
	gpio_pin_configure_dt(&led_g, GPIO_OUTPUT_INACTIVE);
	gpio_pin_configure_dt(&led_b, GPIO_OUTPUT_INACTIVE);
	gpio_pin_configure_dt(&sensor_en, GPIO_OUTPUT_INACTIVE);
	gpio_pin_configure_dt(&bh_dvi, GPIO_OUTPUT_INACTIVE);
	gpio_pin_configure_dt(&soil_drive, GPIO_OUTPUT_INACTIVE);

	if (!gpio_is_ready_dt(&sensor_en) || !gpio_is_ready_dt(&bh_dvi) ||
	    !gpio_is_ready_dt(&soil_drive) || !gpio_is_ready_dt(&led_r) ||
	    !gpio_is_ready_dt(&led_g) || !gpio_is_ready_dt(&led_b)) {
		LOG_ERR("GPIO contrôle capteurs/LED pas prêt");
		rc = -ENODEV;
	}

	for (int i = 0; i < 2; i++) {
		if (adc_is_ready_dt(&adc_soil[i])) {
			adc_channel_setup_dt(&adc_soil[i]);
		} else {
			LOG_ERR("ADC sonde seg%d pas prêt", i + 1);
			rc = -ENODEV;
		}
	}
	if (adc_is_ready_dt(&adc_batt)) {
		adc_channel_setup_dt(&adc_batt);
	} else {
		LOG_ERR("ADC batterie pas prêt");
		rc = -ENODEV;
	}

	/* Rail coupé au boot → bus I2C suspendu (SDA/SCL déconnectées). */
	if (device_is_ready(i2c22)) {
		i2c_bus_pm(PM_DEVICE_ACTION_SUSPEND);
	} else {
		LOG_ERR("i2c22 pas prêt");
		rc = -ENODEV;
	}

	/* SHT40/BH1750 en deferred-init (overlay) : pas encore initialisés ici,
	 * c'est normal — device_init() à la 1re acquisition, rail allumé. */

	LOG_INF("sensors init %s — rail capteurs coupé", rc ? "PARTIEL" : "OK");
	return rc;
}

/* Power-cycle propre du rail capteurs → POR garanti, même après un reboot
 * (sys_reboot / reset SWD) qui a coupé une transaction I2C et laissé un
 * capteur/le TWIM wedgé. Laisse le rail ON, bus I2C actif, DVI haut.
 *   - bus suspendu (pinctrl "sleep" → SDA/SCL relâchées par le TWIM)
 *   - SDA/SCL forcées BASSES via GPIO : les pull-ups R1/R2 (4.7k, sur
 *     SENSOR_3V3) débitent alors ~1.4mA → le 1.2µF (C7/C8/C9) se vide en
 *     quelques ms (sinon, capteurs à ~0µA, le rail ne bougerait pas).
 * Si log_lines : lit SDA/SCL en entrée juste après la remise sous tension,
 * avant que le TWIM les reprenne (1 = libre ; 0 = un capteur tient le bus). */
static void sensor_rail_power_cycle(uint32_t off_ms, bool log_lines)
{
	i2c_bus_pm(PM_DEVICE_ACTION_SUSPEND);

	/* Tente de sortir le TWIM d'un état SUSPENDED résiduel. Constaté
	 * (2026-09-24) après un reset soft (sys_reboot, reset SWD) : TWIM
	 * ENABLE=6 + INTEN armé mais AUCUN event (ni STOPPED, ni ERROR, ni DMA),
	 * SCL tiré bas par le TWIM → chaque transfert finit en -ETIMEDOUT, lignes
	 * libres dès qu'il est désactivé. Ni disable/enable, ni power-cycle du
	 * rail n'en sortent ; un reset pin (SW2) oui. STOP + RESUME écrits par SWD
	 * l'ont débloqué une fois, mais ne suffisent pas toujours seuls — la cause
	 * de fond visée est l'init driver sur bus mort (deferred-init, overlay).
	 * Inoffensif sur un TWIM au repos (désactivé ici). */
	nrf_twim_task_trigger(twim22, NRF_TWIM_TASK_STOP);
	nrf_twim_task_trigger(twim22, NRF_TWIM_TASK_RESUME);

	gpio_pin_set_dt(&bh_dvi, 0);
	gpio_pin_configure(gpio1, SDA_PIN, GPIO_OUTPUT_LOW);
	gpio_pin_configure(gpio1, SCL_PIN, GPIO_OUTPUT_LOW);
	gpio_pin_set_dt(&sensor_en, 0);
	k_msleep(off_ms);
	gpio_pin_configure(gpio1, SDA_PIN, GPIO_DISCONNECTED);
	gpio_pin_configure(gpio1, SCL_PIN, GPIO_DISCONNECTED);
	gpio_pin_set_dt(&sensor_en, 1);   /* P1.14 bas → Q3/Q4 conduisent */
	k_msleep(RAIL_SETTLE_MS);

	if (log_lines) {
		gpio_pin_configure(gpio1, SDA_PIN, GPIO_INPUT);
		gpio_pin_configure(gpio1, SCL_PIN, GPIO_INPUT);
		LOG_WRN("Lignes I2C apres power-cycle %ums : SDA=%d SCL=%d",
			off_ms, gpio_pin_get(gpio1, SDA_PIN), gpio_pin_get(gpio1, SCL_PIN));
		gpio_pin_configure(gpio1, SDA_PIN, GPIO_DISCONNECTED);
		gpio_pin_configure(gpio1, SCL_PIN, GPIO_DISCONNECTED);
	}

	/* Bus I2C réactivé (repinctrl SDA/SCL en mode TWIM) + recovery
	 * (SCL 9 clocks + STOP) — filet de sécurité. -ENOSYS toléré. */
	i2c_bus_pm(PM_DEVICE_ACTION_RESUME);
	(void)i2c_recover_bus(i2c22);

	/* Séquence reset DVI du BH1750 : bas pendant ≥1µs après VCC, puis haut. */
	k_busy_wait(DVI_RESET_MARGIN_US);
	gpio_pin_set_dt(&bh_dvi, 1);
	k_busy_wait(DVI_RELEASE_US);
}

static void read_i2c_sensors(struct myco_sample *out)
{
	struct sensor_value v;
	int rc;

	/* SHT40 — température + humidité. */
	rc = sensor_sample_fetch(sht4x);
	if (rc == 0) {
		sensor_channel_get(sht4x, SENSOR_CHAN_AMBIENT_TEMP, &v);
		out->temp_c = (float)v.val1 + (float)v.val2 / 1000000.0f;
		sensor_channel_get(sht4x, SENSOR_CHAN_HUMIDITY, &v);
		out->rh_pct = (float)v.val1 + (float)v.val2 / 1000000.0f;
		out->sht_ok = true;
	} else {
		LOG_WRN("SHT40 fetch: %d", rc);
	}

	/* BH1750 — luminosité. */
	rc = sensor_sample_fetch(bh1750);
	if (rc == 0) {
		sensor_channel_get(bh1750, SENSOR_CHAN_LIGHT, &v);
		out->lux = (float)v.val1 + (float)v.val2 / 1000000.0f;
		out->bh_ok = true;
	} else {
		LOG_WRN("BH1750 fetch: %d", rc);
	}
}

static bool drivers_inited;

int sensors_sample(struct myco_sample *out)
{
	int rc;

	memset(out, 0, sizeof(*out));

	/* 1-3. Power-cycle du rail, puis SHT40 + BH1750. Les drivers sont en
	 * deferred-init (overlay) : init ici, une seule fois, rail allumé — jamais
	 * de transaction I2C sur bus mort au boot. Un échec d'init n'empêche pas
	 * les lectures (les fetch ne dépendent pas du résultat d'init). */
	sensor_rail_power_cycle(SENSOR_OFF_MS, false);
	if (!drivers_inited) {
		int rc_sht = device_init(sht4x);
		int rc_bh = device_init(bh1750);

		LOG_INF("Init drivers capteurs (rail ON) : sht4x=%d bh1750=%d", rc_sht, rc_bh);
		drivers_inited = true;
	}
	read_i2c_sensors(out);

	/* 4. Les deux muets = wedge I2C typique après un reset soft (cf.
	 * mémoire projet) : 2e power-cycle plus long, et une seule relance. */
	if (!out->sht_ok && !out->bh_ok) {
		LOG_WRN("SHT40 et BH1750 muets — power-cycle %ums et relance",
			SENSOR_RETRY_OFF_MS);
		sensor_rail_power_cycle(SENSOR_RETRY_OFF_MS, true);
		read_i2c_sensors(out);
		LOG_WRN("Relance : sht=%d bh=%d", out->sht_ok, out->bh_ok);
	}

	/* 5. Batterie — pont 2:1 (vivant seulement pendant que SENSOR_EN est actif). */
	int pin_mv = 0;

	rc = adc_read_mv(&adc_batt, &pin_mv);
	if (rc == 0) {
		out->batt_mv = pin_mv * BATT_DIVIDER_NUM / BATT_DIVIDER_DEN;
	} else {
		LOG_WRN("ADC batterie: %d", rc);
	}

	/* 6. DVI bas, bus I2C suspendu (SDA/SCL déconnectées), rail capteurs OFF. */
	gpio_pin_set_dt(&bh_dvi, 0);
	i2c_bus_pm(PM_DEVICE_ACTION_SUSPEND);
	gpio_pin_set_dt(&sensor_en, 0);

	/* 7. Sonde sol — front-end RC, indépendant du rail capteurs (P1.08 direct). */
	sensors_read_soil(out->soil_raw);
	out->soil_raw_avg = (uint16_t)(((uint32_t)out->soil_raw[0] + out->soil_raw[1]) / 2);

	return (out->sht_ok || out->bh_ok) ? 0 : -EIO;
}

static void read_soil_at(uint16_t raw[2], uint32_t charge_us)
{
	k_mutex_lock(&soil_lock, K_FOREVER);
	raw[0] = soil_read_segment(&adc_soil[0], charge_us);
	raw[1] = soil_read_segment(&adc_soil[1], charge_us);
	k_mutex_unlock(&soil_lock);
}

void sensors_read_soil(uint16_t raw[2])
{
	read_soil_at(raw, soil_charge_us);
}

/* ── Shell (dev) : caler SOIL_CHARGE_US. `soil sweep` balaie le point
 * d'échantillonnage — lancer sonde à l'air, puis dans l'eau, et garder la
 * valeur qui maximise l'écart. `soil charge <us>` l'applique en direct
 * (non persisté : reporter la valeur retenue dans SOIL_CHARGE_US). ───── */
#if defined(CONFIG_SHELL)
#include <zephyr/shell/shell.h>

static int cmd_soil_read(const struct shell *sh, size_t argc, char **argv)
{
	ARG_UNUSED(argc);
	ARG_UNUSED(argv);
	uint16_t raw[2];

	read_soil_at(raw, soil_charge_us);
	shell_print(sh, "charge=%uus  seg1=%u seg2=%u avg=%u", soil_charge_us,
		    raw[0], raw[1], (raw[0] + raw[1]) / 2);
	return 0;
}

static int cmd_soil_sweep(const struct shell *sh, size_t argc, char **argv)
{
	ARG_UNUSED(argc);
	ARG_UNUSED(argv);
	static const uint16_t steps[] = {5, 8, 10, 12, 15, 18, 20, 25, 30, 40, 50, 60};

	for (int i = 0; i < ARRAY_SIZE(steps); i++) {
		uint16_t raw[2];

		read_soil_at(raw, steps[i]);
		shell_print(sh, "charge=%2uus  seg1=%4u seg2=%4u avg=%4u", steps[i],
			    raw[0], raw[1], (raw[0] + raw[1]) / 2);
	}
	return 0;
}

static int cmd_soil_charge(const struct shell *sh, size_t argc, char **argv)
{
	if (argc == 2) {
		long v = strtol(argv[1], NULL, 10);

		if (v < 1 || v > 500) {
			shell_error(sh, "Hors plage (1..500 us)");
			return -EINVAL;
		}
		soil_charge_us = (uint32_t)v;
	}
	shell_print(sh, "charge=%uus (non persiste)", soil_charge_us);
	return 0;
}

/* ── Lecture expérimentale de la sonde (dev, shell uniquement) ────────
 * `soil time` : temps de montée du nœud RC jusqu'à 62,5 % de VDD (≈ 1 τ),
 * mesuré au comparateur COMP (rapide, seuil ratiométrique VDD×40/64) et au
 * compteur de cycles CPU (DWT). Sortie en 0,1 µs, proportionnelle à la
 * capacité du nœud. Sens INVERSE de la lecture ADC : sec = petit, humide =
 * grand. N'affecte ni le chemin de production ni la calibration.
 *
 * Relevé du 2026-11-15 (moyenne des 2 segments, air / terre sèche / terre
 * humide) : `soil read` 3687 / 3114 / 1732 ; `soil time` 6,3 / 14,8 / 82,7 µs.
 * La lecture ADC sépare donc déjà bien sec et humide ; `soil time` a paru
 * moins sensible au tassage de la terre (une seule observation). Une variante
 * "charge courte puis maintien en haute impédance" a été essayée et écartée :
 * presque tout son signal part entre l'air et la terre sèche. */
#include <cmsis_core.h>
#include <hal/nrf_comp.h>
#include <hal/nrf_gpio.h>

#define SOIL_PORT_NO         1    /* sonde + drive sur le port 1 (cf. overlay) */
#define SOIL_TIME_TH_UP      39   /* VUP   = VDD × 40/64 = 62,5 % → t ≈ 0,98 τ */
#define SOIL_TIME_TH_DOWN    31   /* VDOWN = VDD × 32/64 (hystérésis, inutilisée ici) */
#define SOIL_TIME_TIMEOUT_US 2000 /* ≈ 9 nF avec 220 kΩ — au-delà : 0xFFFF */
#define SOIL_COMP_READY_US   1000

/* Broche analogique de chaque segment (P1.07 = AIN3, P1.04 = AIN0). */
static const uint8_t soil_seg_pin[2] = {7, 4};

static uint32_t cyc_per_us;

/* Active le compteur de cycles DWT et l'étalonne contre k_busy_wait (horloge
 * système), pour ne pas dépendre de la fréquence CPU supposée. */
static int cyc_init(void)
{
	if (cyc_per_us) {
		return 0;
	}

	DCB->DEMCR |= DCB_DEMCR_TRCENA_Msk;
	if (DWT->CTRL & DWT_CTRL_NOCYCCNT_Msk) {
		return -ENOTSUP;
	}
	DWT->CYCCNT = 0;
	DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;

	unsigned int key = irq_lock();
	uint32_t c0 = DWT->CYCCNT;

	k_busy_wait(500);
	uint32_t c1 = DWT->CYCCNT;

	irq_unlock(key);

	cyc_per_us = (c1 - c0 + 250) / 500;
	return cyc_per_us ? 0 : -EIO;
}

static uint16_t median_u16(uint16_t *s)
{
	qsort(s, SOIL_SAMPLES, sizeof(s[0]), cmp_u16);
	return (uint16_t)(((uint32_t)s[SOIL_SAMPLES / 2 - 1] + s[SOIL_SAMPLES / 2]) / 2);
}

/* Temps de montée du nœud RC jusqu'au seuil, en 0,1 µs (médiane). */
static uint16_t soil_time_segment(uint8_t seg_pin)
{
	const uint32_t drive = NRF_PIN_PORT_TO_PIN_NUMBER(soil_drive.pin, SOIL_PORT_NO);
	const uint32_t timeout = SOIL_TIME_TIMEOUT_US * cyc_per_us;
	uint16_t s[SOIL_SAMPLES];

	NRF_COMP->PSEL = (SOIL_PORT_NO << COMP_PSEL_PORT_Pos) |
			 ((uint32_t)seg_pin << COMP_PSEL_PIN_Pos);
	nrf_comp_ref_set(NRF_COMP, NRF_COMP_REF_VDD);
	nrf_comp_th_set(NRF_COMP, (nrf_comp_th_t){.th_down = SOIL_TIME_TH_DOWN,
						  .th_up = SOIL_TIME_TH_UP});
	nrf_comp_main_mode_set(NRF_COMP, NRF_COMP_MAIN_MODE_SE);
	nrf_comp_speed_mode_set(NRF_COMP, NRF_COMP_SP_MODE_HIGH);
	nrf_comp_enable(NRF_COMP);
	nrf_comp_event_clear(NRF_COMP, NRF_COMP_EVENT_READY);
	nrf_comp_task_trigger(NRF_COMP, NRF_COMP_TASK_START);
	for (int i = 0; i < SOIL_COMP_READY_US &&
			!nrf_comp_event_check(NRF_COMP, NRF_COMP_EVENT_READY); i++) {
		k_busy_wait(1);
	}

	for (int i = 0; i < SOIL_SAMPLES; i++) {
		/* Nœud déchargé (drive bas depuis ≥ SOIL_DISCHARGE_US). IRQ masquées
		 * le temps d'une montée : la boucle d'attente reste régulière. */
		nrf_comp_event_clear(NRF_COMP, NRF_COMP_EVENT_UP);

		unsigned int key = irq_lock();
		uint32_t t0 = DWT->CYCCNT;
		uint32_t dt;

		nrf_gpio_pin_set(drive);
		do {
			dt = DWT->CYCCNT - t0;
		} while (!nrf_comp_event_check(NRF_COMP, NRF_COMP_EVENT_UP) && dt < timeout);
		irq_unlock(key);

		nrf_gpio_pin_clear(drive);               /* décharge active */
		k_busy_wait(SOIL_DISCHARGE_US);

		uint32_t tenths = (dt >= timeout) ? UINT16_MAX : (dt * 10U) / cyc_per_us;

		s[i] = (uint16_t)MIN(tenths, UINT16_MAX);
	}

	nrf_comp_task_trigger(NRF_COMP, NRF_COMP_TASK_STOP);
	nrf_comp_disable(NRF_COMP);

	return median_u16(s);
}

static int cmd_soil_time(const struct shell *sh, size_t argc, char **argv)
{
	ARG_UNUSED(argc);
	ARG_UNUSED(argv);
	uint16_t t[2];
	int rc = cyc_init();

	if (rc) {
		shell_error(sh, "Compteur de cycles DWT indisponible (%d)", rc);
		return rc;
	}

	k_mutex_lock(&soil_lock, K_FOREVER);
	t[0] = soil_time_segment(soil_seg_pin[0]);
	t[1] = soil_time_segment(soil_seg_pin[1]);
	k_mutex_unlock(&soil_lock);

	/* t = R·C·ln(64/24) avec R = 220 kΩ → C[pF] ≈ t[0,1 µs] × 0,463.
	 * Capacité totale du nœud : sonde + piste + broche. */
	shell_print(sh, "seg1=%u seg2=%u avg=%u (x0.1us)  ~C: %u / %u pF%s", t[0], t[1],
		    (t[0] + t[1]) / 2, (t[0] * 463U) / 1000U, (t[1] * 463U) / 1000U,
		    (t[0] == UINT16_MAX || t[1] == UINT16_MAX) ? "  [timeout]" : "");
	return 0;
}

SHELL_STATIC_SUBCMD_SET_CREATE(soil_cmds,
	SHELL_CMD(read, NULL, "Lit la sonde au point de charge courant", cmd_soil_read),
	SHELL_CMD(sweep, NULL, "Balaie le point de charge 5..60 us", cmd_soil_sweep),
	SHELL_CMD(charge, NULL, "soil charge [us] : lit/regle le point de charge", cmd_soil_charge),
	SHELL_CMD(time, NULL, "Temps de montee au seuil COMP (x0.1us, ~C en pF)", cmd_soil_time),
	SHELL_SUBCMD_SET_END);

SHELL_CMD_REGISTER(soil, &soil_cmds, "Sonde sol : lecture / calage du point de charge", NULL);

/* `sensors sample` : acquisition complète à la demande — pour diagnostiquer
 * le wedge I2C en direct (les logs de relance sortent sur le canal log). */
static int cmd_sensors_sample(const struct shell *sh, size_t argc, char **argv)
{
	ARG_UNUSED(argc);
	ARG_UNUSED(argv);
	struct myco_sample s;
	int rc = sensors_sample(&s);

	shell_print(sh, "rc=%d sht=%d bh=%d T=%d.%02d RH=%d lux=%d soil=%u/%u bat=%dmV", rc,
		    s.sht_ok, s.bh_ok, (int)s.temp_c, abs((int)(s.temp_c * 100) % 100),
		    (int)s.rh_pct, (int)s.lux, s.soil_raw[0], s.soil_raw[1], s.batt_mv);
	return 0;
}

SHELL_STATIC_SUBCMD_SET_CREATE(sensors_cmds,
	SHELL_CMD(sample, NULL, "Acquisition complete (rail, I2C, batterie, sonde)",
		  cmd_sensors_sample),
	SHELL_SUBCMD_SET_END);

SHELL_CMD_REGISTER(sensors, &sensors_cmds, "Capteurs : diagnostic", NULL);
#endif /* CONFIG_SHELL */

void sensors_led_set(bool r, bool g, bool b)
{
	gpio_pin_set_dt(&led_r, r);
	gpio_pin_set_dt(&led_g, g);
	gpio_pin_set_dt(&led_b, b);
}

void sensors_led_boot_sequence(void)
{
	const struct gpio_dt_spec *leds[] = {&led_r, &led_g, &led_b};

	for (int i = 0; i < ARRAY_SIZE(leds); i++) {
		gpio_pin_set_dt(leds[i], 1);
		k_msleep(150);
		gpio_pin_set_dt(leds[i], 0);
	}
}

void sensors_led_blink_ok(void)
{
	for (int i = 0; i < 2; i++) {
		gpio_pin_set_dt(&led_g, 1);
		k_msleep(60);
		gpio_pin_set_dt(&led_g, 0);
		k_msleep(60);
	}
}
