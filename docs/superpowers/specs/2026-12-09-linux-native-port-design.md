# Batto nativo para Linux (C++): design

Data: 2026-12-09. Estado: aguardando aprovação.
Base: `origin/main` (commit `8a53822`), pasta `src/Batto.Native`.

## Intenção

Hoje o Batto no Linux é o app C#/Avalonia (`src/Batto.Linux`, tag `v1.0.1-linux`). O Windows já foi migrado para C++ nativo (`src/Batto.Native`). O objetivo é fazer o mesmo no Linux, por dois motivos, ditos pelo autor:

1. **Menos RAM** do que o app atual.
2. **Não depender do runtime .NET** (o pacote atual embute o runtime e puxa `icu`, `fontconfig`, `libxkbcommon`, `wayland`, `libx11`).

## Objetivos

- Um binário C++ nativo `batto` para Linux que reaproveita `batto_core` sem mudar sua lógica.
- Mesmas fontes de leitura de bateria do app Linux atual: BlueZ (`Battery1.Percentage`, que cobre GATT 0x180F e HFP) e receptores Logitech por HID++ 2.0.
- Um único ícone na bandeja (StatusNotifierItem) com o anel de segmentos, igual ao do Windows.
- Tooltip com resumo no ícone, e **flyout** com o cartão de dispositivos, aberto ao clicar no ícone (ver seção Flyout).
- Menu do tray no estilo do Windows, com submenus (ver "Menu").
- Notificações de bateria baixa/crítica e de conexão/desconexão, com o mesmo debounce da core.
- Início automático por `.desktop`, instância única, `settings.json` compatível com os arquivos existentes.
- Pacote Arch/Garuda atualizado (sem .NET) e CI Linux.

## Fora do escopo

- Janela de gerenciamento, tema claro/escuro e transparência. As chaves continuam lidas e gravadas no JSON, mas não têm efeito no Linux.
- Promoção de ícones (`promoteTrayIcons`) e `TaskbarCreated`, que são do Windows. O equivalente no SNI é reregistrar no `StatusNotifierWatcher` quando ele reaparecer.
- Remover o app C# do Linux. Segue a ordem usada no Windows: o app C# só sai em um PR separado, depois que o nativo atingir paridade.
- Empacotamento fora do Arch/Garuda (hoje só existe `PKGBUILD`). Outras distros compilam do código-fonte.

## Anti-objetivos (falha mesmo que funcione)

- Usar mais RAM residente do que o app Avalonia atual com o flyout fechado (o daemon sozinho deve ficar abaixo de 10 MB).
- Depender de runtime gerenciado (.NET, Mono). GTK4 é aceito somente para o flyout.
- Quebrar o `settings.json` de quem já usa o Batto no Linux.
- Exigir root. A regra udev `uaccess` existente continua sendo o caminho para o hidraw.

## Restrições

- C++20, CMake >= 3.25 (como no Windows). Dependências de runtime limitadas a libc, libstdc++ e `libsystemd` (sd-bus).
- `DeviceMonitor` e `NotificationManager` não são thread-safe: tudo que toca neles roda na thread do loop principal. Leituras bloqueantes (hidraw) rodam em workers e devolvem o resultado por `post`, como o `BluetoothSource::Post` do Windows.
- Idioma e nomenclatura: a V2 em inglês nos identificadores; textos de menu em português, como no Windows.
- Processo do autor: sem commit/push/merge sem pedido; um commit por arquivo alterado; sem `git worktree` por padrão.

## Flyout (atualização aprovada pelo autor)

Decisões do autor, na conversa:
- Opção 3: o flyout roda **no mesmo processo** do daemon, em GTK4.
- O autor aceitou que o GTK4 fica residente. A RAM passa a ser medida com o flyout fechado e aberto.

Comportamento proposto (a confirmar):
- Abre com clique esquerdo no ícone (`Activate` do StatusNotifierItem). Hover não chega via SNI, então não existe "passar o mouse".
- Fecha ao perder o foco ou com Escape.
- Uma linha por dispositivo: anel de bateria na cor da faixa, ícone do tipo, nome, estado (Conectado/Desconectado) e percentual, como no cartão de referência do autor.
- Os dados vêm do mesmo `DeviceMonitor` e das mesmas cores (`GetHexColor`/`GetFaixa`) usadas no tooltip.

Limitação conhecida: no Wayland o compositor escolhe a posição da janela, então o flyout não fica ao lado do ícone como no Windows. No KDE/X11 a posição pode ser calculada a partir do clique. No Wayland puro, o resultado depende do compositor.

