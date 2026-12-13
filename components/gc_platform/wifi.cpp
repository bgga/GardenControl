// Wi-Fi station (ADR-033). Runs beside or instead of Ethernet; never touches outputs.
#include "gcp/wifi.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <mutex>

#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "sdkconfig.h"

namespace gcp {

static const char* TAG = "gc.wifi";
static std::mutex s_mu;
static WifiStatus s_st;
static esp_netif_t* s_netif = nullptr;
static esp_timer_handle_t s_retry = nullptr;
static uint32_t s_backoff_ms = 1000;

static void retry_cb(void*) { esp_wifi_connect(); }

static void on_wifi(void*, esp_event_base_t, int32_t id, void* data) {
    if (id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
    } else if (id == WIFI_EVENT_STA_CONNECTED) {
        wifi_ap_record_t ap = {};
        std::lock_guard<std::mutex> lk(s_mu);
        s_st.connected = true;
        if (esp_wifi_sta_get_ap_info(&ap) == ESP_OK) {
            s_st.rssi = ap.rssi;
            s_st.channel = ap.primary;
        }
        s_backoff_ms = 1000;
        ESP_LOGI(TAG, "associated (channel %u, rssi %d dBm)", s_st.channel, s_st.rssi);
    } else if (id == WIFI_EVENT_STA_DISCONNECTED) {
        const auto* d = static_cast<const wifi_event_sta_disconnected_t*>(data);
        uint32_t wait;
        {
            std::lock_guard<std::mutex> lk(s_mu);
            s_st.connected = false;
            s_st.has_ip = false;
            s_st.ip.clear();
            s_st.last_reason = d ? d->reason : 0;
            ++s_st.reconnects;
            wait = s_backoff_ms;
            s_backoff_ms = std::min<uint32_t>(s_backoff_ms * 2, 60000);
        }
        ESP_LOGW(TAG, "disconnected (reason %u), retry in %u ms", d ? d->reason : 0, static_cast<unsigned>(wait));
        if (s_retry) esp_timer_start_once(s_retry, static_cast<uint64_t>(wait) * 1000);
    }
}

static void on_ip(void*, esp_event_base_t, int32_t id, void* data) {
    if (id != IP_EVENT_STA_GOT_IP) return;
    const auto* e = static_cast<const ip_event_got_ip_t*>(data);
    char buf[16];
    snprintf(buf, sizeof buf, IPSTR, IP2STR(&e->ip_info.ip));
    std::lock_guard<std::mutex> lk(s_mu);
    s_st.has_ip = true;
    s_st.ip = buf;
    ESP_LOGI(TAG, "ip %s", buf);
}

esp_err_t wifi_start(const std::string& ssid, const std::string& password, const std::string& hostname) {
    if (s_st.started) return ESP_OK;
    if (ssid.empty() || ssid.size() > 32) return ESP_ERR_INVALID_ARG;
    if (password.size() < 8 || password.size() > 64) return ESP_ERR_INVALID_ARG;  // no open networks
    esp_err_t e = esp_netif_init();
    if (e != ESP_OK && e != ESP_ERR_INVALID_STATE) return e;
    e = esp_event_loop_create_default();
    if (e != ESP_OK && e != ESP_ERR_INVALID_STATE) return e;
    s_netif = esp_netif_create_default_wifi_sta();
    if (!s_netif) return ESP_FAIL;
    if (!hostname.empty()) esp_netif_set_hostname(s_netif, hostname.c_str());
    wifi_init_config_t ic = WIFI_INIT_CONFIG_DEFAULT();
    e = esp_wifi_init(&ic);
    if (e != ESP_OK) return e;
    // Credentials live in GardenControl's own NVS keys; the Wi-Fi driver must not keep another copy.
    esp_wifi_set_storage(WIFI_STORAGE_RAM);
    esp_wifi_set_country_code(CONFIG_GC_WIFI_COUNTRY, true);
    esp_timer_create_args_t ta = {};
    ta.callback = retry_cb;
    ta.name = "gc_wifi_retry";
    esp_timer_create(&ta, &s_retry);
    esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_wifi, nullptr);
    esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_ip, nullptr);

    wifi_config_t wc = {};
    std::memcpy(wc.sta.ssid, ssid.data(), ssid.size());
    std::memcpy(wc.sta.password, password.data(), password.size());
    wc.sta.threshold.authmode = WIFI_AUTH_WPA2_PSK;  // WPA2 or better; WPA/WEP/open refused
    wc.sta.pmf_cfg.capable = true;
    wc.sta.pmf_cfg.required = false;
    wc.sta.sae_pwe_h2e = WPA3_SAE_PWE_BOTH;
    wc.sta.scan_method = WIFI_ALL_CHANNEL_SCAN;
    wc.sta.sort_method = WIFI_CONNECT_AP_BY_SIGNAL;
    e = esp_wifi_set_mode(WIFI_MODE_STA);
    if (e == ESP_OK) e = esp_wifi_set_config(WIFI_IF_STA, &wc);
    std::memset(&wc, 0, sizeof wc);
    if (e == ESP_OK) e = esp_wifi_start();
    if (e != ESP_OK) return e;
    std::lock_guard<std::mutex> lk(s_mu);
    s_st.started = true;
    s_st.ssid = ssid;
    return ESP_OK;
}

WifiStatus wifi_status() {
    WifiStatus st;
    {
        std::lock_guard<std::mutex> lk(s_mu);
        st = s_st;
    }
    wifi_ap_record_t ap = {};
    if (st.connected && esp_wifi_sta_get_ap_info(&ap) == ESP_OK) st.rssi = ap.rssi;
    return st;
}

}  // namespace gcp
