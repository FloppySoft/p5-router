#ifndef POLICY_MDNS_RESPONDER_H
#define POLICY_MDNS_RESPONDER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define MDNS_DEFAULT_TTL_SEC 120u
#define MDNS_PORT            5353u

/*
 * Builds a minimal RFC 6762 mDNS response for:
 *   - `A` / `ANY` queries matching `hostname_fqdn` (e.g. "router.local")
 *   - `PTR` queries matching "_http._tcp.local" (advertising PTR + SRV + TXT + A)
 *   - `SRV` / `TXT` queries matching "<instance_name>._http._tcp.local"
 *
 * Returns response length in bytes, or 0 when the packet is invalid, a response,
 * or does not ask for a record owned by this router (never spoofs other names).
 * Sets *out_unicast = true when the query's RFC 6762 QU bit (0x8000) is set.
 */
size_t mdns_handle_query(const uint8_t *rx,
                         size_t rx_len,
                         const char *hostname_fqdn,
                         const char *instance_name,
                         uint32_t target_ip,
                         uint16_t http_port,
                         uint8_t *tx,
                         size_t tx_cap,
                         bool *out_unicast);

/*
 * Builds an unsolicited mDNS announcement packet (router.local A + _http._tcp.local
 * PTR/SRV/TXT) suitable for sending to 224.0.0.251:5353 on AP startup.
 */
size_t mdns_build_announcement(const char *hostname_fqdn,
                               const char *instance_name,
                               uint32_t target_ip,
                               uint16_t http_port,
                               uint8_t *tx,
                               size_t tx_cap);

#endif /* POLICY_MDNS_RESPONDER_H */