Decisões do autor depois da primeira versão desta seção:
- **Igual ao Windows:** o cartão lista só dispositivos conectados e visíveis no tray (`DevicesForTray`). Desconectados não aparecem.
- **Hover aproximado com script no KWin (KDE Wayland):** o Wayland não entrega posição do ponteiro ao app. Um script do KWin consulta o cursor e, quando ele entra na área do painel onde fica a bandeja, chama o Batto por D-Bus (`org.batto.Batto`, objeto `/org/batto/Flyout`, método `Show`). Ao sair da área e do flyout, chama `Hide` após um atraso curto. O hover cobre a região inteira da bandeja, não só o ícone do Batto, porque a posição exata do ícone não está exposta ao KWin (verificado nesta máquina: o KWin 6.8.4 expõe a posição do cursor e as janelas, não o ícone).
- **Posicionamento:** o script move a janela do flyout, identificada pelo título, para acima da bandeja e perto do cursor. `gtk4-layer-shell` não está instalado e não é necessário com esse caminho.
- **Clique** no ícone também mostra ou esconde o cartão (`Activate`), para os hosts sem script.
- **Escopo do script:** instalado por `kpackagetool6` em `~/.local/share/kwin/scripts/batto-hover`, carregado pelo Batto via `org.kde.kwin.Scripting` quando ausente. Fora do KDE/Wayland, o hover não existe e o clique continua valendo.
- **Custo:** o script consulta o cursor em intervalo fixo (polling). O intervalo é um parâmetro a medir na implementação.

## Abordagens consideradas

| | Abordagem | Resultado |
|---|---|---|
| **A** | Daemon C++ puro: sd-bus, SNI, menu D-Bus, hidraw, sem janela | **Escolhida** |
| B | A mais flyout GTK4/Qt no mesmo processo | Descartada: RAM residente alta |
| C | A mais flyout em processo separado, aberto sob demanda | Adiada: custo de IPC e UI extra; o autor não quer janela |

O autor escolheu A depois de ver as três, com a frase "sem janela, e um submenu, assim como no Windows".

## Design

### Estrutura

```
src/Batto.Native/
├── src/linux/            # nova camada de plataforma (equivale a src/win/)
│   ├── main.cpp          # loop de eventos, composição, instância única
│   ├── bluez_source.cpp  # BlueZ via D-Bus (ObjectManager + PropertiesChanged)
│   ├── logitech_scanner.cpp  # HID++ sobre /dev/hidraw*
│   ├── tray.cpp          # StatusNotifierItem + registro no watcher
│   ├── dbusmenu.cpp      # com.canonical.dbusmenu
│   ├── ring_raster.cpp   # rasteriza o anel em ARGB32 para IconPixmap
│   ├── notifier.cpp      # org.freedesktop.Notifications
│   └── system.cpp        # autostart .desktop, caminhos XDG, crash log
├── include/batto/linux/  # headers espelhando include/batto/win/
└── tests/                # testes da core + testes das partes puras do linux/
```

O `CMakeLists.txt` ganha um bloco `elseif(UNIX AND NOT APPLE)` que cria `batto_linux` (lib) e o executável `batto`, e flags de aviso para GCC/Clang (`-Wall -Wextra`) na `batto_core` e nos testes. Os testes da core passam a rodar no Linux via `ctest`.

### Mudança na core (a única)

`settings.cpp` usa `_dupenv_s("APPDATA")`, que só existe no Windows. `SettingsStore::DefaultPath()` passa a resolver `$XDG_CONFIG_HOME` e depois `~/.config` no Linux, na **mesma pasta e nome de arquivo do app C# atual**, para os arquivos existentes continuarem valendo. As chaves JSON (`StartWithWindows`, `UseWindowsTransparency`...) não mudam. O construtor da folha de caminho deve ser testável com um diretório temporário.

### Bluetooth (BlueZ)

Mesma cadeia do app atual: espelho em memória dos dispositivos, atualizado por `InterfacesAdded/Removed` e `PropertiesChanged`; bateria vem de `Battery1.Percentage`; mudanças viram `OnDiscovered/OnUpdated/OnRemoved` e push de bateria para o `DeviceMonitor`. Ids de dispositivo no mesmo formato do C# (`BlueZIds`), para as preferências salvas continuarem casando. Primeiro assina os sinais, depois carrega o estado atual, para não perder mudança entre os dois passos (como o `BlueZRegistry.cs` faz).

### Logitech

