/*******************************************************************************
 * cmd_router.h — command exchange with CM55 (CM33 side)
 *
 *   cmd_to_cm55()     any CM33 task may call it (serialised by a mutex)
 *   cmd_execute()     run a command locally (web server uses it for LED etc.)
 *   cmd_router_start  task that drains shm.to_cm33 (commands from the LCD)
 ******************************************************************************/
#ifndef CMD_ROUTER_H
#define CMD_ROUTER_H

#include <stdbool.h>
#include "app_shared.h"

bool cmd_router_start(void);
bool cmd_to_cm55(uint16_t id, uint16_t arg0, int32_t arg1, const char *text);
void cmd_execute(const app_cmd_t *cmd);

#endif /* CMD_ROUTER_H */
