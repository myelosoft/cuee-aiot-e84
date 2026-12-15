/*******************************************************************************
 * web_server.h — tiny HTTP/1.1 server (lwIP sockets) serving the dashboard
 * page and a JSON/REST API. One request per connection, no TLS, no auth:
 * meant for a lab / classroom network. See README for the API.
 ******************************************************************************/
#ifndef WEB_SERVER_H
#define WEB_SERVER_H

#include <stdbool.h>

bool web_server_start(void);

#endif /* WEB_SERVER_H */
