# airtrap — Architecture

How the router actually works: components, tasks, the packet/DNS pipelines, policy storage, and the state machine. Everything here describes the code as it exists (see `components/`, `src/main.c`, `platformio.ini`).

For the feature list see [features.md](features.md). For the friendly intro see [README.md](README.md).

---

## 1. System Overview

Two network interfaces, one firewall, zero implicit trust:

```mermaid
flowchart LR
    subgraph AP["SoftAP side (192.168.77.0/24)"]
        PHONE["Phone / laptop<br>(admin UI, captive portal)"]
        TARGET["Target device<br>(TV, console, IoT)"]
    end

    subgraph ROUTER["airtrap (ESP32-C3)"]
        DNS["DNS proxy<br>UDP+TCP :53"]
        FW["IPv4 firewall<br>(lwIP input hook)"]
        NAT["NAPT<br>(ESP-IDF lwIP)"]
    end

    UP["Upstream Wi-Fi AP<br>(home router)"]
    NET["Internet"]

    PHONE & TARGET --> DNS
    PHONE & TARGET --> FW
    FW -->|"ALLOW (gate open)"| NAT --> UP --> NET
    FW -->|"DROP (gate closed /<br>policy verdict)"| X[("❌")]
    UP -.->|"only established<br>NAPT returns"| FW
    DNS -->|"FORWARD (policy-checked)"| UP
```

Key properties:

- **Offline by default.** The AP comes up at boot; the STA (upstream) side only starts when the state machine authorizes it.
- **AP-to-AP traffic stays local** even offline — target and phone can talk to each other and to the router (admin UI, DNS, mDNS) with the gate closed.
- **Upstream private ranges are never routed to.** The firewall drops RFC1918/CGNAT/loopback/link-local/multicast destinations and anything inside the STA's own subnet, isolating the home LAN from the target.
- **IPv6 is dropped on every checked path** (`FW_DROP_NON_IPV4`) — no side channel around the IPv4 rules.

---

## 2. Component Layering

`core` and `policy` contain **zero ESP/FreeRTOS/lwIP includes** and run on the host under Unity (`test/unit`, `pio test -e native`, 147 tests across 20 suites). `esp_app` is the only ESP-dependent component.

```mermaid
flowchart TD
    subgraph HOST["Host-testable (no ESP includes)"]
        subgraph CORE["components/core"]
            SM["state_machine"]
            ROUTES["http_routes<br>http_security"]
            CFG["config_schema"]
            SUBNET["subnet_check"]
            OLEDVM["oled_viewmodel<br>boot_splash / at_logo_3d"]
            EVLOG["event_log<br>switch_debounce"]
        end
        subgraph POL["components/policy"]
            CODEC["dns_codec"]
            MATCH["domain_matcher<br>ipv4_matcher"]
            FWEVAL["firewall_eval"]
            FORMAT["policy_format<br>policy_builder"]
            TABLES["ip_pin_table<br>ip_ptr_cache"]
            MDNSR["mdns_responder"]
        end
    end

    subgraph ESP["components/esp_app (ESP-IDF only)"]
        PORTAL["http_portal"]
        WIFI["wifi_ap_sta"]
        HOOKS["net_hooks<br>(lwIP IP4_INPUT hook)"]
        PROXY["dns_proxy"]
        STORE["policy_store<br>config_nvs"]
        SVC["mdns_service<br>ring_log / display / gpio"]
    end

    WEB["web/app.js<br>(admin UI)"]
    PACKS["profiles/&lt;name&gt;/<br>(weak-C-hook overrides)"]
    MAIN["src/main.c<br>app_main + ctrl_task"]

    WEB --> PORTAL
    PORTAL --> ROUTES & CFG & FORMAT
    MAIN --> SM & WIFI & PROXY & PORTAL
    HOOKS --> FWEVAL & TABLES
    PROXY --> CODEC & STORE & WIFI
    FORMAT --> MATCH
    FWEVAL --> SUBNET
    PACKS -.->|"link-time weak overrides"| ESP
```

One noted imperfection: `policy` depends on `core` for `subnet_check`/`ipv4_*` helpers (see review L13) — acceptable today, candidates for a shared minimal component later.

---

## 3. Runtime Tasks & Concurrency

