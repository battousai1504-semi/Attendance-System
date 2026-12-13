#pragma once

/* HTTP handlers of the setup page, and their side of portal.c's mailbox. */

#include "esp_http_server.h"
#include "portal/portal.h"

esp_err_t api_register(httpd_handle_t server, const portal_config_t *config);

void api_note_use(void);
void api_request_capture(uint16_t student_id, bool force);
void api_cancel_capture(void);
capture_status_t api_capture_status(void);
void api_request_finish(void);
