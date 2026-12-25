// En el modo canciones sirve la web de canciones; en el controlador, una página provisional.
#include "web.h"

#include "esp_http_server.h"
#include "esp_log.h"
#include "openrig_mode.h"

static const char* TAG = "web";
static httpd_handle_t server;

static esp_err_t root_handler(httpd_req_t* request)
{
    httpd_resp_set_type(request, "text/html; charset=utf-8");
    return httpd_resp_sendstr(request,
        "<!doctype html><meta name=viewport content='width=device-width'>"
        "<h1>OpenEX | RIG</h1><p>WiFi is working. The song page is not here yet.</p>");
}

void web_start(void)
{
    const httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    const httpd_uri_t root = { .uri = "/", .method = HTTP_GET, .handler = root_handler };

    if (openrig_mode_get() == OPENRIG_MODE_SONGS)
    {
        songs_web_start();
        return;
    }
    if (server != NULL)
        return;
    if (httpd_start(&server, &config) != ESP_OK)
    {
        ESP_LOGE(TAG, "Web server did not start");
        server = NULL;
        return;
    }
    httpd_register_uri_handler(server, &root);
}

void web_stop(void)
{
    songs_web_stop();
    if (server != NULL)
    {
        httpd_stop(server);
        server = NULL;
    }
}
