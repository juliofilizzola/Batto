# Batto — Bluetooth Battery Tray ⚡

> Monitor nativo de bateria para dispositivos Bluetooth na bandeja do sistema: Windows 10/11 (C++ Win32) e Linux (C++, sem janela).

[![Release](https://img.shields.io/github/v/release/juliofilizzola/Batto?color=22C55E)](https://github.com/juliofilizzola/Batto/releases)
![Windows](https://img.shields.io/badge/Windows-11%20%7C%2010-0078D4?logo=windows)
![Linux](https://img.shields.io/badge/Linux-BlueZ%20%2B%20SNI-FCC624?logo=linux&logoColor=black)
[![Licença: MIT](https://img.shields.io/badge/Licen%C3%A7a-MIT-blue.svg)](LICENSE)

---

## 🖼 Capturas de Tela

**Cartão ao passar o mouse sobre o ícone na bandeja**

![Cartão de dispositivos ao passar o mouse](docs/screenshots/tray-flyout.png)

**Janela principal com dispositivos pareados**

![Janela principal do Batto](docs/screenshots/main-window.png)

---

## 🎯 Objetivo Principal

O **Batto** exibe o nível de bateria dos seus fones, mouses, teclados e controles Bluetooth **diretamente na área de notificação da barra de tarefas (System Tray)**, ao lado do relógio, sem a necessidade de manter janelas abertas ou clicar em menus.

### ⬇️ Download

Os instaladores e pacotes ficam na página de [**Releases**](https://github.com/juliofilizzola/Batto/releases). Windows e Linux têm releases separadas: as do Linux terminam em `-linux`. Baixe a mais recente do seu sistema:

| Sistema | Arquivo | Como instalar |
|---|---|---|
| Windows 10/11 | `Batto_Setup_vX.Y.Z.exe` | Execute o instalador |
| Arch / Garuda | `batto-X.Y.Z-1-x86_64.pkg.tar.zst` | `sudo pacman -U <arquivo>` |
| Outras distros Linux | código-fonte | veja [Linux](#-linux-garuda-arch-ubuntu) |

---

## ✨ Características

- **Ícone Único na Bandeja**: um anel dividido em segmentos, um por dispositivo visível. Cada segmento se preenche conforme a bateria e usa a cor da faixa. Renderizado via GDI+ em 16, 20, 24 e 32 px (DPI-aware).
- **Cartão ao Passar o Mouse**: ao apontar para o ícone do Batto, um cartão lista os dispositivos conectados e visíveis na barra, com anel, nome, status, percentual e horário da última leitura. Dispositivos desconectados não aparecem no cartão. Some sozinho quando o ponteiro sai.
- **Duplo Mecanismo de Leitura**:
  1. **Bluetooth Low Energy (GATT)**: Serviço de Bateria (UUID `0x180F`) e Característica (UUID `0x2A19`) com suporte a push notifications (`ValueChanged`).
  2. **Windows Device Property (PnP)**: Chave `DEVPKEY_Device_BatteryLevel` (`{104EA319-6EE2-4701-BD47-8DDBF425BBE5} 2`) para fones de ouvido Bluetooth clássicos (Hands-Free Profile) e dispositivos gerenciados pelo Windows.
- **Indicadores Visuais por Faixa**:
  - 🟢 **80% a 100%**: Bateria Alta (`#22C55E`)
  - 🔵 **40% a 79%**: Bateria Intermediária (`#38BDF8`)
  - 🟠 **20% a 39%**: Bateria Baixa (`#F59E0B`)
  - 🔴 **0% a 19%**: Bateria Crítica (`#EF4444`)
- **Notificações Inteligentes**: Alertas nativos ao atingir 20% e 10%, e ao conectar/desconectar, com mecanismo de debouncing contra spam.
- **Resiliência ao Explorer**: Monitora a mensagem `TaskbarCreated` e restaura automaticamente todos os ícones da bandeja caso o `explorer.exe` seja reiniciado ou trave.
- **Interface Moderna**: UI minimalista com cantos arredondados e controle individual de visibilidade e prioridade de cada dispositivo (Win32 no Windows, bandeja no Linux).
- **Tema e Transparência**: tema claro, escuro ou seguindo o sistema, e janela transparente com nível ajustável (0 a 100%). O mesmo fluxo e as mesmas chaves de configuração nas duas plataformas. Ao ligar ou desligar a transparência, a janela é recriada mantendo posição, tamanho e aba.
- **Execução Leve em Segundo Plano**: Inicia minimizado, consome quase zero de CPU e memória, e conta com menu de contexto completo em cada ícone.

---

## 🏗 Arquitetura dos Módulos

```
src/Batto.Native/        # App Windows (C++ Win32, WinRT para Bluetooth) — tray, flyout e janela
├── src/linux/           # App Linux (C++, sd-bus): BlueZ, StatusNotifierItem, hidraw, notificações

packaging/linux/         # PKGBUILD, atalho .desktop e regra udev
scripts/                 # install/uninstall do Windows e scripts/linux
docs/                    # Capturas de tela e guia do port Linux (linux-port.md)
```

---

## 🚀 Como Compilar e Executar

### Pré-requisitos
- Windows 10 (versão 2004+) ou Windows 11.

### Compilação e Testes (Linux)
```bash
scripts/linux/build.sh
ctest --test-dir src/Batto.Native/build/linux --output-on-failure
```

### Compilação do App Windows (C++)
```powershell
cmake -S src/Batto.Native -B src/Batto.Native/build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build src/Batto.Native/build
ctest --test-dir src/Batto.Native/build --output-on-failure
```
O executável `src\Batto.Native\build\Batto.exe` não precisa de runtime instalado. O instalador `Batto_Setup_*.exe` é gerado pelo workflow de release, com Inno Setup, a partir desse executável.

---

## 📦 Instalação e Desinstalação

### Instalação Rápida via PowerShell
Compile o app antes (veja [Compilação do App Windows](#compilação-do-app-windows-c)). O script instala o executável gerado em `src\Batto.Native\build`.
```powershell
.\scripts\install.ps1 -StartAfterInstall -EnableAutoStart
```
O script:
- Copia o executável para `%LOCALAPPDATA%\Programs\Batto\Batto.exe`.
- Cria o atalho no Menu Iniciar.
- Registra o Batto no painel **Aplicativos Instalados** do Windows para desinstalação padrão.
- Configura a inicialização automática com o Windows.

### Desinstalação Limpa
```powershell
.\scripts\uninstall.ps1
```
Ou diretamente pelo menu **Configurações do Windows > Aplicativos > Aplicativos Instalados > Batto > Desinstalar**.

---

## 🐧 Linux (Garuda, Arch, Ubuntu)

O app Linux é nativo em C++ (CMake e sd-bus), sem janela. O ícone da bandeja mostra o anel de bateria, o clique abre o cartão com os dispositivos conectados, e o menu tem os submenus **Dispositivos** e **Dispositivos ocultos**. Usa BlueZ (D-Bus), StatusNotifierItem e o protocolo HID++ dos receptores Logitech.

Requisitos: BlueZ 5.56 ou superior, um host de bandeja SNI (KDE Plasma, Waybar; no GNOME, a extensão AppIndicator), GTK 4 e `gtk4-layer-shell` (cartão do ícone). Para receptores Logitech, a regra udev.

### Instalação por usuário
```bash
scripts/linux/build.sh                 # compila com CMake, roda os testes e gera publish/linux-x64/batto
scripts/linux/install.sh               # instala em ~/.local (binário, atalho e ícone)
scripts/linux/install.sh --with-udev   # também instala a regra udev do receptor Logitech (sudo)
scripts/linux/uninstall.sh             # remove a instalação; --purge remove também as configurações
```
Para compilar: cmake 3.25 ou superior, ninja, g++ com C++20, pkg-config, os headers do libsystemd, do GTK 4 e do `gtk4-layer-shell`. No Debian/Ubuntu: `libsystemd-dev libgtk-4-dev libgtk4-layer-shell-dev`. No Arch: `systemd gtk4 gtk4-layer-shell`.

### Arch / Garuda (pacote local)
```bash
cd packaging/linux && makepkg -si
```
O pacote depende de `bluez`, `systemd-libs`, `gtk4` e `gtk4-layer-shell`.

### Clique, cartão e menu
- **Clique esquerdo no ícone:** abre ou fecha o cartão com os dispositivos conectados e visíveis, com anel, nome e percentual. O cartão fica acima da barra, no monitor do ícone.
- **Passar o mouse no ícone:** abre o cartão. O hover depende do script do KWin em `packaging/kwin/batto-hover`, que ainda não é instalado automaticamente. Sem ele, o clique continua funcionando.
- **Clique direito:** mostra o menu: Atualizar Todos os Dispositivos, Iniciar com a sessão, Dispositivos (por dispositivo: Mostrar no tray e Tipo), Dispositivos ocultos (Mostrar dispositivo), Sair do Batto.
- O tooltip nativo da bandeja foi desativado; o cartão substitui ele.
- A prioridade não aparece no menu; ela fica no `settings.json`.

### Desenvolvimento
```bash
cmake -S src/Batto.Native -B src/Batto.Native/build -G Ninja
cmake --build src/Batto.Native/build
ctest --test-dir src/Batto.Native/build --output-on-failure
src/Batto.Native/build/batto --probe-bluez   # 10 s listando dispositivos e bateria
scripts/linux/measure-rss.sh <pid>           # memória residente de um processo em execução
```

## 📌 Ícones Fora do Menu Oculto (Windows 11)

Por padrão, o Windows 11 coloca novos ícones de bandeja dentro do menu oculto (`^`).
O Batto corrige isso automaticamente: com a opção **Manter ícones fora do menu oculto** (aba Configurações, ativada por padrão), ele marca os próprios ícones como promovidos em `HKCU\Control Panel\NotifyIconSettings`. Só são alteradas entradas cujo `ExecutablePath` é o do próprio `Batto.exe`.

Se o Windows ainda assim ocultar algum ícone:
1. Clique na setinha `^` ao lado do relógio e arraste o ícone do Batto para a barra.
2. Ou abra **Configurações > Personalização > Barra de Tarefas > Outros ícones da bandeja do sistema** e ative o **Batto**.

---

## ⚠️ Limitações de Compatibilidade

- **Leitura depende do dispositivo**: nem todo fone ou periférico expõe o nível de bateria ao Windows. Esses dispositivos aparecem como `N/D`.
- **Dois mecanismos de leitura**: a propriedade PnP `DEVPKEY_Device_BatteryLevel` (Bluetooth clássico / Hands-Free) e o serviço GATT de bateria `0x180F` (BLE). Um dispositivo que expõe apenas um deles pode não ser lido pelo outro.
- **Atualização**: notificações push quando o dispositivo suporta GATT; caso contrário, consulta periódica (intervalo configurável, mínimo de 15 s).
- **Limite da bandeja**: o Windows pode ocultar ícones quando a barra está cheia. Use ▲ / ▼ na lista de dispositivos para definir a prioridade e `MaxTrayIcons` nas configurações.
- **Windows 10**: suportado com as mesmas APIs, mas o menu `^` não existe da mesma forma, então a promoção automática não se aplica.

---

## 📊 Uso de Memória

Medições do daemon com os mesmos dispositivos conectados. No Linux, use `scripts/linux/measure-rss.sh <pid>`.

| Sistema | App | Em repouso | Com o cartão aberto | Como medir |
|---|---|---|---|---|
| Linux | C++ nativo (este repositório) | 22,6 MB RSS / 8,4 MB PSS | ~29 MB PSS após a primeira abertura; ~52 MB RSS com o cartão visível | `scripts/linux/measure-rss.sh <pid>` |
| Windows | C++ Win32 (`Batto.exe`) | A medir | A medir | `Get-Process Batto` (WorkingSet) |

RSS conta as bibliotecas compartilhadas por inteiro. PSS divide essas bibliotecas entre os processos, por isso é a comparação mais justa.

---

## 🤝 Contribuindo

Issues e pull requests são bem-vindos. Use commits no padrão *conventional commits* em minúsculas (`feat:`, `fix:`, `chore:`, `test:`, `docs:`) e descreva a PR com Resumo, Antes/depois, Como testar e Pontos de atenção.

---

## 📄 Licença

Distribuído sob a licença MIT. Veja o arquivo [LICENSE](LICENSE) para o texto completo.
