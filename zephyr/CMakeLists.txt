# SPDX-License-Identifier: Apache-2.0

cmake_minimum_required(VERSION 3.20.0)
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(myco)

target_sources(app PRIVATE
	src/main.c
	src/sensors.c
	src/ble_app.c
	src/ble_config_app.c
	src/protocol_mode.c
	src/device_config.c
)

# Stack Zigbee (ZBOSS) — pas compilée dans le build BLE-only (ble_only.conf,
# CONFIG_ZIGBEE_ADD_ON=n), qui vise la conso pile bouton.
target_sources_ifdef(CONFIG_ZIGBEE_ADD_ON app PRIVATE
	src/zigbee_app.c
	src/zb_soil_moisture_defs.c
	src/zb_myco_config_defs.c
)
