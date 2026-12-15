################################################################################
# common_app.mk — locate the ModusToolbox tools
# AIoT PSoC Edge E84 by NKR ESID CUEE
# Copyright 2026 Dr. Natthakorn Kasamsumran (NKR), ESID Research Laboratory, Chulalongkorn University
# SPDX-License-Identifier: Apache-2.0
#
# The BSP (and its generated config) is validated with ModusToolbox 3.6. A
# newer Device Configurator regenerates the BSP files and the build can fail
# on changes you did not make, so 3.6 is required by default.
################################################################################
CY_WIN_HOME=$(subst \,/,$(USERPROFILE))
CY_TOOLS_PATHS ?= $(wildcard \
    $(CY_WIN_HOME)/ModusToolbox/tools_* \
    $(HOME)/ModusToolbox/tools_* \
    /Applications/ModusToolbox/tools_*)

CUEE_MTB_VERSION ?= 3.6

CY_TOOLS_DIR=$(lastword $(sort $(wildcard $(filter %tools_$(CUEE_MTB_VERSION),$(CY_TOOLS_PATHS)))))

ifeq ($(CY_TOOLS_DIR),)
$(error ModusToolbox tools_$(CUEE_MTB_VERSION) not found (searched: $(CY_TOOLS_PATHS)). \
        Install ModusToolbox 3.6, or try another with CUEE_MTB_VERSION=<x.y> at your own risk)
endif

CY_COMPILER_GCC_ARM_DIR?=