| Task | Priority | Stack | Role |
|---|---|---|---|
| `ctrl_task` (main.c) | 6 | 4 KiB | Poll kill switch, consume Wi-Fi events, drive state machine, render OLED |
| httpd (ESP-IDF) | default | 8 KiB | Single-threaded admin portal; all requests serialized |
| `dns_udp` / `dns_tcp` | 4 / 3 | 6 KiB | Client DNS on `:53`, upstream forwarding |
| `dns_ptr` | 2 | 4 KiB | Async reverse-DNS verdicts for the optional PTR filter |
| `mdns_svc` | 3 | 4 KiB | mDNS responder, AP-subnet sources only |
| lwIP TCPIP thread | IDF | IDF | Runs `app_lwip_hook_ip4_input()` on **every** IPv4 packet |

Locking discipline (no unlocked mutation of shared router state exists):

```mermaid
flowchart LR
    subgraph LOCKS["Shared-state ownership"]
        SL["s_state_lock (mutex)<br>router_config_t + router_sm_t"]
        WL["s_wifi_lock (mutex)<br>Wi-Fi mode transitions"]
        CL["portMUX critical sections<br>net_hooks ctx, dns cfg snapshot,<br>policy active view, ring_log"]
        AT["C11 atomics<br>Wi-Fi status, dns mode flags,<br>cache generation"]
    end
    CTRL["ctrl_task"] --> SL
    HTTP["httpd"] --> SL
    WIFIEV["Wi-Fi event handler"] --> AT
    CTRL --> AT
    HOOK["lwIP hook"] --> CL
    DNS["dns tasks"] --> CL & AT
    HTTP --> WL
```

Rules of thumb the code follows:

- Wi-Fi events never touch the state machine directly — they set atomics that `ctrl_task` consumes (`wifi_ap_sta_take_sta_events`).
- The DNS proxy forwards with a **cache-generation guard**: if policy, mode, or connectivity changed mid-forward, the upstream answer is discarded (dns_proxy.c:136).
- `policy_view_t` pointers into flash are safe by construction: the policy partition is **mmap'd once, never unmapped**, and only the *inactive* A/B slot is ever erased.

---

## 4. Packet Firewall Pipeline

Every IPv4 packet on either netif passes `app_lwip_hook_ip4_input()` (net_hooks.c), which parses the header, snapshots the firewall context under a critical section, and calls `firewall_eval_packet()`. Verdict order below is the **exact** code order — fail-closed behavior depends on it.

```mermaid
flowchart TD
    IN["IPv4 packet in<br>(AP or STA netif)"] --> QETH{"ethertype == IPv4?"}
    QETH -->|no| DNI["FW_DROP_NON_IPV4"]
    QETH -->|yes| Q0{"dst == router AP IP<br>or AP-subnet local<br>or DHCP / mDNS carve-out?"}
    Q0 -->|"yes (downstream only)"| LOCAL["FW_ALLOW_LOCAL<br>works even offline"]
    Q0 -->|"upstream DHCP 67→68"| LOCAL
    Q0 -->|no| Q1{"gate_open &&<br>policy present?"}
    Q1 -->|no| DG["FW_DROP_GATE_CLOSED"]
    Q1 -->|yes| DIR{"direction?"}
    DIR -->|"upstream → downstream"| NAPT{"established<br>NAPT session?"}
    NAPT -->|no| DI["FW_DROP_INBOUND"]
    NAPT -->|yes| ALLOW["FW_ALLOW"]
    DIR -->|"downstream → upstream"| SPOOF{"src in AP subnet?"}
    SPOOF -->|no| DS["FW_DROP_SPOOFED_SRC"]
    SPOOF -->|yes| PRIV{"dst private/special<br>or STA subnet?"}
    PRIV -->|yes| DP["FW_DROP_PRIVATE_DST"]
    PRIV -->|no| FRAG{"non-initial<br>fragment?"}
    FRAG -->|yes| DF["FW_DROP_FRAGMENT"]
    FRAG -->|no| DOT{"dst port 853<br>(DoT/DoQ)?"}
    DOT -->|yes| DD["FW_DROP_DOT_DOQ"]
    DOT -->|no| DNSQ{"dst port 53?"}
    DNSQ -->|yes| REDIR["FW_REDIRECT_DNS<br>(dropped in net_hooks;<br>clients use DHCP DNS)"]
    DNSQ -->|no| MODE{"firewall mode?"}
    MODE -->|"ALLOWLIST"| AL{"dst in allow<br>IPs/CIDRs?"}
    AL -->|no| DA["FW_DROP_ALLOWLIST"]
    AL -->|yes| ALLOW
    MODE -->|"BLOCKLIST"| BL{"dst in block<br>IPs/CIDRs?"}
    BL -->|no| ALLOW
    BL -->|yes| PIN{"active allow-pin?"}
    PIN -->|yes| ALLOW
    PIN -->|no| DB["FW_DROP_BLOCKLIST"]
    ALLOW --> RDNS{"net_hooks (after eval):<br>downstream BLOCKLIST + PTR<br>pending/blocked?"}
    RDNS -->|yes| DB
    RDNS -->|no| FWD["forwarded by lwIP<br>(NAPT rewrites source)"]
```

