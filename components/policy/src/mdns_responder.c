#include "mdns_responder.h"
#include "dns_codec.h"
#include "domain_matcher.h"

#include <stdio.h>
#include <string.h>

#define MDNS_TYPE_PTR  12u
#define MDNS_TYPE_TXT  16u
#define MDNS_TYPE_SRV  33u
#define MDNS_TYPE_ANY  255u
#define MDNS_QU_MASK   0x8000u
#define MDNS_FLUSH_BIT 0x8000u

static bool encode_dns_name(const char *name, uint8_t *buf, size_t cap, size_t *pos) {
    if (!name || !buf || !pos || name[0] == '\0') {
        return false;
    }
    const char *p = name;
    while (*p) {
        const char *dot = strchr(p, '.');
        size_t len = dot ? (size_t)(dot - p) : strlen(p);
        if (len == 0 || len > 63u || *pos + 1u + len >= cap) {
            return false;
        }
        buf[(*pos)++] = (uint8_t)len;
        memcpy(buf + *pos, p, len);
        *pos += len;
        if (!dot) {
            break;
        }
        p = dot + 1;
    }
    if (*pos + 1u > cap) {
        return false;
    }
    buf[(*pos)++] = 0u;
    return true;
}

static bool append_rr_a(uint8_t *buf, size_t cap, size_t *pos, const char *name, uint32_t ip, bool flush) {
    if (!encode_dns_name(name, buf, cap, pos) || *pos + 14u > cap) {
        return false;
    }
    dns_write_u16_be(buf + *pos, DNS_TYPE_A);
    dns_write_u16_be(buf + *pos + 2, (uint16_t)(DNS_CLASS_IN | (flush ? MDNS_FLUSH_BIT : 0u)));
    dns_write_u32_be(buf + *pos + 4, MDNS_DEFAULT_TTL_SEC);
    dns_write_u16_be(buf + *pos + 8, 4u);
    dns_write_u32_be(buf + *pos + 10, ip);
    *pos += 14u;
    return true;
}

static bool append_rr_ptr(uint8_t *buf, size_t cap, size_t *pos, const char *svc, const char *inst_fqdn) {
    if (!encode_dns_name(svc, buf, cap, pos) || *pos + 10u > cap) {
        return false;
    }
    size_t hdr = *pos;
    *pos += 10u;
    size_t rdata_start = *pos;
    if (!encode_dns_name(inst_fqdn, buf, cap, pos)) {
        return false;
    }
    dns_write_u16_be(buf + hdr, MDNS_TYPE_PTR);
    dns_write_u16_be(buf + hdr + 2, DNS_CLASS_IN);
    dns_write_u32_be(buf + hdr + 4, MDNS_DEFAULT_TTL_SEC);
    dns_write_u16_be(buf + hdr + 8, (uint16_t)(*pos - rdata_start));
    return true;
}

static bool append_rr_srv(uint8_t *buf,
                          size_t cap,
                          size_t *pos,
                          const char *inst_fqdn,
                          const char *host_fqdn,
                          uint16_t port) {
    if (!encode_dns_name(inst_fqdn, buf, cap, pos) || *pos + 16u > cap) {
        return false;
    }
    size_t hdr = *pos;
    *pos += 10u;
    size_t rdata_start = *pos;
    dns_write_u16_be(buf + *pos, 0u);    /* priority */
    dns_write_u16_be(buf + *pos + 2, 0u);/* weight */
    dns_write_u16_be(buf + *pos + 4, port);
    *pos += 6u;
    if (!encode_dns_name(host_fqdn, buf, cap, pos)) {
        return false;
    }
    dns_write_u16_be(buf + hdr, MDNS_TYPE_SRV);
    dns_write_u16_be(buf + hdr + 2, (uint16_t)(DNS_CLASS_IN | MDNS_FLUSH_BIT));
    dns_write_u32_be(buf + hdr + 4, MDNS_DEFAULT_TTL_SEC);
    dns_write_u16_be(buf + hdr + 8, (uint16_t)(*pos - rdata_start));
    return true;
}

