/* The radio of Trio: a Wi-Fi network of its own, and a page that shows the
 * results and fetches files.
 *
 * It only carries lines of text between the page and the counting processor,
 * which decides what is allowed. It knows no commands, keeps nothing, and has
 * no way to the lasers.
 *
 * Its own words on the serial line: "hello" until the password comes, "ready"
 * when the network is there, "joined" and "left" when the first page opens and
 * the last one closes. */
#include "driver/uart.h"
#include "esp_event.h"
#include "esp_http_server.h"
#include "esp_netif.h"
#include "esp_system.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <string.h>

#define NETWORK "OpenOPC-Trio"
#define ADDRESS "http://192.168.4.1" /* ESP-IDF's default for an access point */
#define LINE UART_NUM_0        /* pins 11 and 12 of the module */
#define BAUD 460800
#define LONGEST 2400           /* a line from the counting processor */
#define COMMAND 63             /* a line to it */
#define PAGES 4
#define SOCKETS 7

static httpd_handle_t server;

static void say(const char *text, size_t n) { uart_write_bytes(LINE, text, n); }

/* The next whole line without its end, or NULL if none came in this time.
 * Lines that are too long are left out. */
static const char *next_line(int wait_ms)
{
    static char line[LONGEST + 1];
    static size_t n;
    char c;
    while (uart_read_bytes(LINE, &c, 1, pdMS_TO_TICKS(wait_ms)) == 1) {
        if (c == '\r')
            continue;
        if (c != '\n') {
            if (n < LONGEST)
                line[n] = c;
            n += n <= LONGEST;
            continue;
        }
        size_t had = n;
        n = 0;
        if (had && had <= LONGEST) {
            line[had] = 0;
            return line;
        }
    }
    return NULL;
}

/* ---- the page ---- */

extern const char page_start[] asm("_binary_page_html_start"), page_end[] asm("_binary_page_html_end");

static esp_err_t send_page(httpd_req_t *req)
{
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    httpd_resp_set_hdr(req, "X-Frame-Options", "DENY");
    return httpd_resp_send(req, page_start, page_end - page_start - 1);
}

/* Another web page that is open on the same phone must not give commands. The
 * browser says which page asks. */
static esp_err_t own_page_only(httpd_req_t *req)
{
    char origin[sizeof ADDRESS + 1];
    if (httpd_req_get_hdr_value_str(req, "Origin", origin, sizeof origin) == ESP_OK && !strcmp(origin, ADDRESS))
        return ESP_OK;
    httpd_resp_send_err(req, HTTPD_403_FORBIDDEN, NULL);
    return ESP_FAIL;
}

static esp_err_t from_page(httpd_req_t *req)
{
    char text[COMMAND + 2];
    httpd_ws_frame_t frame = {.type = HTTPD_WS_TYPE_TEXT};
    if (req->method == HTTP_GET) /* it has just been opened */
        return ESP_OK;
    if (httpd_ws_recv_frame(req, &frame, 0) != ESP_OK || frame.len > COMMAND)
        return ESP_FAIL;       /* closes it */
    frame.payload = (uint8_t *)text;
    if (frame.len && httpd_ws_recv_frame(req, &frame, COMMAND) != ESP_OK)
        return ESP_FAIL;
    if (!frame.len || frame.type != HTTPD_WS_TYPE_TEXT)
        return ESP_OK;
    for (size_t i = 0; i < frame.len; i++)
        if (text[i] < ' ' || text[i] > '~') /* one line only, and none of our own words */
            return ESP_OK;
    static const char *const own[] = {"hello", "ready", "joined", "left"};
    text[frame.len] = 0;
    for (int i = 0; i < 4; i++)
        if (!strcmp(text, own[i]))
            return ESP_OK;
    text[frame.len] = '\n';
    say(text, frame.len + 1);
    return ESP_OK;
}

static int pages(int fds[SOCKETS])
{
    size_t n = SOCKETS;
    int open = 0;
    if (httpd_get_client_list(server, &n, fds) != ESP_OK)
        return 0;
    for (size_t i = 0; i < n; i++)
        if (httpd_ws_get_fd_info(server, fds[i]) == HTTPD_WS_CLIENT_WEBSOCKET)
            fds[open++] = fds[i];
    return open;
}

static void to_pages(const char *line)
{
    int fds[SOCKETS], n = pages(fds);
    httpd_ws_frame_t frame = {.type = HTTPD_WS_TYPE_TEXT, .payload = (uint8_t *)line, .len = strlen(line)};
    for (int i = 0; i < n; i++)
        if (httpd_ws_send_data(server, fds[i], &frame) != ESP_OK)
            httpd_sess_trigger_close(server, fds[i]); /* out of reach */
}

/* ---- start ---- */

static void start_network(const char *password)
{
    wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
    wifi_config_t c = {.ap = {.ssid = NETWORK, .ssid_len = sizeof NETWORK - 1, .channel = 6, .max_connection = PAGES,
                              .authmode = WIFI_AUTH_WPA2_WPA3_PSK, .pmf_cfg = {.capable = true}}};
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_ap();
    ESP_ERROR_CHECK(esp_wifi_init(&init));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_AP));
    strlcpy((char *)c.ap.password, password, sizeof c.ap.password);
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &c));
    ESP_ERROR_CHECK(esp_wifi_start());
}

static void start_server(void)
{
    httpd_config_t c = HTTPD_DEFAULT_CONFIG();
    c.max_open_sockets = SOCKETS;
    c.lru_purge_enable = true;
    c.send_wait_timeout = 2;
    static const httpd_uri_t page = {.uri = "/", .method = HTTP_GET, .handler = send_page};
    static const httpd_uri_t live = {.uri = "/live", .method = HTTP_GET, .handler = from_page, .is_websocket = true,
                                     .ws_pre_handshake_cb = own_page_only};
    ESP_ERROR_CHECK(httpd_start(&server, &c));
    ESP_ERROR_CHECK(httpd_register_uri_handler(server, &page));
    ESP_ERROR_CHECK(httpd_register_uri_handler(server, &live));
}

/* An error here restarts the chip, which says "hello" again. */
void app_main(void)
{
    const uart_config_t c = {.baud_rate = BAUD, .data_bits = UART_DATA_8_BITS, .parity = UART_PARITY_DISABLE,
                             .stop_bits = UART_STOP_BITS_1, .source_clk = UART_SCLK_DEFAULT};
    ESP_ERROR_CHECK(uart_driver_install(LINE, 32768, 1024, 0, NULL, 0));
    ESP_ERROR_CHECK(uart_param_config(LINE, &c));
    ESP_ERROR_CHECK(uart_set_pin(LINE, 21, 20, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));

    const char *line;
    do {
        say("\nhello\n", 7);
        line = next_line(1000);
    } while (!line || strncmp(line, "password ", 9));
    start_network(line + 9);
    start_server();
    say("ready\n", 6);

    bool joined = false;
    for (;;) {
        int fds[SOCKETS];
        line = next_line(200);
        if (line)
            to_pages(line);
        if ((pages(fds) > 0) != joined) {
            joined = !joined;
            say(joined ? "joined\n" : "left\n", joined ? 7 : 5);
        }
    }
}
