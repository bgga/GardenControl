#include "gcp/eth.hpp"

#include <cstdio>
#include <mutex>

#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_eth.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_netif.h"
#include "lwip/ip4_addr.h"
#include "sdkconfig.h"

namespace gcp {

static const char* TAG = "gc.eth";
static std::mutex s_mu;
static EthStatus s_st;
static esp_netif_t* s_netif = nullptr;

static void on_eth(void*, esp_event_base_t, int32_t id, void*) {
    std::lock_guard<std::mutex> lk(s_mu);
    if (id == ETHERNET_EVENT_CONNECTED) {
        s_st.link_up = true;
        s_st.link_changes++;
        ESP_LOGI(TAG, "link up");
    } else if (id == ETHERNET_EVENT_DISCONNECTED) {
        s_st.link_up = false;
        s_st.has_ip = false;
        s_st.link_changes++;
        ESP_LOGW(TAG, "link down");
    }
}

static void on_ip(void*, esp_event_base_t, int32_t, void* data) {
    auto* ev = static_cast<ip_event_got_ip_t*>(data);
    char buf[16];
    snprintf(buf, sizeof buf, IPSTR, IP2STR(&ev->ip_info.ip));
    std::lock_guard<std::mutex> lk(s_mu);
    s_st.has_ip = true;
    s_st.ip = buf;
    ESP_LOGI(TAG, "ip %s", buf);
}

static bool parse_ip(const std::string& s, esp_ip4_addr_t& out) {
    ip4_addr_t a;
    if (s.empty() || !ip4addr_aton(s.c_str(), &a)) return false;
    out.addr = a.addr;
    return true;
}

EthStatus eth_status() {
    std::lock_guard<std::mutex> lk(s_mu);
    return s_st;
}

void eth_prefer_route() {
    if (s_netif) esp_netif_set_route_prio(s_netif, 200);
}

esp_err_t eth_start(bool dhcp, const gc::NetworkCfg* net) {
#if !CONFIG_GC_ETH_ENABLED
    (void)dhcp;
    (void)net;
    return ESP_ERR_NOT_SUPPORTED;
#else
    if (s_st.started) return ESP_OK;
    esp_err_t e = esp_netif_init();
    if (e != ESP_OK) return e;
    e = esp_event_loop_create_default();
    if (e != ESP_OK && e != ESP_ERR_INVALID_STATE) return e;
    e = gpio_install_isr_service(0);
    if (e != ESP_OK && e != ESP_ERR_INVALID_STATE) return e;

    spi_bus_config_t bus = {};
    bus.miso_io_num = CONFIG_GC_ETH_SPI_MISO_GPIO;
    bus.mosi_io_num = CONFIG_GC_ETH_SPI_MOSI_GPIO;
    bus.sclk_io_num = CONFIG_GC_ETH_SPI_SCLK_GPIO;
    bus.quadwp_io_num = -1;
    bus.quadhd_io_num = -1;
    e = spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO);
    if (e != ESP_OK) return e;

    spi_device_interface_config_t dev = {};
    dev.mode = 0;
    dev.clock_speed_hz = CONFIG_GC_ETH_SPI_MHZ * 1000 * 1000;
    dev.queue_size = 20;
    dev.spics_io_num = CONFIG_GC_ETH_SPI_CS_GPIO;

    eth_w5500_config_t wcfg = ETH_W5500_DEFAULT_CONFIG(SPI2_HOST, &dev);
    wcfg.int_gpio_num = CONFIG_GC_ETH_INT_GPIO;
    eth_mac_config_t mac_cfg = ETH_MAC_DEFAULT_CONFIG();
    eth_phy_config_t phy_cfg = ETH_PHY_DEFAULT_CONFIG();
    phy_cfg.phy_addr = 1;
    phy_cfg.reset_gpio_num = CONFIG_GC_ETH_RST_GPIO;
    esp_eth_mac_t* mac = esp_eth_mac_new_w5500(&wcfg, &mac_cfg);
    esp_eth_phy_t* phy = esp_eth_phy_new_w5500(&phy_cfg);
    if (!mac || !phy) return ESP_FAIL;
    esp_eth_config_t ecfg = ETH_DEFAULT_CONFIG(mac, phy);
    esp_eth_handle_t h = nullptr;
    e = esp_eth_driver_install(&ecfg, &h);
    if (e != ESP_OK) return e;
    // W5500 has no factory MAC: use the ESP32-S3 eFuse-derived Ethernet MAC.
    uint8_t m[6];
    esp_read_mac(m, ESP_MAC_ETH);
    esp_eth_ioctl(h, ETH_CMD_S_MAC_ADDR, m);
    char macs[18];
    snprintf(macs, sizeof macs, "%02x:%02x:%02x:%02x:%02x:%02x", m[0], m[1], m[2], m[3], m[4], m[5]);

    esp_netif_config_t ncfg = ESP_NETIF_DEFAULT_ETH();
    s_netif = esp_netif_new(&ncfg);
    if (!s_netif) return ESP_FAIL;
    if (net && !net->hostname.empty()) esp_netif_set_hostname(s_netif, net->hostname.c_str());
    e = esp_netif_attach(s_netif, esp_eth_new_netif_glue(h));
    if (e != ESP_OK) return e;
    if (!dhcp && net) {
        esp_netif_ip_info_t ip = {};
        if (!parse_ip(net->ip, ip.ip) || !parse_ip(net->netmask, ip.netmask)) return ESP_ERR_INVALID_ARG;
        parse_ip(net->gateway, ip.gw);
        esp_netif_dhcpc_stop(s_netif);
        e = esp_netif_set_ip_info(s_netif, &ip);
        if (e != ESP_OK) return e;
        esp_netif_dns_info_t dns = {};
        if (parse_ip(net->dns, dns.ip.u_addr.ip4)) {
            dns.ip.type = ESP_IPADDR_TYPE_V4;
            esp_netif_set_dns_info(s_netif, ESP_NETIF_DNS_MAIN, &dns);
        }
        std::lock_guard<std::mutex> lk(s_mu);
        s_st.has_ip = true;
        s_st.ip = net->ip;
    }
    esp_event_handler_register(ETH_EVENT, ESP_EVENT_ANY_ID, on_eth, nullptr);
    esp_event_handler_register(IP_EVENT, IP_EVENT_ETH_GOT_IP, on_ip, nullptr);
    e = esp_eth_start(h);
    if (e != ESP_OK) return e;
    std::lock_guard<std::mutex> lk(s_mu);
    s_st.started = true;
    s_st.mac = macs;
    return ESP_OK;
#endif
}

}  // namespace gcp
