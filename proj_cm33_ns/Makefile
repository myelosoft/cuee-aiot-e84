################################################################################
# proj_cm33_ns — CM33 non-secure: sensors, Wi-Fi, web dashboard
# AIoT PSoC Edge E84 by NKR ESID CUEE
# Copyright 2026 Dr. Natthakorn Kasamsumran (NKR), ESID Research Laboratory, Chulalongkorn University
# SPDX-License-Identifier: Apache-2.0
################################################################################
include ../common.mk

APPNAME=proj_cm33_ns
CORE=CM33
CORE_NAME=CM33_0

COMPONENTS+=FREERTOS RTOS_AWARE LWIP MBEDTLS
# MQTT (deps/mqtt.mtb -> aws-iot-device-sdk-port -> coreMQTT) runs over
# secure-sockets, which the port only builds with this component.
COMPONENTS+=SECURE_SOCKETS
DISABLE_COMPONENTS=

# Sources: everything under this folder is found automatically.
# web/ holds the HTML source only; the C image is services/web_page.c
CY_IGNORE+=web
# wifi-core ships template lwipopts.h / mbedtls_user_config.h that would shadow
# the tuned copies in this folder (include order is not guaranteed).
CY_IGNORE+=$(SEARCH_wifi-core-freertos-lwip-mbedtls)/configs
# Only coreMQTT is used from the AWS SDK (MQTT library README, step 9).
CY_IGNORE+=$(SEARCH_aws-iot-device-sdk-embedded-C)/libraries/standard/coreHTTP

INCLUDES+=../shared/include drivers services third_party/littlefs
# LittleFS (third_party/littlefs, v2.11.2): no debug prints, no asserts in the
# field (errors are returned and reported by storage.c).
DEFINES+=LFS_NO_DEBUG LFS_NO_ASSERT

# mbedTLS: the full default configuration + our overrides. Without an explicit
# MBEDTLS_CONFIG_FILE, ifx-mbedtls sees COMPONENT_MW_IFX_MBEDTLS (added by
# ModusToolbox) and picks its minimal PSE84 crypto-only profile, which has no
# MBEDTLS_HAVE_TIME/TLS support and fails check_config.h.
DEFINES+=MBEDTLS_CONFIG_FILE='"mbedtls/mbedtls_config.h"'
DEFINES+=MBEDTLS_USER_CONFIG_FILE='"mbedtls_user_config.h"'
DEFINES+=CYBSP_WIFI_CAPABLE CY_RTOS_AWARE
DEFINES+=CY_RETARGET_IO_CONVERT_LF_TO_CRLF
# Silence the Wi-Fi host driver's own console chatter
DEFINES+=WHD_PRINT_DISABLE
# MQTT library event thread (receives messages, runs keep-alive). The callback
# only copies messages into a queue; 4 KB covers TLS record decryption
# (library default 6 KB, TESAIoT runs 3 KB on this board).
DEFINES+=CY_MQTT_EVENT_THREAD_STACK_SIZE=4096

VFP_SELECT=
CFLAGS+=
CXXFLAGS+=
ASFLAGS+=
LDFLAGS+=
LDLIBS+=
LINKER_SCRIPT=
PREBUILD=
POSTBUILD=

CY_APP_PATH=
CY_GETLIBS_SHARED_PATH=$(CUEE_WORKSPACE)
CY_GETLIBS_SHARED_NAME=mtb_shared

include $(CY_TOOLS_DIR)/make/start.mk