static bool append_rr_txt(uint8_t *buf, size_t cap, size_t *pos, const char *inst_fqdn, const char *kv) {
    size_t kv_len = kv ? strlen(kv) : 0u;
    if (kv_len > 63u || !encode_dns_name(inst_fqdn, buf, cap, pos) || *pos + 11u + kv_len > cap) {
        return false;
    }
    dns_write_u16_be(buf + *pos, MDNS_TYPE_TXT);
    dns_write_u16_be(buf + *pos + 2, (uint16_t)(DNS_CLASS_IN | MDNS_FLUSH_BIT));
    dns_write_u32_be(buf + *pos + 4, MDNS_DEFAULT_TTL_SEC);
    dns_write_u16_be(buf + *pos + 8, (uint16_t)(1u + kv_len));
    buf[*pos + 10u] = (uint8_t)kv_len;
    if (kv_len > 0u) {
        memcpy(buf + *pos + 11u, kv, kv_len);
    }
    *pos += 11u + kv_len;
    return true;
}

static bool decode_qname(const uint8_t *msg,
                         size_t len,
                         size_t start_off,
                         char *out,
                         size_t out_size,
                         size_t *after_off) {
    size_t pos = start_off;
    size_t out_pos = 0;
    size_t jumps = 0;
    bool jumped = false;
    size_t end_pos = 0;

    while (pos < len) {
        uint8_t l = msg[pos];
        if (l == 0u) {
            if (!jumped) {
                end_pos = pos + 1u;
            }
            if (out_pos == 0u) {
                return false;
            }
            out[out_pos] = '\0';
            if (after_off) {
                *after_off = end_pos;
            }
            return true;
        }
        if ((l & 0xC0u) == 0xC0u) {
            if (pos + 1u >= len || ++jumps > 8u) {
                return false;
            }
            size_t target = ((size_t)(l & 0x3Fu) << 8) | msg[pos + 1u];
            if (target >= len || target >= pos) {
                return false;
            }
            if (!jumped) {
                end_pos = pos + 2u;
                jumped = true;
            }
            pos = target;
            continue;
        }
        if ((l & 0xC0u) != 0u || l > 63u || pos + 1u + l > len) {
            return false;
        }
        if (out_pos > 0u) {
            if (out_pos + 1u >= out_size) {
                return false;
            }
            out[out_pos++] = '.';
        }
        if (out_pos + l >= out_size) {
            return false;
        }
        memcpy(out + out_pos, msg + pos + 1u, l);
        out_pos += l;
        pos += 1u + l;
    }
    return false;
}

static bool ascii_ieq(const char *a, const char *b) {
    if (!a || !b) {
        return false;
    }
    while (*a && *b) {
        char ca = (*a >= 'A' && *a <= 'Z') ? (char)(*a + 32) : *a;
        char cb = (*b >= 'A' && *b <= 'Z') ? (char)(*b + 32) : *b;
        if (ca != cb) {
            return false;
        }
        a++;
        b++;
    }
    return *a == '\0' && *b == '\0';
}

static void init_resp_hdr(uint8_t *tx, uint16_t ancount, uint16_t arcount) {
    memset(tx, 0, DNS_HEADER_SIZE);
    dns_write_u16_be(tx + 2, 0x8400u); /* QR=1, AA=1 */
    dns_write_u16_be(tx + 6, ancount);
    dns_write_u16_be(tx + 10, arcount);
}

size_t mdns_build_announcement(const char *hostname_fqdn,
                               const char *instance_name,
                               uint32_t target_ip,
                               uint16_t http_port,
                               uint8_t *tx,
                               size_t tx_cap) {
    if (!hostname_fqdn || !tx || tx_cap < 64u || target_ip == 0u) {
        return 0u;
    }
    char inst_fqdn[96];
    const char *inst = (instance_name && instance_name[0] != '\0') ? instance_name : "airtrap";
    snprintf(inst_fqdn, sizeof(inst_fqdn), "%s._http._tcp.local", inst);

    size_t pos = DNS_HEADER_SIZE;
    if (!append_rr_a(tx, tx_cap, &pos, hostname_fqdn, target_ip, true) ||
        !append_rr_ptr(tx, tx_cap, &pos, "_http._tcp.local", inst_fqdn) ||
        !append_rr_srv(tx, tx_cap, &pos, inst_fqdn, hostname_fqdn, http_port) ||
        !append_rr_txt(tx, tx_cap, &pos, inst_fqdn, "path=/")) {
        return 0u;
    }
    init_resp_hdr(tx, 4u, 0u);
    return pos;
}

