# airtrap — Open Backlog & Future Ideas

Single consolidated tracker for unimplemented ideas and minor cleanup items left over after `v0.1.0`. Completed test plans, reviews, and initial design docs have been removed.

---

## 1. Future Features

### 1.1 Reboot-Persistent Admin Logins ("Remember This Device")
- **Context:** Page-reload persistence within the 30-min RAM session already exists (`GET /api/auth/session` + `HttpOnly` cookie), but rebooting or reflashing clears RAM sessions.
- **Idea:** Opt-in **"Remember this device"** checkbox on sign-in. Generate a 256-bit opaque token stored as a long-lived `HttpOnly; SameSite=Strict` cookie; persist only its **SHA-256 hash** in a bounded NVS table (e.g., key `rem_toks`, max 4 devices).
- **Safety:** Invalidate all remembered tokens on password change, and add a **Forget remembered devices** button in Admin Security.

### 1.2 Surgical Offline Captive Portal (with Optional RFC 8910 Option 114)
- **Context:** While `ONLINE_FILTERED`, DNS forwards normally upstream. While `OFFLINE_LOCAL`, unpinned clients default to `CLIENT_PROFILE_PHONE`, so every non-blocked domain currently redirects to `192.168.77.1`.
- **Idea:** Restrict offline `PORTAL_A` / `302` / `204` responses to known OS connectivity-check hostnames (`connectivitycheck.gstatic.com`, `connectivitycheck.android.com`, `clients3.google.com`, `captive.apple.com`, `www.msftconnecttest.com`, `www.msftncsi.com`, `detectportal.firefox.com`), returning `NXDOMAIN` for everything else while offline (policy-blocked domains still always return `NXDOMAIN` first).
- **Two options:**
  - *Option A (recommended):* Always surgical when offline.
  - *Option B:* Wildcard until a target device is pinned, then surgical.
- **Optional companion:** Advertise **RFC 8910 DHCP Option 114** (Captive Portal API) via lwIP's `LWIP_HOOK_DHCP_APPEND_EXTRA_OPTIONS`.

---

## 2. Minor Technical Backlog

| # | Area | Note |
|---|---|---|
| L1 | `components/policy/src/policy_format.c` | CRC covers payload only; extending CRC over the header is deferred to avoid breaking already-flashed `ATRP` v2 slots. |
| L4 | `components/esp_app/src/wifi_ap_sta.c` | Cache/debounce `wifi_ap_sta_find_mac_for_ip()` ARP lookup if DNS query latency ever becomes measurable. |
| L5 | `components/policy/src/policy_builder.c` | Legacy JSON builder uses `O(n²)` insertion sort (≤1,024 domains; binary path is sorted client-side). |
| L6 | `components/core/src/subnet_check.c` | Document that `ipv4_in_cidr(mask=0)` relies on `config_validate()` rejecting `/0`. |
| L7 | `domain_matcher.c` vs `config_schema.c` | `_` is allowed in DNS domains (valid for SRV/records) and rejected in hostnames — keep as-is unless unifying. |
| L9 | `components/policy/src/firewall_eval.c` | Upstream DHCP (`67→68`) carve-out has no source-IP constraint (consumed only by own DHCP client). |
| L10 | `components/esp_app/src/net_hooks.c` | Add a counter when the async PTR request queue is full and a pending packet waits for TTL expiry. |
| L11 | `src/main.c` | Initial `net_hooks` AP IP/mask (`192.168.77.1/24`) duplicates config defaults (synced immediately afterward). |
| L13 | `components/policy/CMakeLists.txt` | Optional: move `ipv4_*` helpers out of `core` so `policy` has zero dependency on `core`. |
| L15 | `web/app.js` | Minor style cleanup (`activeLabel` unused param, one static `innerHTML`). |
| L16 | `scripts/mock-router.mjs` | Document hardcoded open probe ports (`10101`/`8084`) or derive from configured links. |
| M11 | `web/app.js` / `scripts/check-js.mjs` | Hand-rolled multi-part TLD list (no full PSL); `check-js.mjs` is syntax-only (no ESLint). |
| Docs | `policy/assets/SOURCES.md` | Add explicit license notes for the tracked `kreesty`, `nukelord`, and `cjrb007` reference files. |
| Root | `Technical feasibility research with optional topics.md` | Optional: archive or remove root-level initial feasibility research dump if no longer needed. |
