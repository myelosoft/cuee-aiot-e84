################################################################################
# AIoT PSoC Edge E84 by NKR ESID CUEE — top-level application Makefile
#
#   proj_cm33_s   secure boot, TrustZone set-up, jumps to CM33_NS (stock)
#   proj_cm33_ns  sensors + Wi-Fi + web dashboard      (FreeRTOS + lwIP)
#   proj_cm55     LCD/touch UI + radar + mic + RGB      (FreeRTOS + LVGL 9)
#
#   make getlibs        fetch libraries into ../mtb_shared (run per project)
#   make build -j       build all three cores -> build/app_combined.hex
#   make program        flash through the on-board KitProg3
################################################################################
MTB_TYPE=APPLICATION
MTB_PROJECTS=proj_cm33_s proj_cm33_ns proj_cm55

include common_app.mk
include $(CY_TOOLS_DIR)/make/application.mk
