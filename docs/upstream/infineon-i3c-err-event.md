# Draft issue for Infineon — `CY_I3C_CONTROLLER_ERR_EVENT` contains a status code, not an event bit

**Where to file:** GitHub issue on `Infineon/mtb-dsl-pse8xxgp`, and the same text on the Infineon Developer Community
(ModusToolbox / PSoC™ Edge forum).

---

**Title:** cy_i3c.h: `CY_I3C_CONTROLLER_ERR_EVENT` uses `CY_I3C_CONTROLLER_ERROR_CE0` (status) instead of `CY_I3C_CONTROLLER_ERROR_CE0_EVENT`, so `RD_CMPLT` is treated as an error

**Library:** mtb-dsl-pse8xxgp — found in release-v1.2.0, still present in release-v1.9.0
(`pdl/drivers/include/cy_i3c.h`, around line 509)

**Description**

```c
#define CY_I3C_CONTROLLER_ERR_EVENT  (CY_I3C_CRC_ERROR_EVENT | CY_I3C_PARITY_ERROR_EVENT | CY_I3C_FRAME_ERROR_EVENT | \
                                      CY_I3C_BROADCAST_ADDR_NACK_ERROR_EVENT | CY_I3C_ADDR_NACK_ERROR_EVENT | \
                                      CY_I3C_BUFFER_OVERFLOW_ERROR_EVENT | CY_I3C_XFER_ABORTED_ERROR_EVENT | \
                                      CY_I3C_I2C_TGT_WDATA_NACK_ERROR_EVENT | CY_I3C_CONTROLLER_ERROR_CE0 | \
                                      CY_I3C_PEC_ERROR_EVENT)
```

`CY_I3C_CONTROLLER_ERROR_CE0` is a `cy_en_i3c_status_t` value, `(CY_I3C_ID | CY_PDL_STATUS_ERROR | 6U)`, not an event
bit. Its low bits (`6U` = 0x2 | 0x4) set `CY_I3C_CONTROLLER_RD_CMPLT_EVENT` (0x2) and
`CY_I3C_CONTROLLER_WR_EARLY_TERMINATION_EVENT` (0x4) in the mask, plus several high bits from the driver ID and the
status type. The matching event bit, `CY_I3C_CONTROLLER_ERROR_CE0_EVENT` (0x00001000), is defined a few lines above
and was clearly intended.

**Effect:** an application that checks the controller callback events with the documented mask,

```c
if (events & CY_I3C_CONTROLLER_ERR_EVENT) { /* error */ }
```

treats **every successful read** (`RD_CMPLT_EVENT`) as a failure. We hit this bringing up a BMM350 magnetometer over
I3C on KIT_PSE84_AI: chip-ID reads completed correctly but were reported as errors, so the sensor never initialised.

**Proposed fix (one token):**

```diff
-  CY_I3C_I2C_TGT_WDATA_NACK_ERROR_EVENT| CY_I3C_CONTROLLER_ERROR_CE0| CY_I3C_PEC_ERROR_EVENT)
+  CY_I3C_I2C_TGT_WDATA_NACK_ERROR_EVENT| CY_I3C_CONTROLLER_ERROR_CE0_EVENT| CY_I3C_PEC_ERROR_EVENT)
```

**Workaround:** define your own mask from the individual `*_EVENT` bits (what we do in
`proj_cm33_ns/drivers/sensor_bmm350.c` of github.com/myelosoft/cuee-aiot-e84).

**Environment:** ModusToolbox 3.6, GCC 14, KIT_PSE84_AI, mtb-dsl-pse8xxgp release-v1.2.0 (checked against release-v1.9.0).
