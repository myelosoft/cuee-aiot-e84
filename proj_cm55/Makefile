################################################################################
# proj_cm55 — CM55: LCD/touch UI (LVGL 9), radar, microphone, base-board I2C,
#             OV7675 camera + Ethos-U55 vision
# AIoT PSoC Edge E84 by NKR ESID CUEE
# Copyright 2026 Dr. Natthakorn Kasamsumran (NKR), ESID Research Laboratory, Chulalongkorn University
# SPDX-License-Identifier: Apache-2.0
################################################################################
include ../common.mk

APPNAME=proj_cm55
CORE=CM55
CORE_NAME=CM55_0

COMPONENTS+=FREERTOS RTOS_AWARE GFXSS
# Vision: TensorFlow Lite Micro (prebuilt, hard-float) + Ethos-U55 driver
COMPONENTS+=ML_TFLM U55 ML_INT8x8
DISABLE_COMPONENTS=

INCLUDES+=../shared/include ai app audio display io radar vision vision/camera

# Panel / touch selection used by the Infineon display + touch libraries
DEFINES+=MTB_DISPLAY_W4P3INCH_RPI MTB_CTP_FT5406 USE_KIT_PSE84_AI
DEFINES+=_BAREMETAL=0
DEFINES+=TF_LITE_STATIC_MEMORY
# Vision models linked into the CM55 image (proj_cm55/vision/models/model_<x>.c,
# made by tools/vision/pt2fw.py). Both pretrained models take ~5.3 MB of the
# 6 MB CM55 flash region; drop one to make room for a bigger model of yours.
VISION_MODELS?=cls det
ifeq ($(filter cls,$(VISION_MODELS)),)
CY_IGNORE+=vision/models/model_cls.c
endif
ifeq ($(filter det,$(VISION_MODELS)),)
CY_IGNORE+=vision/models/model_det.c
endif
# Camera prescaler (0x04 = 5 fps QVGA, measured on the board). 0x09 halves the pixel clock.
CUEE_CAM_CLKRC?=0x04
DEFINES+=CUEE_CAM_CLKRC=$(CUEE_CAM_CLKRC)
# Camera line interrupt priority (0 = highest, not masked by FreeRTOS)
CUEE_CAM_IRQ_PRIO?=0
DEFINES+=CUEE_CAM_IRQ_PRIO=$(CUEE_CAM_IRQ_PRIO)

# Radar: radar/bgt60_platform_bounded.c replaces the library's platform file
# (bounded SPI waits), so the original must not be compiled.
CY_IGNORE+=$(SEARCH_sensor-xensiv-bgt60trxx)/xensiv_bgt60trxx_edge.c

