# ESP32-S3-Zero + Zephyr + Golioth Solenoid Control

Control a solenoid over the cloud using a Waveshare ESP32-S3-Zero, Zephyr RTOS,
and Golioth LightDB State.

---

## Architecture Overview

```
Golioth Cloud
     |
  (CoAP/DTLS over WiFi)
     |
ESP32-S3-Zero (Zephyr)
     |
  GPIO pin --> MOSFET/Relay --> Solenoid
```

---

## Phase 1 — Prerequisites ✅ COMPLETE

### Installed versions

| Tool | Version | Location |
|------|---------|----------|
| Python | 3.11.9 | system |
| CMake | 4.1.0 | system |
| Ninja | 1.13.1 | system |
| west | 1.4.0 | system |
| Zephyr SDK | 0.17.4 | `C:\Users\Brian\zephyr-sdk-0.17.4` |
| `xtensa-espressif_esp32s3_zephyr-elf` | (in SDK) | already present |

### Workspace layout

```
C:\Users\Brian\esp32_s3_zero\       ← west workspace root
  .west\
  ESP32_S3_Zero\                    ← this repo (manifest)
  zephyr\                           ← v4.2.1
  modules\
    lib\
      golioth-firmware-sdk\         ← v0.22.0
      picolibc\
      zcbor\
    hal\
      cmsis_6\
      espressif\
    crypto\
      mbedtls\
    fs\
      littlefs\
  bootloader\
    mcuboot\
```

### west.yml (already created)

Uses `golioth-firmware-sdk v0.22.0` which pins Zephyr v4.2.1.
ESP32-S3 is a continuously verified board for this SDK release.

### Setup commands (already run)

```powershell
# From C:\Users\Brian\esp32_s3_zero\
west update
pip install --trusted-host pypi.org --trusted-host files.pythonhosted.org --user -r zephyr/scripts/requirements.txt
west zephyr-export
```

---

## Phase 2 — Board Support for ESP32-S3-Zero

The Waveshare ESP32-S3-Zero is not an upstream Zephyr board, but it is built
on the ESP32-S3 SoC which Zephyr supports via `esp32s3_devkitm`.

### 2.1 Check Upstream Support

```powershell
ls C:\Users\Brian\esp32_s3_zero\zephyr\boards\espressif\
```

Look for `esp32s3_devkitm` — this is the closest upstream match.

### 2.2 Create a Custom Board Definition (recommended)

Create a minimal board definition that inherits from the upstream ESP32-S3
support but sets correct flash/PSRAM sizes for the Zero (4 MB flash, no PSRAM
on the base variant).

Directory layout inside this repo:

```
boards/
  waveshare_esp32s3_zero/
    board.cmake
    board.yml
    Kconfig.board
    Kconfig.defconfig
    waveshare_esp32s3_zero.yaml
    waveshare_esp32s3_zero_defconfig
    waveshare_esp32s3_zero.dts
```

#### `waveshare_esp32s3_zero.dts` (key sections)

```dts
/dts-v1/;
#include <espressif/esp32s3/esp32s3_fn8.dtsi>
#include "waveshare_esp32s3_zero-pinctrl.dtsi"

/ {
    model = "Waveshare ESP32-S3-Zero";
    compatible = "waveshare,esp32s3-zero";

    chosen {
        zephyr,sram    = &sram0;
        zephyr,flash   = &flash0;
        zephyr,console = &uart0;
    };

    /* Solenoid control alias — wire to your chosen GPIO */
    solenoid_ctrl: solenoid-ctrl {
        compatible = "gpio-leds";
        solenoid {
            gpios = <&gpio0 8 GPIO_ACTIVE_HIGH>;  /* change pin as needed */
            label = "Solenoid";
        };
    };

    aliases {
        solenoid = &solenoid_ctrl;
    };
};

&flash0 {
    reg = <0x0 DT_SIZE_M(4)>;
    partitions {
        compatible = "fixed-partitions";
        #address-cells = <1>;
        #size-cells    = <1>;
        boot_partition:  partition@0      { reg = <0x000000 0x10000>; };
        slot0_partition: partition@10000  { reg = <0x010000 0x180000>; };
        slot1_partition: partition@190000 { reg = <0x190000 0x180000>; };
        storage_partition: partition@310000 { reg = <0x310000 0xF0000>; };
    };
};
```

---

## Phase 3 — Project Setup

### 3.1 Repo Layout

```
ESP32_S3_Zero/
  CMakeLists.txt
  prj.conf
  boards/
    waveshare_esp32s3_zero/          <- custom board (Phase 2)
  app/
    src/
      main.c
  west.yml
```

### 3.2 `west.yml`

