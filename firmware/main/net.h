#pragma once
#include <stdbool.h>
#include <stddef.h>
#include "ui.h"

/* WiFi, chosen on the screen. Only used in standalone mode. */
void net_start(void);
void net_poll(void);  /* call about once a second */
bool net_connected(void);
bool net_has_network(void);
bool net_scanning(void);
void net_scan(void);
void net_connect(const char *ssid, const char *password);
void net_forget(void);
int net_networks(ui_network_t *out);  /* room for UI_NETWORKS */
void net_status(char *out, size_t size);

typedef struct { const char *name, *value; } header_t;

/* HTTPS only, certificate checked, redirects refused so a credential is never
 * forwarded. Returns the HTTP status, or 0 if there was no answer. *body is
 * malloc'd (free it) or NULL. A POST is sent when post is not NULL. */
int net_request(const char *url, const header_t *headers, const char *post, const char *post_type, char **body);