size_t mdns_handle_query(const uint8_t *rx,
                         size_t rx_len,
                         const char *hostname_fqdn,
                         const char *instance_name,
                         uint32_t target_ip,
                         uint16_t http_port,
                         uint8_t *tx,
                         size_t tx_cap,
                         bool *out_unicast) {
    if (out_unicast) {
        *out_unicast = false;
    }
    if (!rx || !tx || !hostname_fqdn || rx_len < DNS_HEADER_SIZE || tx_cap < 64u || target_ip == 0u) {
        return 0u;
    }
    uint16_t flags = dns_read_u16_be(rx + 2);
    if ((flags & 0x8000u) != 0u) {
        return 0u; /* Ignore responses (QR=1) */
    }
    uint16_t qdcount = dns_read_u16_be(rx + 4);
    if (qdcount == 0u || qdcount > 16u) {
        return 0u;
    }

    char inst_fqdn[96];
    const char *inst = (instance_name && instance_name[0] != '\0') ? instance_name : "airtrap";
    snprintf(inst_fqdn, sizeof(inst_fqdn), "%s._http._tcp.local", inst);

    bool want_host_a = false;
    bool want_ptr = false;
    bool want_srv = false;
    bool want_txt = false;
    bool any_qu = false;

    size_t pos = DNS_HEADER_SIZE;
    char qname[DOMAIN_MAX_LEN + 1u];
    for (uint16_t i = 0; i < qdcount; i++) {
        size_t after = 0;
        if (!decode_qname(rx, rx_len, pos, qname, sizeof(qname), &after) || after + 4u > rx_len) {
            return 0u;
        }
        uint16_t qtype = dns_read_u16_be(rx + after);
        uint16_t qclass_raw = dns_read_u16_be(rx + after + 2u);
        uint16_t qclass = (uint16_t)(qclass_raw & 0x7FFFu);
        bool qu = (qclass_raw & MDNS_QU_MASK) != 0u;
        pos = after + 4u;

        if (qclass != DNS_CLASS_IN && qclass != 255u) {
            continue;
        }
        if (ascii_ieq(qname, hostname_fqdn) && (qtype == DNS_TYPE_A || qtype == MDNS_TYPE_ANY)) {
            want_host_a = true;
            if (qu) any_qu = true;
        } else if (ascii_ieq(qname, "_http._tcp.local") && (qtype == MDNS_TYPE_PTR || qtype == MDNS_TYPE_ANY)) {
            want_ptr = true;
            if (qu) any_qu = true;
        } else if (ascii_ieq(qname, inst_fqdn)) {
            if (qtype == MDNS_TYPE_SRV || qtype == MDNS_TYPE_ANY) want_srv = true;
            if (qtype == MDNS_TYPE_TXT || qtype == MDNS_TYPE_ANY) want_txt = true;
            if (qu && (want_srv || want_txt)) any_qu = true;
        }
    }

    if (!want_host_a && !want_ptr && !want_srv && !want_txt) {
        return 0u;
    }

    size_t wpos = DNS_HEADER_SIZE;
    uint16_t ancount = 0u;
    uint16_t arcount = 0u;

    if (want_host_a) {
        if (!append_rr_a(tx, tx_cap, &wpos, hostname_fqdn, target_ip, true)) return 0u;
        ancount++;
    }
    if (want_ptr) {
        if (!append_rr_ptr(tx, tx_cap, &wpos, "_http._tcp.local", inst_fqdn)) return 0u;
        ancount++;
    }
    if (want_srv) {
        if (!append_rr_srv(tx, tx_cap, &wpos, inst_fqdn, hostname_fqdn, http_port)) return 0u;
        ancount++;
    }
    if (want_txt) {
        if (!append_rr_txt(tx, tx_cap, &wpos, inst_fqdn, "path=/")) return 0u;
        ancount++;
    }

    /* Additional records for service discovery so clients don't need follow-up queries */
    if (want_ptr) {
        if (!want_srv && append_rr_srv(tx, tx_cap, &wpos, inst_fqdn, hostname_fqdn, http_port)) {
            arcount++;
        }
        if (!want_txt && append_rr_txt(tx, tx_cap, &wpos, inst_fqdn, "path=/")) {
            arcount++;
        }
        if (!want_host_a && append_rr_a(tx, tx_cap, &wpos, hostname_fqdn, target_ip, true)) {
            arcount++;
        }
    } else if (want_srv && !want_host_a) {
        if (append_rr_a(tx, tx_cap, &wpos, hostname_fqdn, target_ip, true)) {
            arcount++;
        }
    }

    init_resp_hdr(tx, ancount, arcount);
    if (out_unicast) {
        *out_unicast = any_qu;
    }
    return wpos;
}
