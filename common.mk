################################################################################
# common.mk — settings shared by proj_cm33_s, proj_cm33_ns and proj_cm55
# AIoT PSoC Edge E84 by NKR ESID CUEE
# Copyright 2026 Dr. Natthakorn Kasamsumran (NKR), ESID Research Laboratory, Chulalongkorn University
# SPDX-License-Identifier: Apache-2.0
################################################################################
MTB_TYPE=PROJECT

# The TESAIoT Dev Kit SoM is a KIT_PSE84_AI. The BSP in bsps/ is the TESAIoT
# copy (QWA309 base-board pins: pots, SW5/SW6, header I2C) with Infineon's
# stock linker scripts.
TARGET=KIT_PSE84_AI
TOOLCHAIN=GCC_ARM
CONFIG?=Release

# Post-build: add MCUboot metadata, relocate and merge the three images into
# build/app_combined.hex (unsigned CM33_S, i.e. SECURE_BOOT off).
COMBINE_SIGN_JSON?=configs/boot_with_extended_boot.json

# The ModusToolbox workspace is the folder that CONTAINS this application
# (it holds mtb_shared/ after `make getlibs`). Seen from a project folder that
# is ../.. ; override on the command line for any other layout:
#     make build CUEE_WORKSPACE=/path/to/workspace
CUEE_WORKSPACE?=../..

include ../common_app.mk
