🇬🇧 [English](README.md) · 🇩🇪 [Deutsch](README.de.md) · 🇪🇸 [Español](README.es.md) · 🇫🇷 [Français](README.fr.md) · 🇨🇳 [中文](README.zh-CN.md) · 🇯🇵 [日本語](README.ja.md) · 🇧🇷 [Português](README.pt-BR.md)

# airtrap Router

[![Buy me a Gemini subscription](https://img.shields.io/badge/Sponsor-Buy%20me%20a%20Gemini%20subscription-ea4aaa?logo=githubsponsors&logoColor=white)](https://github.com/sponsors/FloppySoft)

**Sua cafeteira precisa de um app? Fofo.**

<p align="center">
  <img src="docs/assets/airtrap-oled-animated.svg" alt="PCB animada do airtrap: a tela OLED 72×40 registra domínios bloqueados em Training Mode" width="280">
  <br>
  <sub>Este roteador pode ser seu por um punhado de dólares.</sub>
</p>

**Roteador ESP32 airgap-first** para a Internet of Shit. Coloque-o entre sua TV, console ou gadget IoT e a internet: ele mostra exatamente com quem seus dispositivos estão falando e deixa você ensiná-lo o que bloquear ou usar blocklists pré-instaladas.

Pense em **Pi-hole, mas sem sacrificar um fim de semana com arquivos de configuração**. Sem Raspberry Pi, sem Docker, sem YAML. Grave, conecte no Wi-Fi, abra o painel admin. Pronto.

<p align="center">
  <img src="docs/assets/airtrap-hero.svg" alt="Sua TV, console e dispositivos IoT enviam tráfego DNS e IPv4 pelo airtrap. Destinos permitidos chegam à internet; anúncios, telemetria e rastreadores são bloqueados. Offline por padrão." width="960">
</p>

Feito para o **ESP32-C3 SuperMini OLED** (`0.42"` `72×40` SSD1306) e também placas headless **C3**, **C6** e **S3**. ESP32, ESP32-S2, ESP32-C2 e ESP32-H2 não são suportados. O Web Flasher escolhe o build certo automaticamente.

<p align="center">
  <img src="docs/assets/supported-boards.svg" alt="Variantes ESP32 suportadas: ESP32-C3, ESP32-C6, ESP32-S3" width="480">
</p>

## Recursos

<p align="center">
  <img src="docs/assets/ui-gallery.gif" alt="Interface mobile do airtrap: Quicklinks, Firewall training, Firewall, Exceptions" width="320">
</p>

- **Pronto para uso.** Presets de blocklists para consoles, TVs e anúncios/telemetria. Um clique para ativar.
- **Instalação pelo navegador.** Grave direto pelo Chrome/Edge com o Web Flasher — sem toolchain.
- **Airgap-first.** Inicia offline; a internet só flui quando você aciona o botão físico. Firewall fail-closed.
- **Training Mode.** Acompanhe cada consulta DNS ao vivo no OLED e na interface; permita ou bloqueie na hora.
- **`target.local` + quicklinks.** Alias dinâmico que acompanha o IP do alvo, além de atalhos com teste de porta.
- **Fácil de fork.** Pacotes de perfil personalizam marca, presets e endpoints sem tocar no núcleo.

## Pontos fracos

- **Velocidade limitada.** Wi-Fi NAPT no ESP32-C3 funciona bem para filtragem e atualizações, não para downloads no talo ou jogos sensíveis a latência.
- **Armazenamento limitado.** 4 MB flash com slot Policy v2 de 512 KiB (~18k–20k domínios típicos pelo compilador do navegador; a API JSON legada limita a 1.024 domínios por lista). O log é um pequeno buffer em RAM.
- **Não é um roteador doméstico.** Feito para isolar e inspecionar poucos dispositivos, não para substituir seu roteador, Pi-hole da rede toda ou VPN. Somente IPv4.

## Início rápido

1. Abra o **[airtrap Web Flasher](https://floppysoft.github.io/airtrap/)** no Chrome/Edge/Brave.
2. Conecte sua placa (cabo USB de *dados*) e clique em **Connect & Install**.
   - Placa nova: marque **Erase device**. Atualização: deixe desmarcado para manter os ajustes.
   - Não conecta? Segure **BOOT**, toque em **RST**, solte **BOOT** e tente novamente.
3. Sem Chrome? Baixe `airtrap-v*-full.bin` em [Releases](https://github.com/FloppySoft/airtrap/releases).

Depois:

1. Conecte no Wi-Fi **`airtrap`** (senha `airtrap!`) e abra **`http://airtrap.local/`**.
2. **Defina uma senha de admin** (*Options → Admin Security*) — o painel começa aberto por padrão, o que só é charmoso numa rede confiável.
3. **Adicione seu Wi-Fi doméstico** em *Options → Upstream Wi-Fi* (Scan → escolher → senha → **Save AP**).
4. Conecte sua TV, console ou cafeteira ao `airtrap` e fixe-a em **Target Config** — isso libera `target.local`, Training Mode e quicklinks.

## Manuais

- **[Manual do Usuário](docs/manual/USER_MANUAL.pt-BR.md)** — gravação, configuração, botão físico, blocklists, Training Mode, backups, opções de tela e solução de problemas.
- **[Manual do Desenvolvedor](docs/manual/DEV_MANUAL.md)** — todos os comandos, builds multi-placa, gravação, testes, lint, forks e CI/releases (inglês).
- **[Arquitetura](architecture.md)** — componentes, tarefas, pipelines de firewall e DNS, armazenamento A/B e máquina de estados (inglês).
- **[Recursos e Guia Técnico](features.md)** — lista técnica, notas de segurança, fontes de blocklists e pacotes de perfil (inglês).

## Metodologia de desenvolvimento

Este projeto é **certificado SDD** ([Slop-Driven Development](https://gist.github.com/FloppySoft/5bce870eef126542f4a89f54bb06eaa1)). O ciclo é *red, red, green, green, reslop*.

É como TDD, só que o certificado é autoemitido e os testes pegam os erros da IA, não os seus. Fique tranquilo: **148 testes de host passando, cppcheck limpo** — slop rigorosamente verificado.

## Licença

[MITNC-1.1](LICENSE) (`LicenseRef-MITNC-1.1`, source-available). Blocklists da comunidade mantêm suas próprias licenças — veja [features.md](features.md#community-blocklists--licensing).
