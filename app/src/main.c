/*
 * Waveshare ESP32-S3-Zero solenoid control via Golioth LightDB State.
 *
 * LightDB State path: /solenoid  (JSON bool: true = ON, false = OFF)
 *
 * Credentials are stored in flash via Zephyr settings. Provision once
 * over the serial shell with:
 *   wifi_cred add "SSID" WPA2-PSK "password"
 *   settings set golioth/psk-id "device@project"
 *   settings set golioth/psk  "your-golioth-psk"
 *   kernel reboot cold
 */

#include <zephyr/logging/log.h>
LOG_MODULE_REGISTER(solenoid_ctrl, LOG_LEVEL_DBG);

#include <zephyr/kernel.h>
#include <zephyr/drivers/gpio.h>
#include <golioth/client.h>
#include <golioth/lightdb_state.h>
#include <samples/common/net_connect.h>
#include <samples/common/sample_credentials.h>
#include <string.h>

#define SOLENOID_NODE DT_ALIAS(solenoid)
static const struct gpio_dt_spec solenoid = GPIO_DT_SPEC_GET(SOLENOID_NODE, gpios);

struct golioth_client *client;
static K_SEM_DEFINE(connected, 0, 1);

static void on_client_event(struct golioth_client *client,
			    enum golioth_client_event event,
			    void *arg)
{
	bool is_connected = (event == GOLIOTH_CLIENT_EVENT_CONNECTED);

	if (is_connected) {
		k_sem_give(&connected);
	}
	LOG_INF("Golioth client %s", is_connected ? "connected" : "disconnected");
}

static void solenoid_handler(struct golioth_client *client,
			     enum golioth_status status,
			     const struct golioth_coap_rsp_code *coap_rsp_code,
			     const char *path,
			     const uint8_t *payload,
			     size_t payload_size,
			     void *arg)
{
	if (status != GOLIOTH_OK) {
		LOG_WRN("Failed to receive solenoid state: %d (%s)",
			status, golioth_status_to_str(status));
		return;
	}

	bool on = (payload_size >= 4 &&
		   strncmp((const char *)payload, "true", 4) == 0);

	gpio_pin_set_dt(&solenoid, on ? 1 : 0);
	LOG_INF("Solenoid -> %s", on ? "ON" : "OFF");
}

int main(void)
{
	LOG_DBG("Solenoid control start");

	if (!gpio_is_ready_dt(&solenoid)) {
		LOG_ERR("Solenoid GPIO not ready");
		return -ENODEV;
	}
	gpio_pin_configure_dt(&solenoid, GPIO_OUTPUT_INACTIVE);

	net_connect();

	const struct golioth_client_config *client_config =
		golioth_sample_credentials_get();

	client = golioth_client_create(client_config);
	golioth_client_register_event_callback(client, on_client_event, NULL);

	/* Block until Golioth connects */
	k_sem_take(&connected, K_FOREVER);

	/* Read current state immediately so the output matches the cloud on boot */
	golioth_lightdb_get_async(client, "solenoid",
				  GOLIOTH_CONTENT_TYPE_JSON,
				  solenoid_handler, NULL);

	/* Observe — called automatically whenever the cloud value changes */
	golioth_lightdb_observe_async(client, "solenoid",
				      GOLIOTH_CONTENT_TYPE_JSON,
				      solenoid_handler, NULL);

	while (true) {
		k_sleep(K_FOREVER);
	}

	return 0;
}
