#include "airtrap_profile.h"
#include "mdns_service.h"
#include "mdns_responder.h"
#include "subnet_check.h"

#include <string.h>
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/sockets.h"

#define MDNS_MCAST_ADDR "224.0.0.251"
#define MDNS_BUF_SIZE   512u

static const char *TAG = "mdns_svc";
static uint32_t s_ap_ip = 0;
static uint32_t s_ap_mask = 0;
static char s_hostname[CFG_HOST_MAX_LEN + 1];

static void mdns_task(void *arg) {
    (void)arg;

    int sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (sock < 0) {
        ESP_LOGE(TAG, "UDP socket failed");
        vTaskDelete(NULL);
        return;
    }

    int reuse = 1;
    setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));

    struct sockaddr_in bind_addr = { 0 };
    bind_addr.sin_family = AF_INET;
    bind_addr.sin_port = htons(MDNS_PORT);
    bind_addr.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(sock, (struct sockaddr *)&bind_addr, sizeof(bind_addr)) < 0) {
        ESP_LOGE(TAG, "Bind UDP :5353 failed");
        close(sock);
        vTaskDelete(NULL);
        return;
    }

    struct in_addr ap_in = { .s_addr = htonl(s_ap_ip) };
    struct ip_mreq mreq = { 0 };
    mreq.imr_multiaddr.s_addr = inet_addr(MDNS_MCAST_ADDR);
    mreq.imr_interface = ap_in;
    if (setsockopt(sock, IPPROTO_IP, IP_ADD_MEMBERSHIP, &mreq, sizeof(mreq)) < 0) {
        ESP_LOGW(TAG, "IP_ADD_MEMBERSHIP failed (AP-only mDNS may still answer unicast)");
    }
    setsockopt(sock, IPPROTO_IP, IP_MULTICAST_IF, &ap_in, sizeof(ap_in));
    uint8_t ttl = 255;
    setsockopt(sock, IPPROTO_IP, IP_MULTICAST_TTL, &ttl, sizeof(ttl));
    uint8_t loop = 0;
    setsockopt(sock, IPPROTO_IP, IP_MULTICAST_LOOP, &loop, sizeof(loop));

    struct sockaddr_in mcast_dst = { 0 };
    mcast_dst.sin_family = AF_INET;
    mcast_dst.sin_port = htons(MDNS_PORT);
    mcast_dst.sin_addr.s_addr = inet_addr(MDNS_MCAST_ADDR);

    uint8_t rx[MDNS_BUF_SIZE];
    uint8_t tx[MDNS_BUF_SIZE];

    /* Send unsolicited announcement once on startup */
    size_t alen = mdns_build_announcement(s_hostname, PROFILE_MDNS_INSTANCE, s_ap_ip, 80u, tx, sizeof(tx));
    if (alen > 0u) {
        sendto(sock, tx, alen, 0, (struct sockaddr *)&mcast_dst, sizeof(mcast_dst));
    }

    ESP_LOGI(TAG, "mDNS responder active for %s on AP subnet", s_hostname);

    for (;;) {
        struct sockaddr_in src = { 0 };
        socklen_t slen = sizeof(src);
        int n = recvfrom(sock, rx, sizeof(rx), 0, (struct sockaddr *)&src, &slen);
        if (n <= 0) {
            continue;
        }
        uint32_t src_ip = ntohl(src.sin_addr.s_addr);
        /* Only answer AP clients — never respond on the upstream STA Wi-Fi LAN */
        if (!ipv4_in_cidr(src_ip, s_ap_ip, s_ap_mask)) {
            continue;
        }
        bool unicast = false;
        size_t rlen = mdns_handle_query(rx, (size_t)n, s_hostname, PROFILE_MDNS_INSTANCE,
                                        s_ap_ip, 80u, tx, sizeof(tx), &unicast);
        if (rlen > 0u) {
            const struct sockaddr_in *dst = unicast ? &src : &mcast_dst;
            sendto(sock, tx, rlen, 0, (struct sockaddr *)dst, sizeof(*dst));
        }
    }
}

void mdns_service_start(const router_config_t *cfg) {
    if (!cfg) {
        return;
    }
    s_ap_ip = cfg->ap_ip;
    s_ap_mask = cfg->ap_mask;
    strncpy(s_hostname, cfg->admin_hostname[0] ? cfg->admin_hostname : PROFILE_ADMIN_HOSTNAME, CFG_HOST_MAX_LEN);
    s_hostname[CFG_HOST_MAX_LEN] = '\0';
    xTaskCreate(mdns_task, "mdns_svc", 4096, NULL, 3, NULL);
}
