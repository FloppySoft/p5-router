🇬🇧 [English](USER_MANUAL.md) · 🇩🇪 [Deutsch](USER_MANUAL.de.md) · 🇪🇸 [Español](USER_MANUAL.es.md) · 🇫🇷 [Français](USER_MANUAL.fr.md) · 🇨🇳 [中文](USER_MANUAL.zh-CN.md) · 🇯🇵 [日本語](USER_MANUAL.ja.md) · 🇧🇷 [Português](USER_MANUAL.pt-BR.md)

# airtrap — Manual do Usuário

airtrap é um roteador Wi-Fi de bolso **airgap-first** com filtragem para TVs, consoles e dispositivos IoT. Ele sempre inicia offline e só acessa a internet quando você permite.

---

## 1. Hardware compatível

- **ESP32-C3 SuperMini OLED** (`0.42"` `72×40` SSD1306) — alvo principal; também funciona sem tela.
- **ESP32-C6** e **ESP32-S3** — sem tela (4 MB+ flash; ainda não testadas em hardware real).
- **Não compatíveis:** ESP32 clássico, ESP32-S2, ESP32-C2, ESP32-H2.

---

## 2. Gravando o firmware

### Opção A — Web Flasher (recomendado, sem instalar nada)

1. Abra **[https://floppysoft.github.io/airtrap/](https://floppysoft.github.io/airtrap/)** no Chrome, Edge ou Brave.
2. Conecte a placa com um cabo USB de **dados** (cabos apenas de carga não funcionam).
3. Clique em **Connect & Install** e selecione a porta serial.
   - **Placa nova:** marque **Erase device**.
   - **Atualização:** deixe desmarcado para manter suas configurações.
4. O Web Flasher detecta automaticamente **ESP32-C3**, **ESP32-C6** ou **ESP32-S3** e instala o firmware correto.
5. **Não conecta?** Segure **BOOT**, toque em **RST**, solte **BOOT** e tente novamente.

### Opção B — Gravação manual

Baixe `airtrap-v*-<chip>-full.bin` em [GitHub Releases](https://github.com/FloppySoft/airtrap/releases) e grave no offset `0x0` com `esptool.py` ou outra ferramenta ESP.

---

## 3. Configuração inicial

1. Conecte seu celular ou notebook à rede Wi-Fi:
   - **SSID:** `airtrap`
   - **Senha:** `airtrap!`
2. Abra **`http://airtrap.local/`** (ou **`http://192.168.77.1/`** se `.local` não funcionar).
3. **Defina uma senha de administrador** (*Options → Admin Security*). Ela começa desativada para facilitar o primeiro uso — ative-a em redes compartilhadas.
4. **Configure seu Wi-Fi doméstico** (*Options → Upstream Wi-Fi*): clique em **Scan**, escolha seu roteador, digite a senha e clique em **Save AP**.
5. **Conecte e fixe seu dispositivo alvo** (TV, console ou IoT) no Wi-Fi `airtrap` e atribua o perfil **Target** em **Target Config**. Isso libera:
   - o endereço dinâmico **`target.local`** (acompanha mudanças de IP),
   - **Training Mode** e
   - **Target Quicklinks**.

---

## 4. Botão de internet e controles

- **Todo boot começa offline (`OFFLINE_LOCAL`).** O tráfego local continua funcionando, mas nada acessa a internet.
- **Ligar/desligar internet:** aperte o botão físico **`BOOT`** (alternância momentânea na SuperMini OLED). Ao desligar, a internet é cortada imediatamente.
- **Botão no topo:** ao lado do indicador de status você também pode ligar/desligar pela interface web quando o botão físico permitir.
- **Opções extras (*Options*):**
  - *Persist internet state on reboot* — lembra o estado da internet após reiniciar.
  - *Require hardware button to enable internet* — desmarque para ligar a internet somente pela web (defina uma senha de admin antes!).
  - *Button GPIO* *(apenas placas headless C6/S3)* — permite remapear o pino do botão físico (pinos USB reservados são rejeitados e a troca desliga a internet por segurança).

---

## 5. Firewall, listas de bloqueio e Training Mode

No primeiro uso a **política começa vazia** para não bloquear nada sem você escolher.

### Modos (*Firewall*)

- **Blocklist** — permite internet exceto IPs, CIDRs e domínios correspondentes. Use **Exceptions (Whitelist)** para liberar subdomínios específicos de um domínio bloqueado.
- **Whitelist (Default-Deny)** — bloqueia tudo exceto o que você liberar explicitamente.
- **Reverse-DNS raw-IP check (PTR)** *(desativado por padrão)* — verifica conexões diretas por IP via DNS reverso contra a blocklist.

### Listas pré-configuradas

1. Abra **Firewall** e marque um ou mais presets (consoles, TVs, anúncios/telemetria).
2. Clique em **Apply Filter Lists**.
3. Listas grandes são compiladas no navegador para o slot binário Policy v2 de 512 KiB (~18.000–20.000 domínios típicos).

### Training Mode

1. Fique online com um dispositivo alvo **fixado**.
2. Ative **Training Mode** em **Firewall**.
3. Toda consulta DNS não correspondente do alvo é **bloqueada** e listada em **Traffic**.
4. Clique em cada domínio em **Traffic** para permitir ou bloquear e desligue o Training Mode ao terminar.

### Backup e restauração

Exporte e importe suas regras direto em **Firewall** como **JSON**, **TXT** ou via **área de transferência**. Use exportação binária para políticas muito grandes.

---

## 6. Quicklinks e Target Config

- **Target Config** permite fixar dispositivos conectados (`target` / `phone` / `dev`) e ajustar o hostname alvo (padrão: `target.local`).
- **Quicklinks** guarda até 16 atalhos HTTP/HTTPS locais (web, SSH etc.) que seguem o IP do dispositivo fixado e testam se cada porta responde.

---

## 7. Opções do display (OLED)

Em placas com OLED, abra *Options → Display (OLED)*:

- **Screensaver (rotating AT logo)** — mostra o logo animado `AT` quando ocioso.
- **Traffic only (hide stats lines)** — usa todas as 5 linhas para o log ao vivo (texto branco no preto).
- **Show allowed traffic (`A:` prefix)** — mostra também as consultas DNS permitidas.

Se nenhuma tela OLED for detectada no boot, o airtrap roda em modo headless e desabilita essas opções automaticamente.

---

## 8. Solução de problemas e reset

- **Esqueceu a senha?** **Segure o botão `BOOT`** para restaurar os padrões de fábrica (limpa configurações e senha).
- **Mostra `FAULT` / LED piscando rápido:** verifique **Router Status** — normalmente conflito de sub-rede com `192.168.77.0/24` ou erro na política.
- **Sem internet após apertar o botão:** confira SSID/senha em *Options → Upstream Wi-Fi* e veja se **Router Status** exibe `ONLINE_FILTERED`.
- **Web Flasher não conecta:** teste outro cabo USB de *dados*, feche monitores seriais ou segure **BOOT**, toque em **RST** e solte **BOOT** antes de clicar em **Connect & Install**.
- **Após atualizar o firmware:** mudanças maiores de configuração podem redefinir os ajustes uma vez — exporte suas listas antes de grandes atualizações.

---

## Mais documentação

- [README.pt-BR.md](../../README.pt-BR.md) — visão geral do projeto
- [architecture.md](../../architecture.md) — arquitetura do sistema e firewall (inglês)
- [features.md](../../features.md) — recursos técnicos e segurança (inglês)
- [DEV_MANUAL.md](DEV_MANUAL.md) — comandos de desenvolvimento e build (inglês)
