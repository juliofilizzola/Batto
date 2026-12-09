# Batto — Bluetooth Battery Tray ⚡

> Monitor nativo de bateria para dispositivos Bluetooth na bandeja do sistema: Windows 10/11 (C++ Win32) e Linux (Avalonia).

[![Release](https://img.shields.io/github/v/release/juliofilizzola/Batto?color=22C55E)](https://github.com/juliofilizzola/Batto/releases/latest)
![Windows](https://img.shields.io/badge/Windows-11%20%7C%2010-0078D4?logo=windows)
![Linux](https://img.shields.io/badge/Linux-BlueZ%20%2B%20SNI-FCC624?logo=linux&logoColor=black)
![.NET 10](https://img.shields.io/badge/.NET-10.0-512BD4?logo=dotnet)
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

Os instaladores e pacotes ficam na página de [**Releases**](https://github.com/juliofilizzola/Batto/releases/latest):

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
- **Interface Moderna**: UI minimalista com cantos arredondados e controle individual de visibilidade e prioridade de cada dispositivo (Win32 no Windows, Avalonia no Linux).
- **Tema e Transparência**: tema claro, escuro ou seguindo o sistema, e janela transparente com nível ajustável (0 a 100%). O mesmo fluxo e as mesmas chaves de configuração nas duas plataformas. Ao ligar ou desligar a transparência, a janela é recriada mantendo posição, tamanho e aba.
- **Execução Leve em Segundo Plano**: Inicia minimizado, consome quase zero de CPU e memória, e conta com menu de contexto completo em cada ícone.

---

## 🏗 Arquitetura dos Módulos

```
src/Batto.Core/          # Núcleo multiplataforma (net10.0, sem WPF nem WinRT)
├── Models/              # Modelos de dados, faixas de bateria e configurações
├── Logitech/            # Protocolo HID++ e leitor de receptores Logitech (HidSharp)
├── Battery/             # BatteryMonitor + interface IBatteryReader
├── Bluetooth/           # IBluetoothDeviceSource e classificador de tipo por nome
├── Notifications/       # Sistema de alertas com controle de frequência
├── Storage/             # Persistência JSON + interface IAutostart
├── Platform/            # IUiDispatcher (despacho para a thread da UI)
└── CrashLogger.cs

src/Batto.Native/        # App Windows (C++ Win32, WinRT para Bluetooth) — tray, flyout e janela
├── src/linux/           # App Linux (C++, sd-bus): BlueZ, StatusNotifierItem, hidraw, notificações

src/Batto.Linux/         # App Linux (Avalonia) — implementa as mesmas interfaces da Core
├── Bluez/               # BlueZ via D-Bus
├── Notifications/       # org.freedesktop.Notifications
├── Tray/                # StatusNotifierItem (SNI)
├── Theming/             # ThemePalette e ThemeManager (paridade com o Windows)
└── UI/                  # MainWindow e MainViewModel

tests/                   # Batto.Tests (Core) e Batto.Linux.Tests (xunit)
packaging/linux/         # PKGBUILD, atalho .desktop e regra udev
scripts/                 # install/uninstall do Windows e scripts/linux
docs/                    # Capturas de tela e guia do port Linux (linux-port.md)
```

---

## 🚀 Como Compilar e Executar

### Pré-requisitos
- Windows 10 (versão 2004+) ou Windows 11.
- .NET 10 SDK (ou superior).

### Compilação e Testes
```powershell
# Compilar a solução
dotnet build

# Executar a suíte de testes (Windows)
dotnet test

# No Linux, rode apenas os testes do port Linux
dotnet test tests/Batto.Linux.Tests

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

O app Linux é nativo em C++ (CMake e sd-bus), sem .NET e sem janela. O ícone da bandeja mostra o anel de bateria, o tooltip lista os dispositivos conectados com o nível, e o menu tem os submenus **Dispositivos** e **Dispositivos ocultos**. Usa BlueZ (D-Bus), StatusNotifierItem e o protocolo HID++ dos receptores Logitech.

Requisitos: BlueZ 5.56 ou superior, um host de bandeja SNI (KDE Plasma, Waybar; no GNOME, a extensão AppIndicator). Para receptores Logitech, a regra udev.

### Instalação por usuário
```bash
scripts/linux/build.sh                 # compila com CMake, roda os testes e gera publish/linux-x64/batto
scripts/linux/install.sh               # instala em ~/.local (binário, atalho e ícone)
scripts/linux/install.sh --with-udev   # também instala a regra udev do receptor Logitech (sudo)
scripts/linux/uninstall.sh             # remove a instalação; --purge remove também as configurações
```
Para compilar: cmake 3.25 ou superior, ninja, g++ com C++20, pkg-config e os headers do libsystemd.

### Arch / Garuda (pacote local)
```bash
cd packaging/linux && makepkg -si
```
O pacote depende só de `bluez` e `systemd-libs`. Não há .NET nem bibliotecas gráficas.

### Menu e tooltip
- **Tooltip:** uma linha por dispositivo conectado e visível, com a bateria.
- **Menu:** Atualizar Todos os Dispositivos, Iniciar com a sessão, Dispositivos (por dispositivo: Mostrar no tray e Tipo), Dispositivos ocultos (Mostrar dispositivo), Sair do Batto.
- A prioridade não aparece no menu; ela fica no `settings.json`.

### Desenvolvimento
```bash
cmake -S src/Batto.Native -B src/Batto.Native/build -G Ninja
cmake --build src/Batto.Native/build
ctest --test-dir src/Batto.Native/build --output-on-failure
src/Batto.Native/build/batto --probe-bluez   # 10 s listando dispositivos e bateria
scripts/linux/measure-rss.sh <pid>           # memória residente de um processo em execução
```

### Migração
O app C#/Avalonia (`src/Batto.Linux`) continua no repositório até o port nativo atingir paridade; a remoção acontece em PR separado. Os dois usam o mesmo `settings.json`.

**Não rode os dois ao mesmo tempo.** Ambos reivindicam o nome `org.batto.Batto` no barramento de sessão, e o segundo a abrir sai com a mensagem de instância já em execução.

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

## 🤝 Contribuindo

Issues e pull requests são bem-vindos. Use commits no padrão *conventional commits* em minúsculas (`feat:`, `fix:`, `chore:`, `test:`, `docs:`) e descreva a PR com Resumo, Antes/depois, Como testar e Pontos de atenção.

---

## 📄 Licença

Distribuído sob a licença MIT. Veja o arquivo [LICENSE](LICENSE) para o texto completo.
