# Community Blocklist Assets & Sources

This repository is licensed under **MITNC-1.1** (`LicenseRef-MITNC-1.1`, source-available). Copyleft (e.g., **GPL-3.0**) or large third-party raw lists are **not redistributed verbatim in git**. Run:

```bash
npm run fetch:lists
```

to download them locally into the gitignored `policy/assets/external/` directory before building if you want them merged into your local build. Offline builds work cleanly out of the box using the curated suffix-based presets in `profiles/airtrap/presets.json`.

## Tracked Reference Files (Permissive / Minimal)

| Local File | Source Repo | Raw URL | Notes |
|---|---|---|---|
| `kreesty-ps5-gameupdate-dnsblock.txt` | `kreesty/ps5-gameupdate-dnsblock` | https://raw.githubusercontent.com/kreesty/ps5-gameupdate-dnsblock/master/list | 7 PlayStation game-update CDN hostnames. |
| `nukelord-sony-playstation-telemetry.txt` | `NukelordPvP/block-console-servers` | https://raw.githubusercontent.com/NukelordPvP/block-console-servers/main/sony-playstation-telemetry.txt | 5 console/network telemetry hostnames. |
| `nukelord-sony-playstation.txt` | `NukelordPvP/block-console-servers` | https://raw.githubusercontent.com/NukelordPvP/block-console-servers/main/sony-playstation.txt | 2 game CDN endpoints. |
| `nukelord-sony-playstation-updates.txt` | `NukelordPvP/block-console-servers` | https://raw.githubusercontent.com/NukelordPvP/block-console-servers/main/sony-playstation-updates.txt | Regional PlayStation firmware update subdomains. |
| `cjrb007-ps5-dns-block.txt` | `cjrb007/ps5-dns-block` | https://raw.githubusercontent.com/cjrb007/ps5-dns-block/main/ps5-block | Merged PS5 blocklist (review `a192.d.akamai.net` before enabling). |

## External Downloaded Lists (`policy/assets/external/`, gitignored)

| Local File | Source Repo | Raw URL | License | Notes |
|---|---|---|---|---|
| `magicstuffcl-ps4-ps5-adguard.txt` | `MagicStuffCL/DnsblockListPS4PS5_Adguardhome` | https://raw.githubusercontent.com/MagicStuffCL/DnsblockListPS4PS5_Adguardhome/main/Ps4_PS5_dns.txt | GPL-3.0 | PS4 & PS5 AdGuard list (previously tracked; moved to fetch script for license hygiene). |
| `hagezi-native-lgwebos.txt` | `hagezi/dns-blocklists` | https://raw.githubusercontent.com/hagezi/dns-blocklists/main/wildcard/native.lgwebos-onlydomains.txt | GPL-3.0 | LG webOS native trackers, ads & ACR. |
| `hagezi-native-samsung.txt` | `hagezi/dns-blocklists` | https://raw.githubusercontent.com/hagezi/dns-blocklists/main/wildcard/native.samsung-onlydomains.txt | GPL-3.0 | Samsung Smart TV native trackers, ads & ACR. |
| `hagezi-native-roku.txt` | `hagezi/dns-blocklists` | https://raw.githubusercontent.com/hagezi/dns-blocklists/main/wildcard/native.roku-onlydomains.txt | GPL-3.0 | Roku native trackers & ads. |
| `okazakee-tv-blocklist.txt` | `Okazakee/tv-dns-blocklist` | https://raw.githubusercontent.com/Okazakee/tv-dns-blocklist/main/blocklist.txt | See upstream | Multi-platform Smart TV list (Sony Bravia, LG, Google TV, Samsung). |
| `furkan-bayrak-lg-safe.txt` | `furkan-bayrak/lg-tv-blocklist` | https://raw.githubusercontent.com/furkan-bayrak/lg-tv-blocklist/main/lists/safe-domains.txt | See upstream | Safe tier for LG webOS ads & telemetry. |
| `hkamran80-smart-tv.txt` | `hkamran80/blocklists` | https://raw.githubusercontent.com/hkamran80/blocklists/main/smart-tv.txt | See upstream | Multi-vendor Smart TV list (Sony Bravia, LG, Panasonic, Fire TV). |
| `peter-lowe-adservers.txt` | `pgl.yoyo.org` | https://pgl.yoyo.org/adservers/serverlist.php?hostformat=hosts&showintro=0&mimetype=plaintext | Attribution | Peter Lowe AdServer & Tracker list (~3.5k domains, very low breakage). |
| `adaway-hosts.txt` | `AdAway/adaway.github.io` | https://adaway.org/hosts.txt | CC BY 3.0 | AdAway default mobile ad & telemetry hosts list (~3k–7k domains). |

## Policy Limits (v2 Binary Format)

- Flash slot size (A/B): **524,288 B (512 KiB)** per slot (`1 MiB` `policy` partition)
- Format: **sorted label-reversed domains + `uint32_t` LE offset index** (`O(log N)` binary search via flash `mmap`)
- Web UI / binary upload: up to **25,000 domains** (practical ~18k–20k typical domains inside 512 KiB), **256 IPs**, **128 CIDRs** per section
- Legacy JSON HTTP body cap: **32,768 B (32 KiB)** (max 1,024 domains / 16 KiB pool per section)
