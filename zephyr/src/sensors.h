/*
 * Acquisition capteurs pour le HOST PCB v1.0.0 — centralise la séquence
 * d'alimentation propre à cette carte (rail capteurs commuté SENSOR_EN,
 * reset DVI du BH1750, front-end RC 2 segments de la sonde sol, pont
 * diviseur 2:1 de la batterie). Partagé par ble_app.c et zigbee_app.c
 * pour ne pas dupliquer cette séquence — le breadboard n'avait rien de
 * tout ça (boost toujours on, sonde du commerce à sortie analogique).
 *
 * Voir hardware/myco-mini-host-pcb/, docs/pcb-design-decisions.md §2.15/§2.16
 * et issue #19.
 */

#ifndef SENSORS_H
#define SENSORS_H

#include <stdbool.h>
#include <stdint.h>

struct myco_sample {
	float temp_c;
	float rh_pct;
	float lux;
	uint16_t soil_raw[2];   /* lecture RC par segment, comptes ADC 12 bits */
	uint16_t soil_raw_avg;  /* moyenne des deux — ce que la calibration utilise */
	int batt_mv;            /* tension pile (pont 2:1 déjà compensé) */
	bool sht_ok;
	bool bh_ok;
};

/* Seuils batterie CR2032 pour le calcul de pourcentage (mV aux bornes). */
#define BATT_MV_EMPTY 2000
#define BATT_MV_FULL  3000

/* Config GPIO + canaux ADC. Laisse le rail capteurs COUPÉ. À appeler une
 * fois au boot depuis main(), avant tout sensors_sample(). */
int sensors_init(void);

/* Séquence complète : rail ON → établissement → DVI → I2C (SHT4x, BH1750)
 * → batterie → DVI bas → rail OFF, puis lecture RC des 2 segments sonde.
 * Remplit *out. Retourne 0 si au moins un capteur a répondu, <0 sinon. */
int sensors_sample(struct myco_sample *out);

/* Lecture de la sonde sol seule (RC 2 segments, médiane de SOIL_SAMPLES par
 * segment), sans toucher au rail capteurs — pour la lecture live du mode
 * config (calibration depuis l'app compagnon). ~25 ms. */
void sensors_read_soil(uint16_t raw[2]);

/* LED RGB (active-low sur le host PCB). true = allumé. */
void sensors_led_set(bool r, bool g, bool b);

/* Rouge → vert → bleu, 150 ms chacun — "le firmware a démarré" (~450 ms). */
void sensors_led_boot_sequence(void);

/* Deux flashs verts rapides — "cycle de report OK", comme la Phase 2. */
void sensors_led_blink_ok(void);

#endif /* SENSORS_H */
