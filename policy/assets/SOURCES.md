# Community Blocklist Assets & Sources (`p5-router`)

This repository is licensed under **MITNC-1.1** (`LicenseRef-MITNC-1.1`, source-available). Non-Sony blocklists are intentionally omitted on `p5-router` to save flash memory and UI bundle size. Run:

```bash
npm run fetch:lists
```

to download the Sony/PlayStation external list locally into the gitignored `policy/assets/external/` directory before building. Offline builds work cleanly out of the box using the curated PlayStation presets in `profiles/ps5/presets.json`.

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
| `magicstuffcl-ps4-ps5-adguard.txt` | `MagicStuffCL/DnsblockListPS4PS5_Adguardhome` | https://raw.githubusercontent.com/MagicStuffCL/DnsblockListPS4PS5_Adguardhome/main/Ps4_PS5_dns.txt | GPL-3.0 | PS4 & PS5 AdGuard list (fetched via `npm run fetch:lists`, gitignored). |

## Policy Limits (`p5-router`, v2 Binary Format)

- Flash slot size (A/B): **65,536 B (64 KiB)** per slot (`128 KiB` `policy` partition at `0x100000`)
- Format: **sorted label-reversed domains + `uint32_t` LE offset index** (`O(log N)` binary search via flash `mmap`)
- Web UI / binary upload: up to **3,000 domains** / **56,000 B** domain pool, **256 IPs**, **128 CIDRs** per section
- Legacy JSON HTTP body cap: **32,768 B (32 KiB)** (max 1,024 domains / 16 KiB pool per section)