```yaml
manifest:
  remotes:
    - name: zephyrproject-rtos
      url-base: https://github.com/zephyrproject-rtos
    - name: golioth
      url-base: https://github.com/golioth

  projects:
    - name: zephyr
      remote: zephyrproject-rtos
      revision: v3.7.0           # pin to a stable release
      import: true

    - name: golioth-zephyr-sdk
      remote: golioth
      repo-path: golioth-zephyr-sdk
      revision: main
      path: modules/lib/golioth-zephyr-sdk
      import: true

  self:
    path: ESP32_S3_Zero
```

Run `west update` after editing this file.

---

## Phase 4 — Zephyr Configuration

### 4.1 `prj.conf`

```kconfig
# Networking
CONFIG_WIFI=y
CONFIG_NET_L2_WIFI_MGMT=y
CONFIG_ESP32_WIFI=y
CONFIG_NET_IPV4=y
CONFIG_NET_IPV6=n
CONFIG_NET_DHCPV4=y
CONFIG_DNS_RESOLVER=y
CONFIG_NETWORKING=y
CONFIG_NET_SOCKETS=y
CONFIG_NET_SOCKETS_POSIX_NAMES=y

# TLS (required by Golioth CoAP/DTLS)
CONFIG_MBEDTLS=y
CONFIG_MBEDTLS_BUILTIN=y
CONFIG_NET_SECURITY_MBEDTLS=y
CONFIG_MBEDTLS_ENTROPY_ENABLED=y
CONFIG_MBEDTLS_KEY_EXCHANGE_PSK_ENABLED=y

# Golioth
CONFIG_GOLIOTH=y
CONFIG_GOLIOTH_LIGHTDB_STATE=y
CONFIG_GOLIOTH_COAP_HOST_URI="coaps://coap.golioth.io"

# GPIO
CONFIG_GPIO=y

# Logging
CONFIG_LOG=y
CONFIG_LOG_DEFAULT_LEVEL=3

# Heap / Stack
CONFIG_HEAP_MEM_POOL_SIZE=32768
CONFIG_MAIN_STACK_SIZE=4096
```

### 4.2 WiFi & Golioth Credentials

**Do not hard-code credentials in source.** Use one of:

**Option A — `autoconf.h` (dev only)**

```c
// app/src/autoconf.h  (add to .gitignore)
#define CONFIG_GOLIOTH_SAMPLE_WIFI_SSID    "your-ssid"
#define CONFIG_GOLIOTH_SAMPLE_WIFI_PSK     "your-wifi-password"
#define CONFIG_GOLIOTH_SAMPLE_PSK_ID       "your-device@your-project"
#define CONFIG_GOLIOTH_SAMPLE_PSK          "your-golioth-psk"
```

**Option B — `prj.conf` Kconfig (simple but in plaintext)**

```kconfig
CONFIG_GOLIOTH_SAMPLE_WIFI_SSID="your-ssid"
CONFIG_GOLIOTH_SAMPLE_WIFI_PSK="your-password"
CONFIG_GOLIOTH_SAMPLE_PSK_ID="deviceid@projectid"
CONFIG_GOLIOTH_SAMPLE_PSK="golioth-psk-secret"
```

---

## Phase 5 — Application Code

### 5.1 `CMakeLists.txt`

```cmake
cmake_minimum_required(VERSION 3.20)
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(solenoid_control)
target_sources(app PRIVATE app/src/main.c)
```

### 5.2 `app/src/main.c`

```c
#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/logging/log.h>
#include <golioth/client.h>
#include <golioth/lightdb_state.h>
#include <samples/common/net_connect.h>
#include <samples/common/sample_credentials.h>

LOG_MODULE_REGISTER(solenoid, LOG_LEVEL_DBG);

#define SOLENOID_NODE DT_ALIAS(solenoid)
static const struct gpio_dt_spec solenoid = GPIO_DT_SPEC_GET(SOLENOID_NODE, gpios);

/* Golioth LightDB State path the cloud writes to */
#define SOLENOID_STATE_PATH "solenoid"

static void solenoid_state_handler(struct golioth_client *client,
                                   const struct golioth_response *response,
                                   const char *path,
                                   const uint8_t *payload,
                                   size_t payload_size,
                                   void *arg)
{
    if (response->status != GOLIOTH_OK) {
        LOG_ERR("Solenoid state fetch failed: %d", response->status);
        return;
    }

    /* Payload is a JSON bool: true or false */
    bool on = (payload_size >= 4 && strncmp((char *)payload, "true", 4) == 0);
    gpio_pin_set_dt(&solenoid, on ? 1 : 0);
    LOG_INF("Solenoid -> %s", on ? "ON" : "OFF");
}

int main(void)
{
    /* GPIO init */
    if (!gpio_is_ready_dt(&solenoid)) {
        LOG_ERR("Solenoid GPIO not ready");
        return -ENODEV;
    }
    gpio_pin_configure_dt(&solenoid, GPIO_OUTPUT_INACTIVE);

    /* Network */
    net_connect();

    /* Golioth client */
    const struct golioth_client_config *config = golioth_sample_credentials_get();
    struct golioth_client *client = golioth_client_create(config);

    /* Observe LightDB State — called whenever cloud value changes */
    golioth_lightdb_observe_async(client,
                                  SOLENOID_STATE_PATH,
                                  GOLIOTH_CONTENT_TYPE_JSON,
                                  solenoid_state_handler,
                                  NULL);

    /* Also do an initial read so state is applied on boot */
    golioth_lightdb_get_async(client,
                              SOLENOID_STATE_PATH,
                              GOLIOTH_CONTENT_TYPE_JSON,
                              solenoid_state_handler,
                              NULL);

    while (1) {
        k_sleep(K_FOREVER);
    }
    return 0;
}
```