# LVGL: compile only what a software-rendered UI on PSoC Edge needs
CY_IGNORE+=$(SEARCH_lvgl)/src/draw/nxp
CY_IGNORE+=$(SEARCH_lvgl)/src/draw/renesas
CY_IGNORE+=$(SEARCH_lvgl)/src/draw/dma2d
CY_IGNORE+=$(SEARCH_lvgl)/src/draw/espressif
CY_IGNORE+=$(SEARCH_lvgl)/src/draw/eve
CY_IGNORE+=$(SEARCH_lvgl)/src/draw/nanovg
CY_IGNORE+=$(SEARCH_lvgl)/src/draw/nema_gfx
CY_IGNORE+=$(SEARCH_lvgl)/src/draw/opengles
CY_IGNORE+=$(SEARCH_lvgl)/src/draw/sdl
CY_IGNORE+=$(SEARCH_lvgl)/src/draw/vg_lite
CY_IGNORE+=$(SEARCH_lvgl)/src/draw/convert/helium
CY_IGNORE+=$(SEARCH_lvgl)/src/draw/convert/neon
CY_IGNORE+=$(SEARCH_lvgl)/src/draw/sw/blend/neon
CY_IGNORE+=$(SEARCH_lvgl)/src/draw/sw/blend/arm2d
CY_IGNORE+=$(SEARCH_lvgl)/src/draw/sw/blend/riscv_v
CY_IGNORE+=$(SEARCH_lvgl)/src/draw/sw/blend/helium
CY_IGNORE+=$(SEARCH_lvgl)/src/libs/thorvg
CY_IGNORE+=$(SEARCH_lvgl)/src/libs/FT800-FT813
CY_IGNORE+=$(SEARCH_lvgl)/src/libs/frogfs
CY_IGNORE+=$(SEARCH_lvgl)/src/libs/gltf
CY_IGNORE+=$(SEARCH_lvgl)/src/libs/gstreamer
CY_IGNORE+=$(SEARCH_lvgl)/src/libs/libwebp
CY_IGNORE+=$(SEARCH_lvgl)/src/libs/nanovg
CY_IGNORE+=$(SEARCH_lvgl)/src/libs/svg
CY_IGNORE+=$(SEARCH_lvgl)/src/libs/vg_lite_driver
CY_IGNORE+=$(SEARCH_lvgl)/src/libs/barcode
CY_IGNORE+=$(SEARCH_lvgl)/src/libs/ffmpeg
CY_IGNORE+=$(SEARCH_lvgl)/src/libs/freetype
CY_IGNORE+=$(SEARCH_lvgl)/src/libs/fsdrv
CY_IGNORE+=$(SEARCH_lvgl)/src/libs/gif
CY_IGNORE+=$(SEARCH_lvgl)/src/libs/libjpeg_turbo
CY_IGNORE+=$(SEARCH_lvgl)/src/libs/libpng
CY_IGNORE+=$(SEARCH_lvgl)/src/libs/lz4
CY_IGNORE+=$(SEARCH_lvgl)/src/libs/rlottie
CY_IGNORE+=$(SEARCH_lvgl)/src/libs/tiny_ttf
CY_IGNORE+=$(SEARCH_lvgl)/src/debugging/test
CY_IGNORE+=$(SEARCH_lvgl)/src/debugging/vg_lite_tvg
CY_IGNORE+=$(SEARCH_lvgl)/src/debugging/monkey
CY_IGNORE+=$(SEARCH_lvgl)/src/drivers
CY_IGNORE+=$(SEARCH_lvgl)/src/widgets/property
CY_IGNORE+=$(SEARCH_lvgl)/src/widgets/3dtexture
CY_IGNORE+=$(SEARCH_lvgl)/src/widgets/gif
CY_IGNORE+=$(SEARCH_lvgl)/src/widgets/lottie
CY_IGNORE+=$(SEARCH_lvgl)/src/widgets/arclabel
CY_IGNORE+=$(SEARCH_lvgl)/src/stdlib/micropython
CY_IGNORE+=$(SEARCH_lvgl)/src/stdlib/rtthread
CY_IGNORE+=$(SEARCH_lvgl)/src/stdlib/uefi
CY_IGNORE+=$(SEARCH_lvgl)/src/font/font_manager
CY_IGNORE+=$(SEARCH_lvgl)/tests
CY_IGNORE+=$(SEARCH_lvgl)/examples
CY_IGNORE+=$(SEARCH_lvgl)/demos
CY_IGNORE+=$(SEARCH_lvgl)/env_support
CY_IGNORE+=$(SEARCH_lvgl)/scripts
CY_IGNORE+=$(SEARCH_lvgl)/docs
CY_IGNORE+=$(SEARCH_lvgl)/libs

# TFLM is shipped as a hard-float library for the CM55
VFP_SELECT=hardfp
CFLAGS+=
CXXFLAGS+=
ASFLAGS+=
LDFLAGS+=-Wl,--no-warn-execstack
LDLIBS+=
LINKER_SCRIPT=
PREBUILD=
POSTBUILD=

CY_APP_PATH=
CY_GETLIBS_SHARED_PATH=$(CUEE_WORKSPACE)
CY_GETLIBS_SHARED_NAME=mtb_shared

include $(CY_TOOLS_DIR)/make/start.mk