`hidpp.h` e `presence.h` da core já são portáveis. O scanner novo enumera `/dev/hidraw*` do fabricante `046d`, abre o receptor só enquanto conversa com ele (para o Logi Options+ e similares continuarem funcionando) e usa um mutex para serializar a E/S, como o scanner do Windows. Ids no formato `logitech:<pid do receptor>:<slot>`.

### Ícone

Um único SNI com `IconPixmap` (ARGB32) nos tamanhos que o host pedir ou nos fixos 16, 22, 24, 32 e 48. O anel é desenhado por um rasterizador próprio pequeno (arcos com antialiasing por supersampling), sem Skia nem cairo, usando `GetFaixa`/`GetHexColor` da core. Reemite `NewIcon`/`NewToolTip` só quando o conteúdo mudar.

### Tooltip

`ToolTip` do SNI: título "Batto" e uma linha por dispositivo conectado e visível no tray, `Nome  82%`, na ordem de `DevicesForTray()`.

### Menu (com.canonical.dbusmenu)

```
Atualizar Todos os Dispositivos
[✓] Iniciar com a sessão
─────────
Dispositivos ▸
    <nome do dispositivo> ▸
        [✓] Mostrar no tray
        Tipo ▸  (Fone, Headset, Caixa de som, Mouse, Teclado, Controle, Celular, Caneta, Genérico)
─────────
Dispositivos ocultos ▸
    <nome> ▸ Mostrar dispositivo
    (Nenhum dispositivo oculto)
─────────
Sair do Batto
```

"Mostrar dispositivos" (que abre o flyout) não existe no Linux. Como o Windows faz visibilidade e tipo no flyout, e aqui não há janela, esses controles vão para o submenu "Dispositivos". "Dispositivos ocultos" repete o item do Windows.

### Notificações, autostart, instância única

- Notificações: `Notify` em `org.freedesktop.Notifications`, ligado ao `Sink` do `NotificationManager`.
- Autostart: `~/.config/autostart/batto.desktop` (ou `$XDG_CONFIG_HOME`), com o mesmo conteúdo e argumento de iniciar minimizado do app atual. O texto do item de menu é "Iniciar com a sessão" (não "Windows").
- Instância única: pedir um nome de bus conhecido no session bus sem enfileirar; se falhar, a segunda instância sai.

### Empacotamento e CI

- `PKGBUILD`: `makedepends=('cmake' 'gcc')`, `depends=('bluez' 'systemd-libs')`, instala o binário nativo, o `.desktop`, o ícone e a regra udev. Os `depends` de .NET/Avalonia saem.
- `scripts/linux/build.sh` e `install.sh` passam a usar CMake.
- Novo job de CI Linux que compila e roda `ctest`.

## Como saber que deu certo

1. `ctest` da core passa no Linux.
2. Testes unitários das partes puras da camada Linux: parsing de ids/endereços BlueZ, árvore do dbusmenu, rasterizador do anel, escritor do `.desktop`, resolução de caminhos XDG.
3. Comparar RAM residente (RSS) em repouso, com os mesmos dispositivos, entre o app Avalonia e o nativo. Alvo proposto (palpite meu, ajustável): abaixo de 10 MB.
4. Checagem manual no KDE Plasma e em um host SNI alternativo (por exemplo Waybar): ícone, tooltip, menu, notificação, autostart, segunda instância.

## Deixado para quem for implementar

- Escolha entre sd-bus direto com um invólucro fino próprio e `sdbus-c++`, desde que o runtime fique em libc, libstdc++ e libsystemd.
- Detalhes do rasterizador (supersampling, tamanhos).
- Enumeração de hidraw por sysfs ou por libudev.
- Layout exato e textos finais do menu.

## Escolhas que fiz sem o autor ter decidido (para revisar)

1. **Submenu "Dispositivos" com Mostrar no tray e Tipo.** O autor pediu "um submenu como no Windows"; entendi que visibilidade e tipo precisam de um lugar, já que não há janela. Se ele quis só o submenu "Dispositivos ocultos", é só remover esse trecho.
2. **Prioridade fora do menu.** Prioridade continua editável pelo `settings.json`, para o menu não crescer.
3. **sd-bus (libsystemd) como base de D-Bus**, por já vir em Arch/Garuda e Ubuntu.
4. **Ícone por rasterizador próprio**, sem biblioteca gráfica.
5. **Alvo de RAM abaixo de 10 MB**, a ser confirmado com a medição do app atual.
6. **App C# do Linux fica até haver paridade**, remoção em PR separado.
7. **Só Arch/Garuda empacotados** nesta etapa.
