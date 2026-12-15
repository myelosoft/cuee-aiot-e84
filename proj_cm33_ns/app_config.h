/*******************************************************************************
 * app_config.h — things you are expected to edit
 *
 * AIoT PSoC Edge E84 by NKR ESID CUEE
 * Copyright 2026 Dr. Natthakorn Kasamsumran (NKR), ESID Research Laboratory, Chulalongkorn University
 * SPDX-License-Identifier: Apache-2.0
 ******************************************************************************/
#ifndef APP_CONFIG_H
#define APP_CONFIG_H

/*---------------------------- Wi-Fi station (STA) ---------------------------*
 * Leave WIFI_STA_SSID empty ("") to boot straight into SoftAP setup mode.
 * Credentials entered later on the LCD or the web page are saved to the
 * flash (/cuee/wifi.cfg) after a successful join and win over these values
 * at the next boot; "Forget saved" or "Reset settings" brings these back.  */
#define WIFI_STA_SSID           ""
#define WIFI_STA_PASSWORD       ""
/* CY_WCM_SECURITY_OPEN, CY_WCM_SECURITY_WPA2_AES_PSK, CY_WCM_SECURITY_WPA3_WPA2_PSK ... */
#define WIFI_STA_SECURITY       CY_WCM_SECURITY_WPA2_AES_PSK
#define WIFI_STA_RETRIES        (3U)

/*------------------------------ SoftAP (setup) ------------------------------*
 * Started automatically when the station link is down. The last 4 hex digits
 * of the MAC are appended to the SSID, e.g. "CUEE-E84-1A2B".               */
#define WIFI_AP_SSID_PREFIX     "CUEE-E84-"
#define WIFI_AP_PASSWORD        "cuee1234"          /* >= 8 chars, WPA2 */
#define WIFI_AP_CHANNEL         (6U)        /* used while no router link */
#define WIFI_AP_IP              "192.168.10.1"
#define WIFI_AP_NETMASK         "255.255.255.0"
/* The SoftAP stops while the board joins a router and comes back only if
 * the join fails (one radio, one channel). It can be switched on by hand
 * from the LCD or the web page; it then shares the router's channel. */

/*-------------------------------- web server --------------------------------*/
#define WEB_SERVER_PORT         (80U)

/*---------------------------------- MQTT ------------------------------------*
 * Starting values; everything can be changed later from the web dashboard
 * (MQTT card). "Save & connect" stores them on the flash (/cuee/mqtt.cfg),
 * and the saved copy wins over these values at boot until "Reset settings".
 *
 * Examples
 *   public, no account   "test.mosquitto.org" 1883 (plain) or 8886 (TLS)
 *                        "broker.hivemq.com"  1883 (plain)
 *                        "broker.emqx.io"     1883 (plain) or 8883 (TLS)
 *   HiveMQ Cloud (free)  "xxxxxxxx.s1.eu.hivemq.cloud" 8883, TLS, user + password
 *   own EMQX/Mosquitto   "192.168.1.50" 1883, or 8883 with TLS
 *
 * MQTT_TLS: 0 = plain TCP, 1 = TLS and verify the broker (built-in roots:
 * ISRG Root X1/X2 = Let's Encrypt, DigiCert Global Root CA/G2, or a CA you
 * upload from the web page), 2 = TLS without verifying (self-signed tests). */
#define MQTT_ENABLE             (0)         /* 1 = connect at boot            */
#define MQTT_HOST               "test.mosquitto.org"
#define MQTT_PORT               (1883U)
#define MQTT_TLS                (0U)
#define MQTT_USERNAME           ""
#define MQTT_PASSWORD           ""
/* Empty = derived from the MAC: client "cuee-e84-1a2b3c", topics "cuee/e84-1a2b3c" */
#define MQTT_CLIENT_ID          ""
#define MQTT_BASE_TOPIC         ""
#define MQTT_INTERVAL_S         (5U)        /* telemetry period, 1..3600 s    */
#define MQTT_HA_DISCOVERY       (0)         /* 1 = announce to Home Assistant */
/* 1 = accept commands on <base>/cmd/... (LED, RGB, LCD, vision, compass).
 * Wi-Fi and MQTT settings can never be changed over MQTT. On a public broker
 * anyone who guesses the topic can send these, so keep it 0 there if that
 * matters to you. */
#define MQTT_REMOTE_CMD         (1)

/*---------------------------------- time ------------------------------------*
 * NTP server and time zone (minutes east of UTC). Changeable from the web
 * page (saved on the flash). Thailand = 420 (UTC+7). */
#define TIME_NTP_SERVER         "pool.ntp.org"
#define TIME_TZ_MIN             (420)

/*--------------------------------- sensors ----------------------------------*/
#define SEA_LEVEL_PRESSURE_HPA  (1013.25f)
#define SENSOR_FAST_PERIOD_MS   (20U)       /* IMU (50 Hz: the motion AI needs it), pots, buttons;
                                               magnetometer every 2nd cycle */
#define SENSOR_SLOW_PERIOD_MS   (1000U)     /* DPS368, SHT40                    */

#endif /* APP_CONFIG_H */
