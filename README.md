# Batto — Bluetooth Battery Tray ⚡

> Monitor nativo de bateria para dispositivos Bluetooth na bandeja do sistema: Windows 10/11 (WPF) e Linux (Avalonia).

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
- **Interface Moderna**: UI minimalista com cantos arredondados e controle individual de visibilidade e prioridade de cada dispositivo (WPF no Windows, Avalonia no Linux).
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

src/Batto/               # App Windows (WPF) — implementa as interfaces da Core
├── Bluetooth/           # WinRT: BluetoothManager, WindowsBatteryReader, GATT e PnP
├── Storage/             # WindowsAutostart (chave Run do registro)
├── Platform/            # WpfUiDispatcher
├── Native/              # P/Invoke Win32 (Shell_NotifyIcon, HICON, TaskbarCreated)
├── Theming/             # ThemeManager: tema claro/escuro e transparência
├── Tray/                # Gerenciador da System Tray e renderizador GDI+
├── ViewModels/          # ViewModel com MVVM e comandos
├── MainWindow.xaml      # Interface WPF moderna estilo Windows 11
├── App.xaml             # Composição das dependências, ciclo de vida e instância única
└── app.manifest         # Manifesto DPI PerMonitorV2

src/Batto.Linux/         # App Linux (Avalonia) — implementa as mesmas interfaces da Core
├── Bluez/               # BlueZ via D-Bus
├── Notifications/       # org.freedesktop.Notifications
├── Tray/                # StatusNotifierItem (SNI)
├── Theming/             # ThemePalette e ThemeManager (paridade com o Windows)
└── UI/                  # MainWindow e MainViewModel

tests/                   # Batto.Tests (Core e Windows) e Batto.Linux.Tests (xunit)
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

# Executar o aplicativo
dotnet run --project src/Batto/Batto.csproj
```

### Publicação Independente (Self-Contained Single-File)
```powershell
dotnet publish src/Batto/Batto.csproj -c Release -r win-x64 --self-contained true -p:PublishSingleFile=true -p:IncludeNativeLibrariesForSelfExtract=true -o publish
```
O executável independente `publish\Batto.exe` é gerado pronto para rodar sem exigir a instalação de qualquer runtime na máquina cliente.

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

O port Linux usa BlueZ (D-Bus), StatusNotifierItem (KDE Plasma e outros hosts SNI) e Avalonia. Requisitos: BlueZ 5.56 ou superior, e um host de bandeja SNI (KDE Plasma, Waybar; no GNOME, a extensão AppIndicator).

### Instalação por usuário (qualquer distro com .NET 10 SDK)
```bash
scripts/linux/build.sh                 # gera publish/linux-x64/batto (executável único)
scripts/linux/install.sh               # instala em ~/.local (binário, atalho e ícone)
scripts/linux/install.sh --with-udev   # também instala a regra udev do receptor Logitech (sudo)
scripts/linux/uninstall.sh             # remove a instalação; --purge remove também as configurações
```
O executável é autocontido: a máquina de destino não precisa do .NET instalado.

### Arch / Garuda (pacote local)
```bash
cd packaging/linux && makepkg -si
```
O `PKGBUILD` compila a partir deste checkout e instala em `/usr/bin/batto`, com atalho, ícone e regra udev em `/usr/lib/udev/rules.d/`.

### Tema e transparência
Na aba **Configurações** é possível escolher o tema (seguir o sistema, claro ou escuro) e ligar a janela transparente, com controle do nível. A transparência real exige um compositor ativo (KDE/KWin, Mutter, Sway, Hyprland ou X11 com compositor). Detalhes em [`docs/linux-port.md`](docs/linux-port.md).

### Desenvolvimento
Abra `src/Batto.Linux/Batto.Linux.csproj` no Rider ou no Visual Studio Code. Diagnóstico sem interface: `batto --probe-bluez` (lista dispositivos e bateria) e `batto --probe-notify` (envia uma notificação de teste).

---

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
