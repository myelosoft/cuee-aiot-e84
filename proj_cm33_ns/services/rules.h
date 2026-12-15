/*******************************************************************************
 * rules.h — no-code automation: "IF <sensor> <op> <value> THEN <actions>"
 *
 * AIoT PSoC Edge E84 by NKR ESID CUEE
 * Copyright 2026 Dr. Natthakorn Kasamsumran (NKR), ESID Research Laboratory, Chulalongkorn University
 * SPDX-License-Identifier: Apache-2.0
 *
 * Rules run on the board every 250 ms, with or without Wi-Fi, and are saved
 * on the flash. Each rule is one line of the same "a=1&b=2" text the web API
 * uses (the web page builds it from drop-downs, nobody has to type it):
 *
 *   name=Hot&en=1&if=temp_c&op=gt&v=30&hold=5&cool=60
 *       &a1=led&a1x=i%3D0%26on%3D1&a2=toast&a2x=Hot%20{temp_c}%20C
 *       &e1=led&e1x=i%3D0%26on%3D0
 *
 *   if    variable (see rules_json() "vars": sensors, vision, time, ...)
 *   op    gt lt ge le eq ne          v  number, or text for vision_top
 *   if2/op2/v2  optional second condition: fires only when both are true
 *   hold  condition must stay true this many seconds before firing
 *   cool  minimum seconds between two firings
 *   a1/a2 actions when it fires, e1 action when the condition clears
 *   action types: led rgb toast page mqtt vision compass  (x = argument;
 *   toast and mqtt text may contain {variable} placeholders)
 ******************************************************************************/
#ifndef RULES_H
#define RULES_H

#include <stdbool.h>
#include <stddef.h>

#define RULES_MAX   (16U)

bool rules_start(void);

/* Replace all rules with `text` (one rule per line). save = write to flash.
 * Returns NULL on success, else a reason naming the bad line. */
const char *rules_set(const char *text, bool save);

/* JSON: {"rules":[... with live state ...],"vars":[...],"actions":[...]} */
size_t rules_json(char *out, size_t cap);

#endif /* RULES_H */