---

## Phase 6 — Hardware Wiring

**Solenoids draw far more current (100 mA – 1 A) than a GPIO pin can source (~40 mA max).**
Use a driver circuit between the GPIO pin and the solenoid.

### Recommended: N-Channel MOSFET (e.g., IRLZ44N or 2N7000)

```
ESP32-S3 GPIO8 ---[330Ω]--- MOSFET Gate
                             MOSFET Source --- GND
                             MOSFET Drain --- Solenoid (-)
                                              Solenoid (+) --- 12V supply
                             Flyback diode across solenoid terminals
                             (cathode to +, anode to -)
```

- Use a logic-level MOSFET (Vgs(th) < 3.3 V) so the ESP32-S3's 3.3 V GPIO fully drives it.
- The flyback (freewheeling) diode is **mandatory** to protect against the back-EMF spike when the solenoid turns off.
- Separate GND is acceptable as long as both GNDs are tied together.

### Alternative: Relay Module

A 3.3 V-compatible relay module (e.g., SRD-05VDC with 3.3 V trigger) works but
adds mechanical latency and wear. Suitable for infrequent switching.

---

## Phase 7 — Golioth Cloud Setup

1. Create a free account at https://console.golioth.io
2. Create a **Project**.
3. Add a **Device** and note the **Device Name**.
4. Under the device, create **PSK Credentials** — copy the PSK ID and PSK secret into your config.
5. In the Golioth console, navigate to **LightDB State** for the device.
6. Set the initial value:
   ```json
   { "solenoid": false }
   ```
7. To toggle the solenoid, update the value in the console or via the REST API:
   ```
   PUT https://api.golioth.io/v1/projects/<project>/devices/<device>/data/solenoid
   Body: true
   ```
   or use the Golioth CLI:
   ```bash
   goliothctl lightdb set <device> /solenoid -b "true"
   ```

---

## Phase 8 — Build and Flash

```powershell
# From the workspace root (C:\zephyrproject)
west build -b waveshare_esp32s3_zero ESP32_S3_Zero --pristine

# Put the board in download mode:
#   Hold BOOT button, press RESET, release RESET, release BOOT
west flash
```

Monitor serial output:

```powershell
west espressif monitor
# or
python -m serial.tools.miniterm COMx 115200
```

---

## Phase 9 — Testing

| Step | Action | Expected |
|------|---------|----------|
| 1 | Power board, watch serial | WiFi connects, Golioth connects |
| 2 | Set LightDB `solenoid = true` in console | Serial logs "Solenoid -> ON", solenoid energizes |
| 3 | Set LightDB `solenoid = false` | Serial logs "Solenoid -> OFF", solenoid de-energizes |
| 4 | Power-cycle board | Solenoid state restored from initial LightDB read on boot |

---

## Phase 10 — Next Steps (optional)

- **OTA firmware updates** via Golioth DFU — add `CONFIG_GOLIOTH_FW_UPDATE=y`
- **Logging to Golioth** — add `CONFIG_GOLIOTH_STREAM=y` and `CONFIG_LOG_BACKEND_GOLIOTH=y`
- **Status reporting** — publish solenoid state back to LightDB so the console reflects real state
- **RPC alternative** — use Golioth RPC (`CONFIG_GOLIOTH_RPC=y`) instead of LightDB State for
  fire-and-forget commands that don't need persistent state

---

## Key Resources

| Resource | URL |
|----------|-----|
| Zephyr Getting Started | https://docs.zephyrproject.org/latest/develop/getting_started/ |
| Zephyr ESP32-S3 support | https://docs.zephyrproject.org/latest/boards/espressif/esp32s3_devkitm/ |
| Golioth Zephyr SDK | https://github.com/golioth/golioth-zephyr-sdk |
| Golioth LightDB State docs | https://docs.golioth.io/device-management/lightdb/ |
| Golioth Console | https://console.golioth.io |
| Waveshare ESP32-S3-Zero schematic | https://www.waveshare.com/wiki/ESP32-S3-Zero |