Notes on the subtle bits:

- The gate check runs **before** the inbound branch, so gate-closed drops even "established" return traffic.
- `matches_established_napt` is delegated to lwIP's NAPT (net_hooks.c:203); unsolicited upstream packets have no session and are never forwarded.
- `FW_REDIRECT_DNS` is **dropped** in `net_hooks.c:239` (not DNAT-rewritten); clients reach the local resolver via the DHCP-advertised DNS server (`192.168.77.1`).
- The optional PTR filter runs in `net_hooks.c:208-233` *after* `firewall_eval_packet()` returns `FW_ALLOW` (downstream `BLOCKLIST` mode only, skipping private/special and allow-pinned IPs).
- Allow-exceptions create **bounded-TTL IP pins** at DNS answer time, so `example-cdn.com` allowed under a blocked parent domain keeps working until the pin expires.
- Non-initial fragments fail closed because their transport headers aren't available for the port-based rules.

---

## 5. DNS Decision Pipeline

`dns_decide_action()` (dns_codec.c) — again, order matters:

```mermaid
flowchart TD
    Q["Client DNS query"] --> PARSE{"parse & normalize<br>(hostile-input safe)"}
    PARSE -->|malformed| SILENT["no response"]
    PARSE -->|ok| ADMIN{"qname ==<br>admin hostname?"}
    ADMIN -->|yes| LOCA["LOCAL_A<br>(or EMPTY_NOERROR for AAAA)"]
    ADMIN -->|no| TGT{"qname == target alias<br>and target IP known?"}
    TGT -->|yes| TGTA["TARGET_A<br>(or EMPTY_NOERROR for non-A)"]
    TGT -->|no| RSVD{"suffix local /<br>localhost / arpa?"}
    RSVD -->|yes| NX1["NXDOMAIN<br>(never leaks upstream)"]
    RSVD -->|no| POL{"violates policy?<br>(longest-suffix match,<br>ties fail closed)"}
    POL -->|yes| NX2["NXDOMAIN"]
    POL -->|no| TRAIN{"Training Mode:<br>unmatched target query?"}
    TRAIN -->|yes| NX3["NXDOMAIN<br>(shown in UI for one-tap rule)"]
    TRAIN -->|no| ON{"online?"}
    ON -->|"no (target or portal OFF)"| NX4["NXDOMAIN"]
    ON -->|"no (phone/dev, portal on)"| PORTAL["PORTAL_A → gateway IP<br>(or EMPTY_NOERROR for non-A)"]
    ON -->|yes| FWD["FORWARD upstream"]
    FWD --> CHK{"response checks:<br>src/txid/cache-gen +<br>CNAME/SVCB/HTTPS policy"}
    CHK -->|policy violation| NX5["NXDOMAIN"]
    CHK -->|timeout/error| SF["SERVFAIL<br>(client retries)"]
    CHK -->|clean| ANS["answer returned;<br>allow-exceptions pinned,<br>A records marked IP_PTR_ALLOW"]
```

Training Mode is intentionally narrow: **online + BLOCKLIST + pinned target + not already policy-blocked + not explicitly allowed**. Other clients are unaffected.

---

## 6. Policy Storage & A/B Updates

A 1 MiB `policy` partition at `0x130000` holds two 512 KiB slots. Each slot: 40-byte header + payload, CRC32 over payload, generation counter with wrap-safe (RFC-style) comparison.

