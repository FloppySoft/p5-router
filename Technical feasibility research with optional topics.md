# Technical feasibility report: ESP32-C3 offline AP and filtered Wi-Fi gateway

## Executive summary

UNVERIFIED — Engineering verdict: the project is feasible as an experimental two-client offline access point and a modest IPv4 filtering gateway. It is not yet justified as a dependable PS5 Remote Play access point, a universal Android offline-retention solution, or an enforceable whole-domain firewall against clients using arbitrary encrypted resolution.

The most important distinctions are:

| Requirement | Assessment |
|---|---|
| Offline WPA2 network for a phone and PS5 | VERIFIED — ESP32-C3 SoftAP capabilities support the network architecture. Actual PS5/phone interoperability remains a hardware test.  [docs.espressif](https://docs.espressif.com/projects/esp-idf/en/v5.4.4/esp32c3/api-guides/wifi.html) |
| Simultaneous home-Wi-Fi uplink and separate downstream SSID | VERIFIED — AP+STA and IPv4 NAPT are supported. Both Wi-Fi interfaces must use the same channel.  [docs.espressif](https://docs.espressif.com/projects/esp-idf/en/v5.4.4/esp32c3/api-guides/wifi.html) |
| Exactly two authorized devices | VERIFIED — A two-station cap is available; identifying the two devices requires additional admission policy. The reference router implements MAC-based “known clients” admission, but this is not strong device authentication.  [docs.espressif](https://docs.espressif.com/projects/arduino-esp32/en/latest/libraries/wifi.html) |
| IP/CIDR blocklist | VERIFIED — Existing router firmware implements stateless IPv4 ACLs. Its documented default is permissive, and non-IPv4 traffic bypasses those ACLs. It must not be used unchanged as a fail-closed security boundary.  [github](https://github.com/martin-ger/esp32_nat_router/wiki/Firewall) |
| Whole-domain blocking, including subdomains | UNVERIFIED — Feasible for DNS transactions handled by the local resolver. Not universally enforceable while allowing unrestricted encrypted internet traffic. |
| Keep arbitrary Android phones usable offline using catch-all DNS plus HTTP 204 | UNVERIFIED — An experiment, not an established solution. AOSP distinguishes HTTP success, HTTPS success, partial connectivity, and Private DNS validation.  [android.googlesource](https://android.googlesource.com/platform/packages/modules/NetworkStack/+/94eb94069bfcee96196d5409beab86c4b1f0407b/src/com/android/server/connectivity/NetworkMonitor.java) |
| PS5 Remote Play with no WAN | REPORTED — Community reports describe local operation after setup, but results differ by application and device. Sony documents account/internet requirements and local pairing, not an unconditional WAN-free Android guarantee.  [playstation](https://www.playstation.com/en-us/support/games/playstation-remote-play-on-mobile-devices/) |
| Generic 2.7 MB bundle on 4 MB flash | UNVERIFIED — Potentially feasible without dual-slot OTA, subject to compiled firmware size and actual filesystem image size. With two practical app slots, it is severely constrained. |
| Generic bundle plus robust dual-slot OTA | UNVERIFIED — Treat as a no-go on the assumed 4 MB board unless compression and a measured build demonstrate sufficient margin. |

UNVERIFIED — Recommended development baseline: ESP-IDF **v5.5.7**, a minimal application using Espressif’s AP+STA/NAPT architecture, and selected code from `esp32_nat_router` rather than its entire feature set. Version 5.5.7 is a published bugfix release; the router’s current build instructions specify the 5.5.x series. This recommendation is a compatibility starting point, not confirmation that every dependency or security advisory is resolved. [github](https://github.com/martin-ger/esp32_nat_router/wiki/Building)

## Evidence conventions and limits

- VERIFIED — A primary source documents the behavior, implementation, or specification. This does not mean this particular board and client combination was tested.
- REPORTED — An issue report, community observation, secondary source, or anecdotal benchmark describes the behavior.
- UNVERIFIED — An engineering inference, proposed design, estimate, or hypothesis requiring validation.

UNVERIFIED — No physical board, Android phone, or PS5 was tested for this report. The flash-layout arithmetic was calculated; the RAM budgets and performance targets below are planning estimates, not measured results.

UNVERIFIED — The exact board remains unidentified. “0.42-inch” and “0.43-inch” are insufficient product identifiers. Findings about the 01Space board or a visually similar clone cannot establish your board’s controller, wiring, flash capacity, regulator, or antenna performance.

***

## 1. Hardware identification and basic access-point feasibility

### 1.1 Display and board identity

| Property | Evidence and conclusion |
|---|---|
| Likely display | VERIFIED — The 01Space-style board is documented as having a 72×40 SSD1306-compatible I²C OLED. This establishes a known board family, not every marketplace variant.  [docs.zephyrproject](https://docs.zephyrproject.org/latest/boards/01space/esp32c3_042_oled/doc/index.html) |
| Typical display wiring | VERIFIED — The 01Space board definition and router documentation use SDA GPIO5 and SCL GPIO6.  [docs.zephyrproject](https://docs.zephyrproject.org/latest/boards/01space/esp32c3_042_oled/doc/index.html) |
| Typical I²C address | VERIFIED — The router’s OLED support uses `0x3C`. An address scan still needs to confirm the installed panel.  [github](https://github.com/martin-ger/esp32_nat_router/wiki/Hardware) |
| Usual flash | VERIFIED — The documented 01Space board has 4 MB flash. REPORTED — A tested SuperMini-OLED example identifies embedded 4 MB flash.  [docs.zephyrproject](https://docs.zephyrproject.org/latest/boards/01space/esp32c3_042_oled/doc/index.html) |
| Controller certainty | UNVERIFIED — “SSD1306-compatible” does not prove a genuine SSD1306 die or a particular initialization sequence. |
| Vendor variation | REPORTED — A router issue describes 72×40 panels that work with `U8G2_SSD1306_72X40_ER_F_HW_I2C` but require different mapping/initialization from another nominally identical panel.  [github](https://github.com/martin-ger/esp32_nat_router/issues/236) |
| Conflicting pinouts | REPORTED — A secondary board page lists GPIO8/9 instead of GPIO5/6. That conflict is a reason to require a schematic or continuity test, not to choose one pinout blindly.  [espboards](https://www.espboards.dev/esp32/esp32-c3-oled-042/) |

VERIFIED — The board vendor publishes a schematic and display examples. Espressif also supports SSD1306-class displays through its LCD ecosystem. U8g2 is demonstrated by the board examples and the reported panel-variant issue. [github](https://github.com/01Space/ESP32-C3-0.42LCD)

UNVERIFIED — Bring-up procedure:

1. Record seller listing, board photographs, chip marking, and PCB revision.
2. Read chip revision and flash size using Espressif tooling.
3. Check display pin continuity before assigning other GPIOs.
4. Scan the expected I²C bus.
5. Display a border, corner markers, numbered rows, and checkerboard to detect hidden columns, offsets, and incorrect multiplex configuration.
6. Save the working initialization sequence with the board revision.

UNVERIFIED — A 72×40 monochrome framebuffer requires only 360 bytes. The display is not a significant RAM concern; libraries, fonts, and unnecessarily frequent updates are more relevant.

### 1.2 SoftAP, security, client count, and DHCP

VERIFIED — ESP-IDF supports ESP32-C3 SoftAP and simultaneous AP+STA operation. The C3 Wi-Fi documentation gives a maximum of ten SoftAP connections for the documented driver, whereas Arduino’s `softAP()` API defaults to four unless another cap is supplied. These are configuration/driver limits, not recommended capacities for this application. [docs.espressif](https://docs.espressif.com/projects/esp-idf/en/v5.4.4/esp32c3/api-guides/wifi.html)

VERIFIED — WPA2 and WPA3 SoftAP are available. WPA3 depends on the relevant build configuration and requires Protected Management Frames. [docs.espressif](https://docs.espressif.com/projects/esp-idf/en/stable/esp32c3/api-guides/wifi-security.html)

UNVERIFIED — Start interoperability testing with WPA2-Personal/CCMP, a strong unique passphrase, a visible SSID, 20 MHz channel width, and `max_connection = 2`. Test WPA2/WPA3 transition mode and WPA3-only separately after the baseline works.

VERIFIED — Sony’s PS5 connection instructions list WPA3 among supported Wi-Fi security methods. This does not certify interoperability with a particular ESP32 SoftAP, PMF configuration, or firmware revision. [playstation](https://www.playstation.com/en-us/support/connectivity/internet-connect-playstation/)

VERIFIED — ESP-NETIF supplies DHCP-server integration and DHCP options. Persistent MAC-to-IP reservations are implemented by `esp32_nat_router` using its own DHCP-server component. Do not equate the stock DHCP lease-pool configuration with a documented persistent reservation API. [github](https://github.com/martin-ger/esp32_nat_router/wiki/WiFi-and-Network)

UNVERIFIED — Assign stable downstream addresses to the two devices, for example:

- Gateway: `192.168.77.1/24`
- PS5: `192.168.77.10`
- Phone: `192.168.77.11`

The chosen subnet must be checked against the actual upstream network before online operation.

### 1.3 “Two clients” is not “the two intended clients”

VERIFIED — A connection cap controls simultaneous station count. The router’s “Allow only known clients” feature instead checks for a reservation and deauthenticates unknown clients after connection. Its documentation also notes that saving the setup page can disable that option—an important operational hazard for a security-sensitive fork. [docs.espressif](https://docs.espressif.com/projects/arduino-esp32/en/latest/libraries/wifi.html)

VERIFIED — Android 10 and later use randomized MAC addresses by default. Persistent per-network randomization is the default behavior, but non-persistent modes exist. [source.android](https://source.android.com/docs/core/connect/wifi-mac-randomization-behavior)

UNVERIFIED — Use the phone’s stable per-network randomized address for reservations if available. Do not require disabling privacy globally. Re-enrollment must be possible if the address changes.

UNVERIFIED — MAC admission is a convenience barrier, not strong identity: an address can be copied, and an event-driven deauthentication mechanism briefly admits an unauthorized station. Strong WPA credentials remain necessary; do not make high-assurance per-device policy depend solely on MAC or DHCP address.

### 1.4 Client-to-client traffic and discovery

REPORTED — An Espressif issue for an ESP32-C5 driver describes intra-BSS forwarding inside the Wi-Fi driver before lwIP receives the frame. That is relevant architectural evidence, but it does not establish identical behavior on the C3/version proposed here. [github](https://github.com/espressif/esp-idf/issues/19427)

UNVERIFIED — For this project, phone-to-PS5 forwarding must be allowed. Do not add blanket client isolation. Also do not assume that IPv4 forwarding hooks see or control all same-SSID station-to-station traffic.

VERIFIED — Espressif documents a C3 SoftAP multicast limitation: it buffers unicast for sleeping stations but not multicast, so power-saving clients can lose multicast traffic. [docs.espressif](https://docs.espressif.com/projects/esp-idf/en/v5.4.4/esp32c3/api-guides/wifi.html)

UNVERIFIED — Test local discovery as separate cases:

- ARP and direct unicast.
- IPv4 limited and subnet broadcasts.
- mDNS.
- SSDP.
- PS5-specific discovery.
- Screen-off and power-saving behavior.

REPORTED — PS5-related discovery logs show UDP broadcast to port 9302. Do not assume that mDNS and SSDP alone cover Remote Play discovery. [github](https://github.com/kopiro/homebridge-playstation/issues/160)

UNVERIFIED — Keep discovery on the downstream network. Do not introduce multicast reflectors or broadcast relays to the home LAN unless a separately justified requirement appears.

***

## 2. PS5 Remote Play without WAN

### 2.1 What Sony documents

VERIFIED — Sony’s mobile Remote Play instructions require a PlayStation account and high-speed internet, recommend at least 5 Mbps in each direction and 15 Mbps for best performance, and require signing into the same account used on the console. [playstation](https://www.playstation.com/en-us/support/games/playstation-remote-play-on-mobile-devices/)

VERIFIED — Sony separately documents manual pairing on the same local network using a code displayed by the PS5. This establishes local pairing functionality, not a guarantee that every app startup or account refresh works offline. [playstation](https://www.playstation.com/en-us/support/games/remote-play-settings/)

VERIFIED — Console Sharing and Offline Play permits eligible purchased/downloaded games and media to run while the console is offline. That is a content-licensing feature, separate from Remote Play authentication and transport. Subscription status and the individual game’s requirements remain relevant. [playstation](https://www.playstation.com/en-us/support/account/ps5-console-sharing-offline-play/)

### 2.2 What has been reported

REPORTED — Users describe the official mobile app working over an internet-disconnected LAN after initial setup, including reports involving Android. Other reports distinguish successful phone operation from a Portal refusing to start offline. These are not controlled compatibility tests and should not be generalized across app versions. [reddit](https://www.reddit.com/r/remoteplay/comments/1jzr0oo/can_i_use_remote_play_without_the_internet_but_on/)

VERIFIED — The third-party PSPlay/PXPlay help documents local connection after registration. That is an application-specific capability, not evidence that Sony’s Android app behaves identically. [streamingdv.github](https://streamingdv.github.io/mirrorplay/index)

### 2.3 Required distinction between setup and steady-state operation

| Step | Evidence-based status |
|---|---|
| Account creation and initial sign-in | VERIFIED — Sony requires an account and sign-in; internet must be available for the online account interaction.  [playstation](https://www.playstation.com/en-us/support/games/playstation-remote-play-on-mobile-devices/) |
| Enabling Remote Play | VERIFIED — A documented console setting.  [playstation](https://www.playstation.com/en-us/support/games/playstation-remote-play-on-mobile-devices/) |
| Manual local pairing | VERIFIED — Same-network pairing is documented.  [playstation](https://www.playstation.com/en-us/support/games/remote-play-settings/) |
| Starting a fresh official-app session after WAN removal | REPORTED — Successful in some reports; not universally established.  [reddit](https://www.reddit.com/r/remoteplay/comments/svp9f3/any_way_to_run_remote_play_offline_over_ethernet/) |
| Continuing an established local stream after WAN removal | UNVERIFIED — Must be tested independently from fresh session startup. |
| Operation after app logout, reinstall, token expiry, or console update | UNVERIFIED — No offline guarantee established. |
| Launching each intended game offline | VERIFIED/UNVERIFIED — Sony provides an offline-play mechanism, but each title/account/license combination still requires testing.  [playstation](https://www.playstation.com/en-us/support/account/ps5-console-sharing-offline-play/) |

UNVERIFIED — The C3’s suitability depends more on sustained local Wi-Fi airtime and latency than on whether NAPT can reach a headline benchmark. A PS5-to-phone stream uses the same radio for reception and retransmission even when no WAN traffic exists.

UNVERIFIED — Treat successful pairing, waking from rest, fresh session startup, ten-minute streaming, and reconnecting after interruption as five different acceptance tests.

***

## 3. AP+STA, routing, NAPT, and network behavior

### 3.1 Topology

UNVERIFIED — Recommended topology:

```text
PS5 ──┐
      ├── C3 SoftAP: downstream subnet ── IPv4 policy/NAPT ── C3 STA ── Home router
Phone─┘
```

VERIFIED — Espressif’s Wi-Fi router example explicitly creates a SoftAP and uses NAT to forward traffic through the station interface. Despite the product name “ESP-IoT-Bridge,” this example is a routed/NAT topology, not a transparent Layer-2 Wi-Fi bridge. [github](https://github.com/espressif/esp-iot-bridge/blob/master/examples/wifi_router/README.md)

UNVERIFIED — A non-overlapping subnet is required for this straightforward routed design. If both sides use the same prefix, the gateway cannot reliably distinguish downstream on-link destinations from upstream ones. Detect overlap before permitting forwarding; do not silently renumber an active local network.

### 3.2 Radio constraints and reconnect behavior

VERIFIED — ESP32-C3 is a 2.4 GHz device. In AP+STA mode, AP and station channels must match, and the station’s upstream channel takes priority. [docs.espressif](https://docs.espressif.com/projects/esp-idf/en/v5.4.4/esp32c3/api-guides/wifi.html)

UNVERIFIED — Consequences:

- Connecting the uplink can move the downstream AP to another channel.
- Upstream roaming or channel changes can disturb local service.
- STA scans consume radio time and can increase local latency.
- AP+STA throughput is not equivalent to a dual-radio repeater.
- Keeping the upstream AP on a fixed, compatible channel should reduce one source of disruption, but cannot eliminate interference.

UNVERIFIED — Test `WIFI_PS_NONE` for the C3 when latency matters. This may improve responsiveness at the cost of power consumption; it does not control the phone’s own power-saving behavior.

### 3.3 NAPT support and reference implementations

VERIFIED — ESP-IDF’s lwIP port supports IPv4 NAPT and port forwarding, with NAPT enabled on only one interface at a time. Use the downstream/AP interface as in the router example; do not read “uplink” into the documentation’s occasionally confusing wording about the “target network.” [docs.espressif](https://docs.espressif.com/projects/esp-idf/en/v5.4.4/esp32c3/api-guides/lwip.html)

| Implementation | Support and limitations |
|---|---|
| ESP-IDF native APIs | VERIFIED — NAPT is exposed through ESP-NETIF, and customized lwIP hooks are documented. Exact configuration must be checked in the pinned release.  [docs.espressif](https://docs.espressif.com/projects/esp-idf/en/v5.3.6/esp32/api-reference/network/esp_netif.html) |
| ESP-IoT-Bridge | VERIFIED — C3 support and a NAT Wi-Fi-router example are documented. Its changelog adds 5.5 support and later 6.x support; the user guide contains older version statements. Pin component and IDF versions together rather than following an unversioned guide.  [github](https://github.com/espressif/esp-iot-bridge/blob/master/components/iot_bridge/User_Guide.md) |
| `martin-ger/esp32_nat_router` | VERIFIED — C3 binaries, OLED support, ACLs, DHCP reservations, and packet hooks are present. Its documentation limits the C3 build to five Wi-Fi clients because of RAM, versus a larger driver limit.  [github](https://github.com/martin-ger/esp32_nat_router) |
| Throughput | VERIFIED — The project publishes 5–15 Mbps expectations and higher headline figures. REPORTED — These are not a controlled benchmark of this C3/OLED board with DNS filtering, Remote Play, and simultaneous file serving. An older published benchmark table is explicitly for the original ESP32, not C3.  [github](https://github.com/martin-ger/esp32_nat_router) |
| NAPT table size | REPORTED — A secondary source-code index shows a default `IP_NAPT_MAX` of 512 in an indexed Espressif lwIP tree. UNVERIFIED — The effective table capacity of the exact selected C3 firmware was not established; do not assume 512 or transplant another project’s 128/256 values.  [sourcevu.sysprogs](https://sourcevu.sysprogs.com/espressif/lib/lwip/macros/IP_NAPT_MAX) |

UNVERIFIED — Make NAPT capacity a visible build/runtime diagnostic. Record effective entry count, entry allocation size, active mappings, allocation failures, and timeout settings. Two associated devices can still generate hundreds of flows.

### 3.4 Double NAT and PS5 NAT type

UNVERIFIED — Phase 2 normally introduces double NAT: C3 translation followed by home-router translation. Outbound connections may work normally, while unsolicited inbound traffic and some peer-to-peer mappings become harder.

UNVERIFIED — Do not promise a particular PS5 NAT type. It depends on both NATs, upstream CGNAT, UDP mapping/filtering behavior, port forwarding, and the tested service. Record the console’s result, but also test actual multiplayer/peer connectivity.

UNVERIFIED — Do not enable UPnP or inbound port mappings by default. They weaken the intended boundary and are unnecessary for phone-to-PS5 traffic on the same downstream network.

### 3.5 IPv6, MTU, and fragmentation

VERIFIED — The reference router’s documented ACLs do not filter IPv6. Its IPv4 firewall therefore cannot establish an all-protocol fail-closed boundary by itself. [github](https://github.com/martin-ger/esp32_nat_router/wiki/Firewall)

UNVERIFIED — Baseline IPv6 policy:

- Disable IPv6 on gateway interfaces where feasible.
- Do not advertise downstream IPv6 routing or DNS.
- Do not bridge IPv6 frames upstream.
- Explicitly reject/drop IPv6 in the relevant Ethernet-frame hooks if such frames can reach an uplink path.
- Verify with captures; disabling AAAA answers is not an IPv6 firewall.

UNVERIFIED — Local link-local IPv6 communication between downstream clients is a separate matter from an upstream leak. Decide whether to retain or suppress it; do not infer leakage merely from the presence of `fe80::` addresses.

VERIFIED — The reference router’s packet-hook architecture includes MSS clamping and ICMP “fragmentation needed” handling, indicating that MTU behavior is a real implementation concern rather than something NAPT automatically solves. [github](https://github.com/martin-ger/esp32_nat_router/blob/master/CLAUDE.md)

UNVERIFIED — Start with normal Ethernet/Wi-Fi MTU, preserve necessary ICMP errors, and test reduced-path-MTU cases. TCP MSS adjustment does not solve oversized UDP, QUIC datagrams, or arbitrary fragmented traffic. Rules involving ports must define behavior for non-initial fragments that lack transport headers.

***

## 4. Firewall design and blocklist feasibility

### 4.1 Filtering without patching ESP-IDF

VERIFIED — ESP-IDF documents application-supplied compile-time lwIP hooks through `ESP_IDF_LWIP_HOOK_FILENAME`. Upstream lwIP implements `LWIP_HOOK_IP4_INPUT`, which can consume a received packet before normal processing. This requires rebuilding the affected lwIP component; defining a macro only in an application source file is insufficient. [docs.espressif](https://docs.espressif.com/projects/esp-idf/en/v5.4.4/esp32c3/api-guides/lwip.html)

VERIFIED — `esp32_nat_router` instead also wraps `netif->input` and `linkoutput` for ACLs, counters, capture, and other packet-path operations. This is demonstrated application source architecture, not a high-level stable firewall API. [github](https://github.com/martin-ger/esp32_nat_router/blob/master/CLAUDE.md)

UNVERIFIED — Assessment of the named mechanisms:

| Mechanism | Feasibility |
|---|---|
| `LWIP_HOOK_IP4_INPUT` | VERIFIED — Suitable documented/source-supported insertion mechanism, subject to pbuf ownership and exact hook ordering.  [github](https://github.com/lwip-tcpip/lwip/blob/master/src/core/ipv4/ip4.c) |
| `netif` input/output wrappers | VERIFIED — Demonstrated by the reference router. UNVERIFIED — Needs source/version-specific lifecycle and ordering tests.  [github](https://github.com/martin-ger/esp32_nat_router/blob/master/CLAUDE.md) |
| `IP_FORWARD_ALLOWED` | UNVERIFIED — Not established here as a supported public ESP-IDF firewall hook. Do not base the design on that name without finding it in the pinned source tree. |
| New output hooks | VERIFIED — Newer ESP-IDF documentation describes `LWIP_HOOK_IP4_OUTPUT`/`IP6_OUTPUT`. UNVERIFIED — Do not assume their presence in the proposed 5.5.7 baseline.  [docs.espressif](https://docs.espressif.com/projects/esp-idf/en/latest/esp32/api-guides/lwip.html) |
| Custom lwIP patch | UNVERIFIED — Reserve for gaps such as verified mapping teardown or required forwarding-stage control that cannot be met through available hooks. |

UNVERIFIED — A no-vendor-patch implementation appears realistic for an IPv4 ingress/egress gate and IP ACLs. Complete stateful policy, NAT lifecycle control, and every fragment edge case still require a pinned-source audit.

### 4.2 Stateless ACLs versus stateful policy

VERIFIED — The existing router firewall is explicitly stateless. Rules match IPv4 addresses/CIDRs, protocol, and ports; unmatched packets are allowed. Non-IPv4 frames pass without ACL filtering. [github](https://github.com/martin-ger/esp32_nat_router/wiki/Firewall)

UNVERIFIED — Required changes for this project:

1. Separate traffic to the C3 from forwarded traffic.
2. Install an unconditional upstream gate checked independently of normal ACLs.
3. Deny upstream home-LAN destinations separately from public internet destinations.
4. Apply destination policy to every forwarded packet, not only new NAT mappings.
5. Define fragment handling and spoofed-source rejection.
6. Block unsolicited inbound traffic.
7. Make empty, corrupt, or missing policy mean no forwarding.

UNVERIFIED — A blocklist is default-allow with exclusions. An allowlist is default-deny with explicit permissions. The latter is more restrictive but cannot automatically identify an allowed domain hidden inside a shared encrypted hosting endpoint.

UNVERIFIED — NAPT state is not a substitute for a TCP-aware stateful firewall. It tracks translations; it does not by itself prove application identity or enforce all state transitions.

### 4.3 Blocklist storage and lookup

UNVERIFIED — For a modest list, use immutable, precompiled structures in flash and replace the active structure atomically:

| Structure | Suitable use | Main limitation |
|---|---|---|
| Sorted IPv4 array | Exact destination IPs | Binary search per packet |
| Sorted CIDR list | Small prefix lists | Matching variable prefix lengths needs careful organization |
| Radix/prefix trie | Larger CIDR policy | Pointer-heavy implementations waste RAM |
| Hash table | Exact IPs or names | Load-factor overhead; full collision-safe comparison required |
| Reversed-label domain trie | Domain suffix policy | More complex compact representation |
| Bloom filter plus exact backing store | Fast “definitely absent” test | False positives require a definitive second lookup |

UNVERIFIED — Illustrative storage arithmetic:

- 1,000 raw IPv4 addresses: 4,000 bytes before metadata.
- 10,000 names averaging 25 encoded bytes: approximately 250 KB before indices.
- An IPv4 CIDR record can often be encoded in roughly 8 bytes, but actual structure padding and indexing determine the final size.

UNVERIFIED — These figures make a compact, curated list plausible and an unqualified “load a desktop-scale adblock list into RAM” plan inappropriate.

UNVERIFIED — Domain matching must be label-boundary aware: blocking `example.com` should match `example.com` and `a.example.com`, not `notexample.com`. Normalize case, trailing dots, and a documented ASCII/IDNA representation.

UNVERIFIED — Update procedure: download/upload to staging, check length/version/integrity and syntax, build/validate the new index, then swap policy generation. On failure retain the last valid list; never substitute an empty allow-all list.

UNVERIFIED — Existing flows need an explicit policy: recheck every packet and invalidate prohibited mappings/connections when rules change. Clearing only DNS cache will not close an already established session.

### 4.4 CDN limitations and CPU budget

UNVERIFIED — Shared hosting makes IP blocking imprecise: one address can serve allowed and blocked domains, and addresses can change. DNS-derived IP blocking can therefore both overblock unrelated services and miss alternative addresses.

VERIFIED — C3 has a single RISC-V core running up to 160 MHz. [documentation.espressif](https://documentation.espressif.com/esp32-c3_datasheet_en.pdf)

UNVERIFIED — Calculated gross CPU envelope, before Wi-Fi, lwIP, scheduling, and retransmission costs:

| Payload-rate model | Packet size | Packets/s | Gross cycles/packet |
|---|---:|---:|---:|
| 10 Mbps | 1,500 bytes | 833 | 192,000 |
| 10 Mbps | 100 bytes | 12,500 | 12,800 |
| 15 Mbps | 1,500 bytes | 1,250 | 128,000 |

UNVERIFIED — These are capacity arithmetic, not measured filtering costs. Avoid allocation, logging, string matching, and filesystem reads in the per-packet path. Perform domain matching on DNS transactions, not on every data packet.

***

## 5. DNS filtering, sinkholing, bypasses, and transitions

### 5.1 DNS service architecture

VERIFIED — ESP-IDF’s captive-portal example includes a small DNS responder. Its code explicitly describes wildcard handling of A queries; it is not a complete filtering recursive resolver or a universal “every record becomes an IPv4 address” implementation. [github](https://github.com/espressif/esp-idf/blob/master/examples/protocols/http_server/captive_portal/main/main.c)

UNVERIFIED — Phase 2 needs a purpose-built bounded DNS proxy/forwarder or a carefully selected component with:

- UDP and TCP service.
- Transaction-ID/source validation.
- Bounded outstanding requests.
- Domain policy before forwarding.
- Correct CNAME and service-binding treatment.
- Bounded positive and negative caches.
- Separate local authoritative data.
- Strict parser limits.

### 5.2 Policy precedence

UNVERIFIED — Recommended precedence, applied independently to each client profile:

1. Parse and validate the message; reject malformed or disallowed requests.
2. Resolve explicitly configured administration and local-device names.
3. Handle reserved local namespaces without forwarding them upstream.
4. Apply domain blocklist, including suffix matches.
5. Apply an explicitly enabled connectivity-check experiment; never let it override a blocklist.
6. If offline, apply type-correct offline responses.
7. If online, forward eligible requests to configured upstream resolvers.
8. Validate/filter returned aliases and service-binding targets before returning a result.

UNVERIFIED — Reserve local names so that blocklist updates cannot disable the recovery/admin endpoint. A local namespace must not become an accidental wildcard exception permitting arbitrary upstream names.

UNVERIFIED — Use gateway IP access as a recovery path even when local DNS, mDNS, strict Private DNS, or a cached record is broken.

### 5.3 Record-type-correct behavior

| Query/result | Proposed treatment |
|---|---|
| Local A | UNVERIFIED — Return the actual local IPv4 address. |
| Eligible unknown A while offline | UNVERIFIED — Optional sinkhole response to the C3, with short TTL, only in the experimental profile. |
| AAAA on an IPv4-only local service | UNVERIFIED — Return NOERROR with no AAAA data where appropriate; never encode an IPv4 address as AAAA RDATA. |
| Blocked domain | UNVERIFIED — Prefer a consistent policy response such as NXDOMAIN, with documented negative-caching behavior. |
| REFUSED | UNVERIFIED — Valid policy refusal, but clients may try another resolver; test behavior. |
| `0.0.0.0` | UNVERIFIED — An A-record sinkhole answer, not an NXDOMAIN equivalent and not universally valid for other record types. |
| CNAME | UNVERIFIED — Inspect query name and returned alias chain, with bounded depth and loop detection. Do not return an allowed alias that resolves through a blocked target without defined policy. |
| HTTPS/SVCB | VERIFIED — These can convey alternative targets and IPv4/IPv6 address hints. UNVERIFIED — Pass/filter correctly online; suppress appropriately offline rather than fabricate an A answer.  [rfc-editor](https://www.rfc-editor.org/rfc/rfc9460.html) |
| Other supported types | UNVERIFIED — Forward online if policy permits; provide correct local data when authoritative. |
| Unsupported operations/types | UNVERIFIED — Use a defined standards-compatible error or empty result as appropriate, not a malformed synthetic address answer. |

VERIFIED — DNS forwarders must support TCP, including cases where UDP responses are truncated. Negative caching depends on SOA information and its TTL rules; it is not controlled by an A-record TTL. [rfc-editor](https://www.rfc-editor.org/info/rfc7766/)

UNVERIFIED — Implementation requirements:

- Honor negotiated UDP size within a conservative bound.
- Set truncation correctly rather than silently cutting packets.
- Support TCP fallback and TCP-first queries.
- Bound label lengths, name expansion, compression pointers, message sizes, and question count.
- Validate upstream response association.
- Do not claim authenticated DNSSEC validation for synthetic responses or preserve an AD indication dishonestly.
- Rate-limit clients and never expose the resolver as an upstream-accessible open resolver.

### 5.4 Alternate resolution: three different goals

| Goal | What is realistic |
|---|---|
| a) Redirect ordinary DNS | UNVERIFIED — Intercept both UDP/53 and TCP/53 destined outside the local resolver. Correct bidirectional address/port handling is needed; configuring DHCP DNS alone does not force compliance. |
| b) Block alternate encrypted resolvers | VERIFIED — Standard DoT uses TCP/853; DoQ defaults to UDP/853; DoH can use HTTPS, including HTTP/3. Port restrictions can block some transports, not every encrypted resolver.  [developers.google](https://developers.google.com/speed/public-dns/docs/dns-over-tls) |
| c) Enforce domain policy despite encrypted resolution | UNVERIFIED — Not guaranteed with unrestricted HTTPS access. Resolver IP lists are incomplete, arbitrary HTTPS endpoints can provide resolution, and literal/cached IPs need no DNS query. |

VERIFIED — Android’s strict Private DNS profile treats failure to establish the authenticated resolver connection as a hard DNS error rather than ordinary opportunistic fallback. Automatic/opportunistic mode behaves differently. [developers.google](https://developers.google.com/speed/public-dns/docs/dns-over-tls)

UNVERIFIED — Therefore:

- Do not promise that blocked DoT makes strict-Private-DNS Android transparently use the local resolver.
- Do not impersonate a Private DNS endpoint.
- Treat browser/application DoH separately from Android system DNS.
- Include VPNs, proxies, cached answers, application caches, and literal IPs in the threat model.
- A default-deny egress policy can enforce permitted endpoints, but not a universally accurate domain identity on shared endpoints.

### 5.5 Why fast local responses may help—but do not prove internet

UNVERIFIED — Compared with dropping every DNS query, a prompt local response can reduce DNS timeout delay. Whether this improves retention depends on the phone’s subsequent HTTP/HTTPS checks and policy.

UNVERIFIED — A sinkhole also creates incorrect answers for real names. If a browser or app follows them, it can encounter local HTTP responses or HTTPS certificate failures. This is acceptable only as an explicitly scoped experiment, not as transparent internet emulation.

### 5.6 Switching the uplink back on

UNVERIFIED — Use separate offline and online DNS cache generations. On transition:

1. Stop generating sinkhole answers.
2. Flush the C3’s synthetic cache.
3. Enable upstream resolution only after policy is installed.
4. Keep local authoritative names unchanged.
5. Let established synthetic HTTP connections expire/close.
6. Monitor clients still using the C3 address for foreign names.

UNVERIFIED — Suggested experimental TTL: 0–5 seconds for synthetic A answers. A short TTL reduces compliant caching but cannot force applications to discard private caches or persistent connections.

UNVERIFIED — Reconnecting Wi-Fi may help some clients, but it is disruptive, is not guaranteed to flush every application cache, and can restart Android’s network-selection process. Make it a tested recovery action, not the normal transition mechanism.

***

## 6. Android offline retention and connectivity validation

### 6.1 Four independent outcomes

VERIFIED — Android’s networking APIs distinguish network capabilities and network selection. A local-only requested network is not the same thing as an internet-capable default network. [developer.android](https://developer.android.com/develop/connectivity/wifi/wifi-bootstrap)

UNVERIFIED — Record these independently:

1. Wi-Fi association remains active.
2. Android marks the network validated for internet.
3. Mobile data remains the internet path while local Wi-Fi stays available.
4. The intended Remote Play app actually routes PS5 traffic over local Wi-Fi.

UNVERIFIED — A Wi-Fi icon or successful ping does not establish all four.

### 6.2 What AOSP establishes

VERIFIED — Modern AOSP NetworkMonitor contains separate logic for HTTP probes, HTTPS validation, partial connectivity, and Private DNS evaluation. It also contains logic specifically concerned with private-IP answers during HTTP captive-portal detection. [android.googlesource](https://android.googlesource.com/platform/packages/modules/NetworkStack/+/94eb94069bfcee96196d5409beab86c4b1f0407b/src/com/android/server/connectivity/NetworkMonitor.java)

VERIFIED — Older AOSP releases and current code do not have identical validation paths. Android 10 source includes the case where a user accepts partial connectivity and HTTPS probing is disabled; the network can then be reported validated and partial. This is conditional behavior, not a guarantee that one synthetic 204 validates all Android versions. [android.googlesource](https://android.googlesource.com/platform/packages/modules/NetworkStack/+/refs/heads/android10-dev/src/com/android/server/connectivity/NetworkMonitor.java)

VERIFIED — Samsung documents automatic switching to mobile data and to better Wi-Fi networks. Its documentation also varies across product generations and regions. [samsung](https://www.samsung.com/us/support/answer/ANS10002546/)

UNVERIFIED — Probe hostnames and exact URLs must be observed on the supported device/build. Do not hardcode a global list and assume it covers OEM overlays, regional settings, NetworkStack updates, and fallback probes.

### 6.3 Compatibility matrix

The “observed” column below refers to published reports, not tests performed for this report.

| Scenario | Documented behavior | Published observations | Hypothesis / project implication |
|---|---|---|---|
| Offline Wi-Fi, no probe emulation | VERIFIED — Local-only connectivity is a supported Android concept, but default-network selection is separate.  [developer.android](https://developer.android.com/develop/connectivity/wifi/wifi-bootstrap) | REPORTED — Samsung users describe differing switch/prompt behavior.  [eu.community.samsung](https://eu.community.samsung.com/t5/galaxy-s25-series/quot-intelligent-wifi-quot-fails-to-switch-to-cellular-data-when/td-p/13265574) | UNVERIFIED — Manual acceptance may suffice on the selected phone. |
| Catch-all A plus generic HTTP 204 | VERIFIED — HTTP success alone does not erase HTTPS/Private-DNS evaluation paths in AOSP.  [android.googlesource](https://android.googlesource.com/platform/packages/modules/NetworkStack/+/94eb94069bfcee96196d5409beab86c4b1f0407b/src/com/android/server/connectivity/NetworkMonitor.java) | UNVERIFIED — No controlled exact-design test established here. | UNVERIFIED — May improve timing or partial-connectivity handling, but may also be ignored. |
| HTTP 204, HTTPS failure | VERIFIED — Partial-connectivity handling exists.  [android.googlesource](https://android.googlesource.com/platform/packages/modules/NetworkStack/+/94eb94069bfcee96196d5409beab86c4b1f0407b/src/com/android/server/connectivity/NetworkMonitor.java) | UNVERIFIED — OEM outcome not established. | UNVERIFIED — Could prompt, retain, deprioritize, or require acceptance. |
| Strict Private DNS offline | VERIFIED — Strict encrypted-resolver failure is a hard DNS error.  [developers.google](https://developers.google.com/speed/public-dns/docs/dns-over-tls) | UNVERIFIED — Exact captive-check exception behavior varies by implementation. | UNVERIFIED — Sinkhole is not a reliable general solution. |
| Manual “use this network” | VERIFIED — AOSP has user-accepted partial-connectivity logic.  [android.googlesource](https://android.googlesource.com/platform/packages/modules/NetworkStack/+/refs/heads/android10-dev/src/com/android/server/connectivity/NetworkMonitor.java) | REPORTED — Samsung choices and persistence differ.  [eu.community.samsung](https://eu.community.samsung.com/t5/galaxy-s25-series/quot-intelligent-wifi-quot-fails-to-switch-to-cellular-data-when/td-p/13265574) | UNVERIFIED — Test reboot, reconnect, SSID recreation, and “forget network.” |
| Samsung intelligent switching | VERIFIED — Vendor documents switching controls.  [samsung](https://www.samsung.com/us/support/answer/ANS10002546/) | REPORTED — Users report inconsistent results.  [eu.community.samsung](https://eu.community.samsung.com/t5/galaxy-s25-series/quot-intelligent-wifi-quot-fails-to-switch-to-cellular-data-when/td-p/13265574) | UNVERIFIED — A supported-device setup procedure may be necessary. |
| Android 16 / One UI 8 captive portal | VERIFIED — No universal version-level conclusion established. | REPORTED — An Espressif issue describes a Galaxy M33 on Android 16 remaining “connected without internet” without portal UI.  [github](https://github.com/espressif/esp-idf/issues/19354) | UNVERIFIED — Do not conflate missing portal UI with lost Wi-Fi association. |
| Custom app requests local network | VERIFIED — `WifiNetworkSpecifier`/`requestNetwork` support local connectivity, with device/API constraints.  [developer.android](https://developer.android.com/develop/connectivity/wifi/wifi-bootstrap) | UNVERIFIED — No application-specific test here. | UNVERIFIED — Most controllable approach if the app can be changed. |
| Existing Remote Play app | VERIFIED — Its network behavior is outside AP control. | REPORTED — Offline results vary by client/app.  [reddit](https://www.reddit.com/r/remoteplay/comments/1jzr0oo/can_i_use_remote_play_without_the_internet_but_on/) | UNVERIFIED — Must be tested as shipped. |
| CAPPORT | VERIFIED — Android 11 supports DHCP option 114 and the portal API; fallback probe behavior remains relevant.  [developer.android](https://developer.android.com/about/versions/11/features/captive-portal) | UNVERIFIED — No exact offline-retention result established. | UNVERIFIED — Better signaling, not an internet or retention guarantee. |

UNVERIFIED — Conclusion: no universal AP-only solution is established for keeping every Android phone associated, retaining mobile internet, and making an arbitrary existing application use local Wi-Fi.

### 6.4 Should every HTTP request receive 204?

UNVERIFIED — No. Recommended production behavior:

- Administration hostname: real local status page.
- Explicit status endpoint: real status response.
- Known experimental probe requests: optional 204 under a phone-specific test profile.
- Unmatched foreign-host HTTP: explicit error or a clearly identified offline information page.
- Administration actions: never accepted merely because a foreign hostname resolved to the C3.

UNVERIFIED — Blanket 204 can create false-positive internet signals on some implementations and can make ordinary app operations appear to succeed with empty responses. It also masks diagnostics.

UNVERIFIED — Different phone and PS5 profiles are possible using stable downstream identity mappings, but MAC/IP identification is not a strong adversarial boundary. Keep the 204 experiment phone-only; do not fabricate PS5 service success.

### 6.5 App-assisted connectivity

VERIFIED — A custom Android application can request a local network and use network-specific sockets/connections. Android exposes `Network.bindSocket` and process-wide network binding; local-only concurrency support depends on device capabilities and API/application conditions. [developer.android](https://developer.android.com/develop/connectivity/wifi/wifi-bootstrap)

UNVERIFIED — Prefer per-socket binding in a custom application so internet traffic need not be moved wholesale. This does not make Sony’s existing app bind correctly, and an AP cannot invoke these APIs on another application’s behalf.

### 6.6 CAPPORT

VERIFIED — RFC 8910 option 114 advertises the captive-portal API URI, not an arbitrary login-page URL. RFC 8908 requires the API endpoint to use HTTPS and defines the `captive` state. [rfc-editor](https://www.rfc-editor.org/rfc/rfc8910.html)

UNVERIFIED — CAPPORT can describe a genuinely managed captive state, but it does not create upstream connectivity. Claiming `captive=false` does not prove internet reachability, and claiming captivity forever is not equivalent to a clean local-only network.

UNVERIFIED — A standards-compliant locally hosted CAPPORT service also needs a valid certificate for its own hostname and lifecycle management. That is allowed without impersonating foreign sites, but adds provisioning and maintenance cost on this small device.

***

## 7. Internet switch and fail-closed architecture

### 7.1 Define two different “off” modes

| Mode | Definition | Assessment |
|---|---|---|
| Hard-off uplink | STA disconnected; no upstream DNS, SNTP, telemetry, management, or forwarding | UNVERIFIED — Recommended user-facing “internet off” semantics. |
| Associated-but-blocked | STA stays associated; all forwarding blocked; explicitly documented local-to-upstream exceptions, if any | UNVERIFIED — Potentially faster return online, but it is not radio silence or zero upstream activity. |

UNVERIFIED — DHCP renewal, Wi-Fi management frames, ARP, and automatic reconnect behavior matter in the second mode. A statement such as “no packets upstream” must specify whether it means client IP forwarding, C3-generated IP traffic, or all Wi-Fi transmissions.

### 7.2 State machine

UNVERIFIED — Proposed state machine:

| State | Uplink policy |
|---|---|
| `BOOT_LOCKED` | Gate closed before STA initialization; validate configuration/rules. |
| `OFFLINE_LOCAL` | AP, local DHCP/DNS/admin, and phone–PS5 service active; STA disconnected. |
| `CONNECTING` | STA may associate and obtain necessary uplink configuration; client forwarding remains blocked. |
| `ONLINE_FILTERED` | Valid policy, non-overlapping subnets, required services healthy; gate opens. |
| `FAULT_LOCKED` | Gate closed; preserve local recovery service where safe. |

UNVERIFIED — Transition online:

1. Keep the independent forwarding gate closed.
2. Load a valid policy generation.
3. Validate subnet separation and upstream-LAN restrictions.
4. Connect the STA and obtain configuration.
5. Revalidate channel/interface state.
6. Enable NAPT.
7. Open the forwarding gate last.

UNVERIFIED — Transition offline:

1. Close the gate first.
2. Reject subsequent client-to-uplink traffic at every relevant path.
3. Cancel upstream DNS requests and management activity.
4. Disable NAPT and clear/replace translation state using a verified mechanism.
5. Disconnect STA and suppress automatic reconnect.
6. Preserve downstream services.

UNVERIFIED — Disabling NAPT alone is insufficient: ordinary forwarding or already queued packets may still exist. Likewise, disabling translation is not proof that existing mappings were erased. Confirm this against the pinned source and captures.

### 7.3 Controls

| Control | Assessment |
|---|---|
| Physical maintained GPIO switch | UNVERIFIED — Best unambiguous authority; use pull resistors and debounce, with open-circuit/fault interpreted as off where practical. |
| OLED plus momentary button | UNVERIFIED — Useful for status and deliberate toggling; state must be obvious after reboot. |
| Local web control | UNVERIFIED — Convenient but requires authentication, CSRF defenses, correct interface binding, and reliable offline access. |

UNVERIFIED — A physical switch should override web state. Do not connect it to the board’s power input if local connectivity must survive “off.”

VERIFIED — C3 strapping pins include GPIO2, GPIO8, and GPIO9. The likely OLED uses GPIO5/6. Select a verified free non-strapping GPIO after checking the actual schematic. [docs.zephyrproject](https://docs.zephyrproject.org/latest/boards/01space/esp32c3_042_oled/doc/index.html)

### 7.4 Failure handling and management exposure

VERIFIED — The reference router’s security documentation says management interfaces listen on all active interfaces by default and that web authentication is optional. Its security page and newer architecture notes also disagree on some console transport details, showing why a commit-specific audit is necessary. [github](https://github.com/martin-ger/esp32_nat_router/blob/master/CLAUDE.md)

UNVERIFIED — Required hardening:

- Bind/listen only on the downstream address and also enforce ingress-interface policy.
- Disable remote console, capture stream, MQTT, VPN, and helper services unless required.
- Deny downstream access to upstream private networks and the actual uplink subnet, with narrowly defined infrastructure exceptions.
- Do not expose administration through port mappings.
- Reject invalid `Host`/Origin values for administrative actions.
- Use explicit CSRF protection and authenticated POST requests.
- Never store a successful “online” state as permission to bypass boot-time validation.
- Factory reset must return to locked local recovery, not an open upstream router.

VERIFIED — The reference router’s BOOT-button reset erases credentials, ACLs, reservations, and passwords. Therefore its recovery defaults must be changed or verified before reuse. [github](https://github.com/martin-ger/esp32_nat_router/wiki/Hardware)

UNVERIFIED — Configuration updates should use two generations or a staging/commit record, validation before activation, and a last-known-good recovery path. A failed rule update should keep the prior policy or enter `FAULT_LOCKED`.

### 7.5 Measurable acceptance criteria

UNVERIFIED — Proposed initial acceptance targets:

- No client IPv4 or IPv6 packet forwarded during boot, missing-policy recovery, or malformed configuration.
- After the software gate-close timestamp: zero newly admitted forwarded packets.
- On the upstream capture: no client packets later than 100 ms after physical switch-off, allowing only a measured, documented drain of frames already queued before closure.
- No upstream C3 DNS/SNTP/telemetry traffic in hard-off mode.
- No automatic reopening after DHCP renewal, upstream reconnect, watchdog reset, or brownout.
- Existing TCP and continuous UDP flows stop, not merely new connections.
- Local DHCP/DNS/admin and phone-to-PS5 traffic continue during normal switching.

UNVERIFIED — The 100 ms value is a proposed test target, not a demonstrated property. If queued driver frames prevent meeting it, revise the implementation or the requirement explicitly; do not silently relabel delayed leakage as fail-closed.

***

## 8. RAM, flash, web hosting, and physical limitations

### 8.1 RAM

VERIFIED — ESP32-C3 has 400 KB SRAM, including 16 KB configured for cache. This is not 400 KB of free application heap, and the usual tiny board does not establish external PSRAM availability. [documentation.espressif](https://documentation.espressif.com/esp32-c3_datasheet_en.pdf)

UNVERIFIED — Illustrative planning budget:

| Consumer | Planning range |
|---|---:|
| Wi-Fi AP+STA, packet buffers, network infrastructure | 80–150 KiB |
| lwIP PCBs, queues, TCP buffers, general networking | 25–70 KiB |
| NAPT entries and related bookkeeping | 4–24 KiB |
| Application/RTOS stacks, event handling, static data | 25–55 KiB |
| DNS proxy, bounded transactions/cache | 8–20 KiB |
| Small blocklist indices / hot data | 4–24 KiB |
| HTTP server, buffers, active requests | 12–32 KiB |
| OLED buffer | Under 1 KiB, excluding library/font overhead |

UNVERIFIED — These ranges overlap in how libraries account for memory and must not be summed as a validated allocation model. Their purpose is to show that tuning is necessary and that large optional features can exhaust headroom.

UNVERIFIED — Record minimum free internal heap, largest free block, stack high-water marks, packet-allocation failures, DNS queue occupancy, and NAPT exhaustion. Keep Bluetooth disabled unless independently required.

### 8.2 Four-megabyte partition arithmetic

VERIFIED — ESP-IDF requires partition alignment, reserves a flash sector for the partition table, and uses an 8 KiB OTA-data partition. Application offsets have alignment requirements. [docs.espressif](https://docs.espressif.com/projects/esp-idf/en/stable/esp32c3/api-guides/partition-tables.html)

UNVERIFIED — Calculated constraints, assuming a 64 KiB prefix for bootloader/table/configuration and excluding filesystem overhead:

| Asset interpretation | Sector-rounded asset bytes | Remaining for app area |
|---|---:|---:|
| 2.7 MB = 2,700,000 bytes | 2,703,360 | 1,425,408 bytes |
| 2.7 MiB ≈ 2,831,156 bytes | 2,834,432 | 1,294,336 bytes |

UNVERIFIED — With two app slots, each image is limited to roughly 0.6–0.68 MiB before filesystem overhead and additional margins. A simple layout using 64 KiB-sized slot increments would allow only 640 KiB per slot for decimal MB, or 576 KiB for 2.7 MiB. This is a conservative layout example, not the exact optimum.

UNVERIFIED — A possible single-app layout is:

| Region | Offset | Size |
|---|---:|---:|
| Bootloader, partition table, NVS, reserved configuration | `0x000000` | `0x010000` total prefix |
| Application | `0x010000` | `0x130000` = 1,245,184 bytes |
| Static-data image | `0x140000` | `0x2C0000` = 2,883,584 bytes |

UNVERIFIED — This ends exactly at 4 MiB. Raw asset margin is about 184 KB for decimal 2.7 MB, but only about 52 KB for 2.7 MiB, before filesystem overhead. Whether the firmware fits the app slot is untested.

UNVERIFIED — A “single slot plus factory fallback” is not free: the fallback is another executable image. Never assume a full factory image, a full application image, a 2.7 MB data region, and recovery metadata fit merely because OTA is called “single-slot.”

UNVERIFIED — Recommendation: either drop conventional dual-slot OTA for this side goal, substantially reduce/precompress assets, or use a board with more flash. Keep the flash-layout calculation CSV as a reproducible sizing aid, not proof of a deployable partition image.

### 8.3 Filesystem choice

| Option | Assessment |
|---|---|
| LittleFS | VERIFIED — Designed for embedded flash, with power-failure resilience and wear leveling. UNVERIFIED — Preferred writable filesystem candidate, subject to generated-image size and chosen component version.  [docs.espressif](https://docs.espressif.com/projects/esp-idf/en/latest/esp32c3/api-guides/file-system-considerations.html) |
| SPIFFS | VERIFIED — Espressif warns that reliable usable capacity is only around 75% and that garbage collection can cause long writes. Poor fit for a nearly full 2.7 MB region.  [docs.espressif](https://docs.espressif.com/projects/esp-idf/en/stable/esp32c3/api-reference/storage/spiffs.html) |
| FATFS | VERIFIED — Supported with optional flash wear leveling. UNVERIFIED — Useful for compatibility, but metadata, cluster sizing, and wear-leveling overhead must be measured.  [docs.espressif](https://docs.espressif.com/projects/esp-idf/en/stable/esp32/api-reference/storage/fatfs.html) |
| Read-only packed asset partition | UNVERIFIED — Attractive for immutable content: fixed manifest plus offsets, minimal filesystem overhead, no runtime writes. Requires custom tooling and validation. |

UNVERIFIED — There is no defensible universal mount-time figure: it depends on filesystem, configuration, file count, and recovery state. Measure clean boot and interrupted-update recovery.

### 8.4 Serving the static bundle

VERIFIED — `esp_http_server` provides configurable task stack, socket limits, and response APIs. Existing router code already streams embedded page content in chunks. [github](https://github.com/martin-ger/esp32_nat_router/blob/master/CLAUDE.md)

UNVERIFIED — Recommended initial configuration:

- Stream from flash in 2–8 KiB buffers.
- Limit HTTP concurrency to a small measured number, initially two to four sockets.
- Keep bulk serving lower priority than network control and switch handling.
- Use precompressed assets with correct `Content-Encoding`, MIME type, and `Vary`.
- Use long-lived immutable cache headers only for content-addressed/versioned assets.
- Keep status/admin responses uncached.
- Implement byte-range requests explicitly if required; do not assume automatic range support.
- Set connection, header, URI, and idle-time limits.
- Do not load the 2.7 MB bundle into RAM.

UNVERIFIED — At an assumed useful application throughput of 1–5 Mbps, transferring 2.7 MB takes roughly 22–4.3 seconds before request overhead. This is a sizing scenario, not a measured SoftAP benchmark.

UNVERIFIED — Serve the bundle while simultaneously measuring DNS latency, Remote Play jitter, switch-off latency, and heap minima. Flash erases/writes during rule or firmware updates need their own stress case; static reading is not the worst case.

### 8.5 Power, antenna, USB, and security features

VERIFIED — C3 exposes native USB Serial/JTAG functionality, but this is not a general-purpose USB-OTG peripheral suitable for treating the board as an arbitrary USB network adapter. [github](https://github.com/espressif/esp-iot-bridge/blob/master/components/iot_bridge/User_Guide.md)

UNVERIFIED — USB-C connector presence does not establish regulator quality, ESD protection, USB wiring, or power margin. Test supply dips during Wi-Fi transmit bursts and simultaneous OLED activity.

UNVERIFIED — Antenna quality and enclosure placement are unresolved for the unidentified board. Measure RSSI, retransmissions, and throughput in the intended enclosure and orientation; a ceramic antenna or tiny PCB is not itself proof of poor or good range.

UNVERIFIED — No reliable board-level thermal or current measurement was established. Measure idle AP, two-client local streaming, AP+STA routing, and flash-update peaks. Do not substitute deep-sleep marketing current for active-router consumption.

VERIFIED — C3 supports Secure Boot v2 and flash encryption. Secure-boot images require padding/signature storage; enabling security features can also increase bootloader space requirements. [docs.espressif](https://docs.espressif.com/projects/esp-idf/en/latest/esp32c3/security/secure-boot-v2.html)

UNVERIFIED — Include their final signed/encrypted build artifacts in partition testing. Flash encryption does not require doubling the asset partition, but data-encryption flags, NVS-key storage, bootloader size, alignment, and recovery restrictions need explicit planning. Enable irreversible production settings only after recovery/update testing.

***

## 9. Software architecture and operations

### 9.1 Framework selection

| Approach | Assessment |
|---|---|
| ESP-IDF minimal application | UNVERIFIED — Best control over lwIP build configuration, hooks, state transitions, and memory use. Recommended. |
| Arduino-only sketch | VERIFIED — Adequate SoftAP API exists. REPORTED — NAPT availability has historically depended on core/library builds, and missing symbols have occurred. UNVERIFIED — Less suitable for a source-audited firewall unless the bundled IDF build is controlled.  [docs.espressif](https://docs.espressif.com/projects/arduino-esp32/en/latest/libraries/wifi.html) |
| Fork of `esp32_nat_router` | VERIFIED — Rich prior art, including C3, ACLs, OLED, reservations, and capture. UNVERIFIED — Fastest prototype, but remove unrelated features and change permissive/recovery defaults.  [github](https://github.com/martin-ger/esp32_nat_router) |
| ESP-IoT-Bridge | VERIFIED — Vendor router baseline with explicit component/version history. UNVERIFIED — Useful connectivity substrate, not a complete security policy implementation.  [github](https://github.com/espressif/esp-iot-bridge/blob/master/examples/wifi_router/README.md) |

UNVERIFIED — Pin IDF version, router/component commit, toolchain, dependencies, partition table, and `sdkconfig`. Save a build manifest and do not build production images from a floating `master`.

VERIFIED — ESP-IoT-Bridge’s current changelog and older user guide disagree about supported IDF ranges. The router’s README likewise contains older broad platform wording alongside newer C3 binaries. These are documentation-drift examples, not evidence that C3 is unsupported. [github](https://github.com/espressif/esp-iot-bridge/blob/master/components/iot_bridge/User_Guide.md)

### 9.2 Tasks and long uptime

UNVERIFIED — Suggested organization:

- Keep Wi-Fi/lwIP priorities at framework-supported settings initially.
- Packet hooks perform bounded checks only.
- A control task owns state transitions.
- DNS has bounded queues and timeouts.
- HTTP/OLED/logging run below critical control work.
- Configuration parsing and flash writes run outside packet callbacks.
- Use preallocated caches/tables where practical.
- Monitor heap fragmentation, not just free-byte totals.
- Configure watchdogs so a wedged control path leads to locked recovery, not blind restart-online.

VERIFIED — The reference router warns that lwIP routes/NAPT/netif state must be accessed on the correct TCP/IP execution context rather than walked unsafely from console or HTTP tasks. [github](https://github.com/martin-ger/esp32_nat_router/blob/master/CLAUDE.md)

### 9.3 Time, logs, updates, and privacy

VERIFIED — “No RTC” needs qualification: the C3 has an RTC timer that can retain time across some resets, but power-on resets clear it. A typical tiny board does not thereby provide battery-backed calendar time. [docs.espressif](https://docs.espressif.com/projects/esp-idf/en/v6.0.2/esp32c3/api-reference/system/system_time.html)

UNVERIFIED — Use monotonic timestamps and boot/session identifiers in offline logs. Mark wall-clock time invalid until established. Do not silently disable TLS certificate validation because offline time is unknown.

UNVERIFIED — Default logging should contain state changes, aggregate drop counters, memory minima, and faults—not persistent DNS histories. Use a bounded RAM ring buffer; allow explicit diagnostic export. Avoid per-query flash writes.

UNVERIFIED — Updates should be signed, verified before activation, and available by local upload as well as an authorized online path. If conventional OTA is dropped, document USB recovery and the consequences of interrupted in-place application updates. Asset updates must also be atomic or recoverable; app OTA does not automatically make a separate asset partition transactional.

### 9.4 Regulation

VERIFIED — EU harmonized conditions include the 2400–2483.5 MHz band with a 100 mW EIRP limit for the relevant wideband-data category, alongside spectral-density and interference-mitigation requirements. [eur-lex.europa](https://eur-lex.europa.eu/legal-content/DE/TXT/?uri=CELEX:32025D0105)

UNVERIFIED — Configure the correct country/channel policy, avoid unauthorized channel/power combinations, and include antenna gain when evaluating EIRP. For first interoperability tests, channels 1, 6, or 11 avoid some region-specific client complications.

VERIFIED — RED covers radio equipment’s market availability and putting into service. Its professional R&D evaluation-kit exclusion is specific, not a blanket exemption for every home-built access point. [eur-lex.europa](https://eur-lex.europa.eu/eli/dir/2014/53/)

UNVERIFIED — Prefer traceable certified hardware and retain its RF conditions. A module’s certification does not automatically settle compliance of an arbitrary finished product, modified antenna, or commercial device. Obtain a specific conformity assessment before distribution.

***

## 10. Optional hostname and URL-path filtering

### 10.1 What remains observable

| Signal | Assessment |
|---|---|
| DNS query name | VERIFIED — Visible to the local DNS service when clients use it; not available there for arbitrary encrypted external resolution.  [developers.google](https://developers.google.com/speed/public-dns/docs/dns-over-tls) |
| TLS SNI without ECH | VERIFIED — The ordinary ClientHello can expose the requested server name; it is not an HTTP URL path. ECH is designed to protect that information.  [rfc-editor](https://www.rfc-editor.org/rfc/rfc9849.html) |
| TLS with ECH | VERIFIED — ECH protects the inner ClientHello/SNI. The outer name is not a reliable substitute for the intended origin.  [rfc-editor](https://www.rfc-editor.org/rfc/rfc9849.html) |
| ECH configuration via DNS | VERIFIED — RFC 9848 defines its conveyance using HTTPS/SVCB records.  [rfc-editor](https://www.rfc-editor.org/info/rfc9848/) |
| QUIC/HTTP/3 | UNVERIFIED — Treat as an additional protocol/parser burden, not as plain HTTP or an automatic source of usable hostname policy. No QUIC decryption design is proposed. |
| Destination IP | UNVERIFIED — Always useful for endpoint policy, but ambiguous for shared hosting and changing infrastructure. |
| Plain HTTP Host/path | UNVERIFIED — Can be parsed for genuinely unencrypted HTTP, but requires stream handling and strict bounds. It covers only that traffic class. |

UNVERIFIED — Subdomain-specific DNS policy is not fundamentally difficult once a correct name matcher exists. It mainly requires explicit precedence between parent-domain and child-domain exceptions.

UNVERIFIED — SNI-based enforcement adds TCP reassembly, split-record handling, timeouts, resource-exhaustion cases, and ECH limitations. It is not recommended as a baseline C3 feature.

UNVERIFIED — Plain-HTTP path filtering may help a narrowly known local application, but it is not meaningful as a general modern-web path firewall. Keep the baseline at IP/CIDR and locally observed DNS policy.

### 10.2 Off-device helper

UNVERIFIED — A Raspberry Pi or established router-based DNS filter offers larger lists, mature parsers, better update tooling, and less pressure on C3 RAM. It does not by itself eliminate DoH, cached-IP, VPN, or shared-hosting limitations.

UNVERIFIED — If the helper lives upstream, hard-off mode must still preserve local DNS on the C3. If it becomes essential for policy, helper failure must close forwarding rather than revert to unfiltered upstream DNS.

VERIFIED/UNVERIFIED — TLS interception is excluded. Android apps targeting newer API levels do not automatically trust user-added CAs, and applications can apply pinning; therefore installing a user CA is not a general solution. No supported PS5 general-purpose CA-installation path was established here, so one must not be assumed. No foreign-certificate impersonation or TLS-breaking approach is proposed. [developer.android](https://developer.android.com/privacy-and-security/security-config)

***

## 11. Conclusion and decision gates

### 11.1 Go/no-go verdict per phase

| Phase / goal | Verdict |
|---|---|
| Phase 1A: secure offline AP, DHCP, local administration, two connected clients | UNVERIFIED — GO for prototype. The underlying capabilities are documented; verify the exact board and both clients.  [docs.espressif](https://docs.espressif.com/projects/esp-idf/en/v5.4.4/esp32c3/api-guides/wifi.html) |
| Phase 1B: reliable offline Remote Play | UNVERIFIED — CONDITIONAL GO. First prove fresh-session startup and sustained local streaming with WAN physically unavailable. |
| Phase 1C: universal Android retention through wildcard DNS and 204 | UNVERIFIED — NO-GO as a guarantee. Keep only as a controlled compatibility experiment. |
| Phase 2A: IPv4 AP+STA/NAPT with IP ACLs and local DNS blocklist | UNVERIFIED — CONDITIONAL GO, provided source pinning, independent forwarding gate, IPv6 policy, and fault testing are completed. |
| Phase 2B: fail-closed security appliance | UNVERIFIED — NO-GO until capture-based boot/off/reconnect/crash/update acceptance tests pass. Stock router defaults do not meet the requirement.  [github](https://github.com/martin-ger/esp32_nat_router/wiki/Firewall) |
| Phase 2C: complete whole-domain enforcement with unrestricted encrypted internet | UNVERIFIED — NO-GO. The gateway cannot reliably identify every origin under encrypted resolution/ECH/shared hosting without changing the allowed-connectivity model. |
| Side goal: generic 2.7 MB static hosting, no conventional dual-slot OTA | UNVERIFIED — CONDITIONAL GO after binary/filesystem sizing and concurrency tests. |
| Side goal: same assets plus practical dual-slot OTA on 4 MB | UNVERIFIED — NO-GO by default; reopen only with measured compressed assets and app images that fit with margin. |
| Optional HTTPS URL-path filtering | VERIFIED — Outside the permitted passive visibility and excluded from this design.  [rfc-editor](https://www.rfc-editor.org/info/rfc8446/) |

### 11.2 Ranked risks

1. UNVERIFIED — Android/application routing behavior: association, validation, mobile fallback, and app-local traffic are independent. This is the primary functional uncertainty.
2. UNVERIFIED — Local Remote Play airtime and latency: one 2.4 GHz radio may be inadequate at the desired quality even if basic NAT works.
3. UNVERIFIED — Overstating domain enforcement: a DNS blocklist is not a comprehensive origin firewall.
4. VERIFIED/UNVERIFIED — Fail-open defaults and transitions: permissive ACL defaults, non-IPv4 bypass, broad management binding, and factory reset behavior require deliberate changes. [github](https://github.com/martin-ger/esp32_nat_router/wiki/Firewall)
5. UNVERIFIED — Flash pressure: 2.7 MB assets compete directly with OTA, recovery, security padding, and firmware growth.
6. UNVERIFIED — Packet-buffer/NAPT exhaustion and fragmentation: two devices do not imply a small flow count.
7. VERIFIED/UNVERIFIED — Channel migration and multicast loss: documented radio behavior can disrupt discovery or streaming. [docs.espressif](https://docs.espressif.com/projects/esp-idf/en/v5.4.4/esp32c3/api-guides/wifi.html)
8. UNVERIFIED — Unknown board quality: antenna, regulator, actual panel wiring, and flash capacity are not established by marketplace naming.
9. UNVERIFIED — DNS correctness and cached sinkhole transitions: a minimal captive-portal responder is not a production DNS proxy.
10. VERIFIED/UNVERIFIED — Maintenance and documentation drift: pin source versions and audit advisories rather than assuming old builds or wiki defaults remain suitable. [github](https://github.com/espressif/esp-idf/releases/tag/v5.5.7)

### 11.3 Experiments to run on real hardware

| Priority | Experiment | Pass condition / recorded evidence |
|---|---|---|
| 1 | Identify board, flash, display, and free GPIO | UNVERIFIED — Flash ID/capacity recorded; display border/corner test correct; schematic/pin map saved. |
| 2 | Offline WPA2 AP with phone and PS5 | UNVERIFIED — Both associate, renew DHCP, and communicate without any upstream network. |
| 3 | Admission policy | UNVERIFIED — Third client cannot obtain useful service; spoofing/randomized-MAC limitations documented; cap remains two. |
| 4 | Local discovery | UNVERIFIED — Test ARP, unicast, broadcast, mDNS, SSDP, and PS5 discovery with phone awake/asleep. |
| 5 | Remote Play state matrix | UNVERIFIED — Test first setup online, new session offline, continuing session after WAN removal, rest wake, app restart, console reboot, and license-dependent game launch. Record exact versions. |
| 6 | Android retention A/B/C | UNVERIFIED — Compare normal DNS failure, type-correct sinkhole, and sinkhole plus selective 204; separately log association, validation, default network, and app traffic. |
| 7 | Android settings matrix | UNVERIFIED — Repeat with mobile data on/off, Private DNS automatic/strict/off, VPN on/off, screen off, reboot, and OEM automatic switching. |
| 8 | Cache transition | UNVERIFIED — Switch offline→online while using several synthetic names; measure recovery without and with Wi-Fi reconnect. |
| 9 | NAPT and traffic benchmark | UNVERIFIED — Measure TCP/UDP, both directions, multiple packet sizes, latency/jitter, active mappings, and allocation failures—not throughput alone. |
| 10 | Channel and uplink changes | UNVERIFIED — Exercise STA scans, upstream channel changes, DHCP renewal, router restart, and uplink loss while streaming locally. |
| 11 | DNS conformance | UNVERIFIED — Test A/AAAA/CNAME/HTTPS/SVCB, long/compressed/malformed names, EDNS, UDP truncation, TCP fallback, timeouts, and response-source validation. |
| 12 | Policy bypass matrix | UNVERIFIED — Test ordinary external DNS, TCP DNS, encrypted resolvers, cached/literal IPs, alternate ports, and IPv6; document precisely what is and is not enforced. |
| 13 | Fail-closed capture | UNVERIFIED — Upstream capture during boot, switch-off, reconnect, brownout, watchdog reset, corrupt config, missing rules, and interrupted update meets the stated packet/timing criteria. |
| 14 | Upstream-LAN/admin isolation | UNVERIFIED — Clients cannot reach protected home-LAN destinations; upstream clients cannot access admin, resolver, capture, or console services. |
| 15 | Hosting stress | UNVERIFIED — Serve the full bundle while streaming and querying DNS; verify file integrity, response latency, heap minima, and switch timing. |
| 16 | Endurance and power | UNVERIFIED — Multi-day load, supply-dip testing, repeated transitions, and interrupted writes cause no policy loss or progressively declining largest-free-block size. |

UNVERIFIED — Use an upstream router capture or mirrored Ethernet port behind the upstream AP for authoritative forwarded-traffic evidence. Add a separate Wi-Fi monitor capture where channel changes and reassociation matter. On Android, collect network capabilities/route information and app behavior with a controlled diagnostic app or development tools. Replace the PS5 with scripted traffic clients for repeatable stress tests, then repeat the critical scenarios with the PS5 itself.

### 11.4 Additional topics found

| Additional topic | Relevance | Evidence and implication |
|---|---|---|
| Wi-Fi security fixes in the selected release family | High | VERIFIED — IDF 5.5.7 release notes include fixes involving broadcast deauthentication and protected management-frame interoperability. Re-test WPA3/PMF after upgrades; do not assume security updates are radio-behavior neutral.  [github](https://github.com/espressif/esp-idf/releases/tag/v5.5.7) |
| lwIP/DHCP/DNS vulnerability maintenance | High | VERIFIED — Espressif maintains vulnerability information including lwIP issues and newer DHCP/DNS parser entries. UNVERIFIED — Exact applicability and fixed versions must be checked for the locked build; this report does not certify it vulnerability-free.  [documentation.espressif](https://documentation.espressif.com/projects/esp-idf/en/latest/esp32/security/vulnerabilities.html) |
| Intra-BSS traffic can bypass lwIP isolation attempts | High | REPORTED — A C5 issue describes forwarding before application hooks. Validate C3 behavior before assuming packet hooks control downstream client isolation or every local flow.  [github](https://github.com/espressif/esp-idf/issues/19427) |
| Factory-reset recovery can erase security policy | High | VERIFIED — Reference firmware reset clears ACLs, reservations, credentials, and passwords. Recovery must remain offline/locked.  [github](https://github.com/martin-ger/esp32_nat_router/wiki/Hardware) |
| Multi-interface DNS state | Medium–high | REPORTED — An ESP-IDF issue describes DNS-server state being cleared across multiple interfaces and discusses configuration remedies. Keep local DNS independent from mutable upstream resolver state.  [github](https://github.com/espressif/esp-idf/issues/6270) |
| Android 16 portal UI regression reports | Medium–high | REPORTED — An Espressif report concerns a specific Samsung/Android build failing to open a portal automatically. This is not proof of a universal Android 16 association defect.  [github](https://github.com/espressif/esp-idf/issues/19354) |
| PS5 firmware can change local control behavior | Medium | REPORTED — A homebridge issue describes changed rest-mode behavior after previously working operation. UNVERIFIED — Do not attribute every report to a confirmed firmware regression; retain versioned regression tests.  [github](https://github.com/kopiro/homebridge-playstation/issues/160) |
| Existing router management feature expansion | High | VERIFIED — Current router code includes optional console, capture, MQTT, VPN, and other services. Minimize compiled/enabled attack surface rather than assuming a small MCU implies a small exposed service set.  [github](https://github.com/martin-ger/esp32_nat_router/blob/master/CLAUDE.md) |
| Open-source licensing | Medium | VERIFIED — ESP-IDF includes components under multiple licenses, and component-specific headers take precedence. Review the chosen router fork and redistributed asset licenses separately.  [docs.espressif](https://docs.espressif.com/projects/esp-idf/en/stable/esp32/COPYRIGHT.html) |
| PS5 terms and generic hosting side goal | Medium | VERIFIED — Sony’s system-software terms restrict unauthorized software and security circumvention; regional terms and applicable law matter. UNVERIFIED — Generic local file hosting alone does not establish a violation. This report has assessed hosting resources only, not exploit execution, deployment, or circumvention.  [playstation](https://www.playstation.com/en-us/legal/ps5-ssla/) |
| RF/product compliance beyond firmware | Medium–high | VERIFIED — EU spectrum conditions and RED obligations remain relevant to the finished radio equipment. A home-built designation is not a universal exemption.  [eur-lex.europa](https://eur-lex.europa.eu/legal-content/DE/TXT/?uri=CELEX:32025D0105) |