```
Offset  Field
0       magic 'ATRP' (profile-configurable)
4       version = 2
8       generation
12      payload_len
16      crc32(payload)
20..39  section counts + domain blob sizes
40..    block_ips | block_cidrs | allow_ips | allow_cidrs |
        block_dom_offsets | block_domains | allow_dom_offsets | allow_domains
```

Domains are stored **label-reversed, strictly sorted**, enabling O(log N) suffix lookup; validation rejects unnormalized, unsorted, or non-canonical entries before anything is activated.

```mermaid
sequenceDiagram
    participant UI as Browser / CLI
    participant P as http_portal
    participant S as policy_store
    participant F as Flash (A/B slots)
    participant N as net_hooks + dns_proxy

    UI->>P: PUT /api/policy (binary or JSON-built binary)
    P->>P: validate header / build & validate binary
    P->>S: begin_stream(total_len)
    S->>F: erase INACTIVE slot only
    P->>S: write_stream(chunks, 1 KiB)
    S->>F: write inactive slot
    P->>S: commit_stream()
    S->>S: policy_parse_and_validate(mmap readback)
    alt validation fails
        S-->>P: reject — active slot untouched
        P-->>UI: 400, previous policy retained
    else validation OK
        S->>S: swap active view (critical section)
        P->>N: refresh firewall snapshot + flush DNS caches
        P-->>UI: 200, new generation
    end
```

Power loss mid-write only damages the inactive slot; boot falls back to the previous valid slot (`policy_select_active_slot`, newest generation wins, slot A on ties).

---

## 7. Router State Machine

The gate is a **conjunction of eight conditions**: `ONLINE_FILTERED && config_valid && policy_valid && switch_on && web_internet_on && sta_configured && sta_connected && !subnet_overlap`.

```mermaid
stateDiagram-v2
    [*] --> BOOT_LOCKED
    BOOT_LOCKED --> OFFLINE_LOCAL : CONFIG_VALID
    BOOT_LOCKED --> FAULT_LOCKED : CONFIG_INVALID
    OFFLINE_LOCAL --> CONNECTING : switch ON + web ON<br>+ STA configured
    CONNECTING --> ONLINE_FILTERED : STA_CONNECTED<br>(no subnet overlap)
    CONNECTING --> FAULT_LOCKED : STA_FAILED (5 retries)<br>or SUBNET_OVERLAP
    ONLINE_FILTERED --> CONNECTING : STA_DISCONNECTED<br>(still wants online)
    CONNECTING --> OFFLINE_LOCAL : switch OFF / web OFF<br>/ STA cleared
    ONLINE_FILTERED --> OFFLINE_LOCAL : switch OFF / web OFF<br>/ STA cleared
    FAULT_LOCKED --> OFFLINE_LOCAL : fault cleared<br>(SUBNET_OK, CONFIG/POLICY_VALID,<br>switch OFF)
    OFFLINE_LOCAL --> FAULT_LOCKED : POLICY_INVALID
    ONLINE_FILTERED --> FAULT_LOCKED : POLICY_INVALID<br>/ SUBNET_OVERLAP
```

Side effects are derived, not scattered: entering `ONLINE_FILTERED` enables NAPT, leaving it disables NAPT; every transition out of online flushes DNS caches; an unexpected `STA_CONNECTED` while unauthorized triggers an immediate disconnect.

---

## 8. Build & Profile Packs

- `scripts/policy-codec.mjs` is the single shared Policy v2 binary codec used by `scripts/compile-policy.mjs`, `scripts/mock-router.mjs`, and (inlined at build time by `scripts/ui-profile-helper.mjs`) `web/app.js`.
- `profiles/<name>/` supplies `profile_config.h` (SSID/PSK/hostnames/policy magic/NVS namespace), `ui_meta.json`, `presets.json`, and optional **weak-C-hook overrides** (boot splash, idle logo, boot actions, extra HTTP routes served from `ext_data` at `0x230000`, size `0x1D0000`).
- The lwIP firewall hook is wired via `ESP_IDF_LWIP_HOOK_FILENAME="app_lwip_hooks.h"` in the root `CMakeLists.txt`.
- Verification: `npm run verify` = policy build + JS tests + native Unity tests + firmware build/size check + mock-router E2E + lint (see [features.md](features.md#verification)).

---

*Status: describes v0.1.0 as built. Open items and deferred work are tracked in [docs/BACKLOG.md](docs/BACKLOG.md).*
