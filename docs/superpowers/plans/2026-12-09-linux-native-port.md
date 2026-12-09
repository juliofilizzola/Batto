# Batto nativo para Linux (C++) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Um daemon C++ nativo `batto` para Linux (tray SNI, sem janela) que reaproveita `batto_core` e substitui o app C#/Avalonia em RAM e dependências.

**Architecture:** Uma camada nova `src/linux/` ao lado de `src/win/`, com um loop `sd_event` de thread única. Os dois barramentos D-Bus (system para BlueZ, session para tray e notificações) usam `sd-bus` e se anexam a esse loop. Trabalho bloqueante (hidraw) roda em worker e volta ao loop por `EventLoop::Post`, como o `Post` do Windows. Toda a lógica decidível (ids, registro BlueZ, menu, tooltip, rasterizador, autostart, parsing de hidraw) é código puro e testado sem barramento.

**Tech Stack:** C++20, CMake >= 3.25, `libsystemd` (sd-bus, sd-event), `ctest` com o `CHECK` de `tests/check.h`.

**Spec:** `docs/superpowers/specs/2026-12-09-linux-native-port-design.md`

## Global Constraints

- Base: `origin/main` (commit `8a53822`). O checkout atual está em `docs/readme-license` e não tem `src/Batto.Native`: **pergunte ao autor antes de criar a branch** a partir de `origin/main` (sem `git worktree`).
- Runtime limitado a libc, libstdc++ e `libsystemd`. Proibido Qt, GTK, glib, Skia, cairo e qualquer runtime gerenciado.
- `DeviceMonitor` e `NotificationManager` não são thread-safe: só a thread do loop os toca.
- `settings.json` compatível com o app C#: pasta `$XDG_CONFIG_HOME/Batto` (ou `~/.config/Batto`), arquivo `settings.json`; chaves JSON inalteradas.
- Ids de dispositivo compatíveis com o app C#: BlueZ `bluez:<ENDEREÇO EM MAIÚSCULAS>`; Logitech `logitech:%04X:%u` (pid em hex de 4 dígitos, slot decimal).
- Namespace da camada nova: `batto::lx`. Nunca use o identificador `linux` (macro do GCC). `CMAKE_CXX_EXTENSIONS OFF`.
- Identificadores em inglês; textos de menu e tooltip em português.
- Sem janela, sem flyout, sem tema/transparência, sem `promoteTrayIcons`. O app C# do Linux **não** é removido neste plano.
- Git do autor: sem commit/push/merge sem pedido; quando pedido, **um commit por arquivo alterado**, formato `tipo: descrição` + linha em branco + `details:` com até 3 bullets, imperativo em inglês, sem emojis e sem referência a IA. Os passos "Commit" abaixo só valem após o autor pedir.

## Review Focus

1. **bluetoothd ausente na partida ou reiniciado:** o tray sobe com o anel ocioso e o registro recarrega quando `org.bluez` aparece (Task 5).
2. **Nenhum `StatusNotifierWatcher` na partida** (host do tray sobe depois): o item se registra quando o watcher aparecer, sem reiniciar o app (Task 9).
3. **Nome de dispositivo com `_`:** o dbusmenu trata `_` como tecla de atalho; o rótulo precisa sair com `__` (Task 9).
4. **Segunda instância** (autostart mais lançamento manual): sai sem tocar a primeira (Task 11).
5. **hidraw sem permissão** (regra udev não instalada) ou sem receptor: Logitech some em silêncio, sem exceção nem spam no log (Task 6).

---

### Task 1: A core compila e testa no Linux

**Files:**
- Modify: `src/Batto.Native/CMakeLists.txt`
- Modify: `src/Batto.Native/include/batto/settings.h`, `src/Batto.Native/src/settings.cpp`
- Test: `src/Batto.Native/tests/core_tests.cpp`

**Interfaces:**
- Produces: `static std::string SettingsStore::PathFromEnv(std::string_view xdgConfigHome, std::string_view home)`; `DefaultPath()` passa a funcionar fora do Windows.

- [ ] **Step 1: Write the failing test** `TestSettingsPathFromEnv` em `core_tests.cpp` (registrar em `RunCoreTests`):
  - `PathFromEnv("/cfg", "/home/u") == "/cfg/Batto/settings.json"`
  - `PathFromEnv("", "/home/u") == "/home/u/.config/Batto/settings.json"`
  - `PathFromEnv("", "") == "./Batto/settings.json"`
- [ ] **Step 2: Run** `cmake -S src/Batto.Native -B build/native -G Ninja && cmake --build build/native` no Linux. Expected: FAIL de compilação (`_dupenv_s`, `PathFromEnv`).
- [ ] **Step 3: Implement** `PathFromEnv` como concatenação com `/` (lógica POSIX, compila em qualquer SO, para o teste rodar também no Windows). Em `DefaultPath()`, manter o ramo Windows e, em `#else`, chamar `PathFromEnv(getenv("XDG_CONFIG_HOME"), getenv("HOME"))` tratando `nullptr` como vazio. Em `CMakeLists.txt`: `set(CMAKE_CXX_EXTENSIONS OFF)` e, para `NOT MSVC`, `-Wall -Wextra` em `batto_core` e `batto_core_tests`. Corrigir qualquer outro erro de GCC que aparecer na core sem mudar comportamento.
- [ ] **Step 4: Run** `cmake --build build/native && ctest --test-dir build/native --output-on-failure`. Expected: `OK: all tests passed`, sem warnings novos.
- [ ] **Step 5: Commit** (arquivos separados: `settings.h`, `settings.cpp`, `core_tests.cpp`, `CMakeLists.txt`).

### Task 2: Utilitários de sistema do Linux

**Files:**
- Create: `src/Batto.Native/include/batto/linux/system.h`, `src/Batto.Native/src/linux/system.cpp`, `src/Batto.Native/tests/linux_system_tests.cpp`
- Modify: `src/Batto.Native/CMakeLists.txt` (bloco `elseif(UNIX AND NOT APPLE)` com lib `batto_linux` e executável de testes `batto_linux_tests`, mais `tests/main.cpp` registrando `RunLinuxSystemTests`)

**Interfaces:**
- Produces (namespace `batto::lx`):
  - `std::string ResolveConfigHome(std::string_view xdgConfigHome, std::string_view home)`
  - `std::string BuildAutostartEntry(const std::string& exePath)`
  - `bool IsAutostartEnabled(const std::string& configHome)`
  - `bool SetAutostart(bool enabled, const std::string& exePath, const std::string& configHome)`
  - `std::string ExecutablePath()`
  - `void LogCrash(const std::string& context, const std::string& detail, const std::string& configHome)` (nunca lança)

- [ ] **Step 1: Write the failing tests** (`TestAutostartEntry`, `TestAutostartToggle`, `TestConfigHome`, `TestLogCrash`):
  - `BuildAutostartEntry("/usr/bin/batto")` é exatamente `"[Desktop Entry]\nType=Application\nName=Batto\nComment=Bateria de dispositivos Bluetooth na bandeja\nExec=\"/usr/bin/batto\" --minimized\nTerminal=false\nX-GNOME-Autostart-enabled=true\n"`.
  - Caminho `/opt/my apps/batto` mantém os espaços dentro das aspas; caminho com `"` sai como `\"` e com `\` como `\\` (regra do desktop entry).
  - Com um diretório temporário: `SetAutostart(true, ...)` cria `<cfg>/autostart/batto.desktop` e `IsAutostartEnabled` vira `true`; `SetAutostart(false, ...)` apaga e vira `false`.
  - `ResolveConfigHome("/x", "/h") == "/x"`, `ResolveConfigHome("", "/h") == "/h/.config"`.
  - `LogCrash("ctx", "boom", tmp)` cria `<tmp>/Batto/crash.log` contendo `ctx` e `boom`; com `configHome` impossível de criar não lança.
- [ ] **Step 2: Run** `cmake --build build/native --target batto_linux_tests && build/native/batto_linux_tests`. Expected: FAIL (símbolos indefinidos).
- [ ] **Step 3: Implement** as funções acima em `system.cpp` (`ExecutablePath` por `readlink("/proc/self/exe")`; `std::filesystem` com `error_code`, sem exceções).
- [ ] **Step 4: Run** o mesmo comando mais `ctest`. Expected: PASS.
- [ ] **Step 5: Commit.**

### Task 3: Modelo BlueZ puro (ids, ícones, registro)

**Files:**
- Create: `src/Batto.Native/include/batto/linux/bluez_model.h`, `src/Batto.Native/src/linux/bluez_model.cpp`, `src/Batto.Native/tests/bluez_model_tests.cpp`
- Modify: `CMakeLists.txt`, `tests/main.cpp` (registrar `RunBluezModelTests`)

**Interfaces:**
- Produces (namespace `batto::lx`):
  - `inline constexpr std::string_view kBluezIdPrefix = "bluez:"; inline constexpr std::string_view kBluezBatterySource = "BlueZ (Battery1)";`
  - `std::string DeviceIdFor(std::string_view address)`; `std::optional<std::string> AddressFromId(std::string_view id)`
  - `std::optional<DeviceType> MapBluezIcon(std::string_view icon)`
  - `using PropValue = std::variant<std::string, bool, uint8_t>; using PropMap = std::map<std::string, PropValue>;`
  - `struct BluezSnapshot { std::string path, address, name; std::optional<std::string> icon; bool paired = false, connected = false; std::optional<int> batteryLevel; };`
  - `std::optional<DeviceInfo> ToDeviceInfo(const BluezSnapshot&)` (`nullopt` quando não pareado; tipo = `MapBluezIcon(icon)` ou `ClassifyDeviceType(name)`)
  - `class BluezRegistry` com `OnChanged(std::function<void(const BluezSnapshot&)>)`, `OnRemoved(std::function<void(const std::string& path)>)`, `InterfacesAdded(path, std::map<std::string, PropMap>)`, `PropertiesChanged(path, iface, PropMap changed, std::vector<std::string> invalidated)`, `InterfacesRemoved(path, std::vector<std::string>)`, `std::optional<int> BatteryLevelFor(std::string_view address) const`

- [ ] **Step 1: Write the failing tests** (porta de `BlueZIds`, `BlueZIconMapper`, `BlueZRegistry` e `BlueZDeviceSource` do app C#; leia esses arquivos):
  - `DeviceIdFor("aa:bb:cc:dd:ee:ff") == "bluez:AA:BB:CC:DD:EE:FF"`; `AddressFromId("bluez:AA:BB:CC:DD:EE:FF") == "AA:BB:CC:DD:EE:FF"`; `AddressFromId("logitech:C52B:1") == nullopt`.
  - `MapBluezIcon("audio-headset") == Headset`; `"audio-headphones" == Headphones`; `"audio-card"` e `"audio-speakers"` == `Speaker`; `"input-mouse"`, `"input-keyboard"`, `"input-gaming"` (Gamepad), `"input-tablet"` (Pen), `"phone"` == Phone; `"foo"` == `nullopt`.
  - Nome do snapshot é `Alias`, senão `Name`, senão o endereço.
  - `InterfacesAdded` com `Device1` (Address, Alias, Paired=true, Connected=true, Icon) e `Battery1` (Percentage=57) dispara `OnChanged` com `batteryLevel == 57`; `BatteryLevelFor("AA:BB:...")` retorna 57.
  - `PropertiesChanged` de `Battery1` para 56 dispara `OnChanged`; `InterfacesRemoved` com `Battery1` zera a bateria (`nullopt`); `InterfacesRemoved` com `Device1` dispara `OnRemoved(path)`.
  - `ToDeviceInfo` de não pareado é `nullopt`; de pareado devolve `id == "bluez:..."`, `isConnected` e o tipo pelo ícone (sem ícone, `ClassifyDeviceType("Logitech MX Master")`).
- [ ] **Step 2: Run** `cmake --build build/native && build/native/batto_linux_tests`. Expected: FAIL.
- [ ] **Step 3: Implement** conforme o C#, sem I/O nem barramento. Estado interno por `path`.
- [ ] **Step 4: Run** os testes. Expected: PASS.
- [ ] **Step 5: Commit.**

### Task 4: Loop de eventos e barramentos

**Files:**
- Create: `src/Batto.Native/include/batto/linux/loop.h`, `src/Batto.Native/src/linux/loop.cpp`, `src/Batto.Native/tests/loop_tests.cpp`
- Modify: `CMakeLists.txt` (`target_link_libraries(batto_linux PUBLIC batto_core systemd)`), `tests/main.cpp`

**Interfaces:**
- Produces (namespace `batto::lx`):
  - `class EventLoop { EventLoop(); ~EventLoop(); void Post(std::function<void()> fn); /* thread-safe, roda na thread do Run */ int Run(); void Quit(int code = 0); void SetRepeating(std::chrono::milliseconds period, std::function<void()> fn); /* substitui o anterior */ sd_event* Raw(); };`
  - `class Bus { static std::unique_ptr<Bus> OpenSystem(EventLoop&); static std::unique_ptr<Bus> OpenUser(EventLoop&); sd_bus* Raw(); };` (devolve `nullptr` se não conectar)

- [ ] **Step 1: Write the failing tests** (`TestPostFromWorkerRunsOnLoopThread`, `TestQuitReturnsCode`, `TestRepeatingTimer`):
  - Um worker faz `Post` de um lambda que grava `std::this_thread::get_id()` e chama `Quit(7)`; `Run()` retorna `7` e o id gravado é o da thread que chamou `Run`.
  - `SetRepeating(20ms, ...)` contando até 3 e então `Quit(0)`: o contador chega a 3.
  - `SetRepeating` chamado de novo troca a função (a antiga não dispara mais).
- [ ] **Step 2: Run** `cmake --build build/native && build/native/batto_linux_tests`. Expected: FAIL.
- [ ] **Step 3: Implement** `EventLoop` com `sd_event_default`/`sd_event_new`, um `eventfd` registrado por `sd_event_add_io` para o `Post` (fila protegida por mutex) e um timer monotônico para `SetRepeating`. `Bus` usa `sd_bus_open_system`/`sd_bus_open_user` e `sd_bus_attach_event`.
- [ ] **Step 4: Run** os testes. Expected: PASS.
- [ ] **Step 5: Commit.**

### Task 5: Fonte BlueZ sobre sd-bus

**Files:**
- Create: `src/Batto.Native/include/batto/linux/bluez_source.h`, `src/Batto.Native/src/linux/bluez_source.cpp`, `src/Batto.Native/src/linux/main.cpp` (provisório: só `--probe-bluez`)
- Modify: `CMakeLists.txt` (executável `batto` em `src/linux/main.cpp`)

**Interfaces:**
- Consumes: `BluezRegistry`, `ToDeviceInfo`, `kBluezBatterySource` (Task 3); `EventLoop`, `Bus` (Task 4).
- Produces: `class BluezSource { BluezSource(EventLoop&, Bus& system); void OnDiscovered(std::function<void(DeviceInfo)>); void OnUpdated(std::function<void(const std::string& id, std::optional<bool> connected, std::optional<BatteryReading>)>); void OnRemoved(std::function<void(const std::string& id)>); void Start(); void Stop(); std::optional<BatteryReading> ReadBattery(const std::string& id) const; void Forget(const std::string& id); };` Todas as chamadas e callbacks na thread do loop; `ReadBattery` só lê o registro (não bloqueia).

- [ ] **Step 1: Implement `BluezSource::Start`** em `bluez_source.cpp`: assinar primeiro `InterfacesAdded`/`InterfacesRemoved` (`org.freedesktop.DBus.ObjectManager` em `/` de `org.bluez`) e `PropertiesChanged` (`path_namespace=/org/bluez`), depois chamar `GetManagedObjects` e alimentar `BluezRegistry`; assinar `NameOwnerChanged` de `org.bluez` e recarregar o estado quando o nome reaparecer (limpando os dispositivos quando sumir). A conversão de `a{sv}` para `PropMap` aceita `s`, `b` e `y` e ignora outros tipos. Mapear: snapshot pareado novo para `OnDiscovered(ToDeviceInfo)`; mudança de nome, tipo ou conexão para `OnUpdated(id, connected, nullopt)`; mudança de bateria para `OnUpdated(id, nullopt, BatteryReading{level, kBluezBatterySource})` só quando o nível muda; despareado ou removido para `OnRemoved(id)`.
- [ ] **Step 2: Implement `--probe-bluez`** em `main.cpp`: abre o system bus, lista no stdout `id | nome | conectado | bateria` a cada evento por 10 s e sai.
- [ ] **Step 3: Verify manually** com Bluetooth ligado e um dispositivo pareado: `cmake --build build/native && build/native/batto --probe-bluez`. Expected: o dispositivo aparece com a mesma porcentagem de `bluetoothctl info <endereço>`. Depois `sudo systemctl restart bluetooth` durante a sonda: Expected: os dispositivos somem e voltam, sem travar (Review Focus 1).
- [ ] **Step 4: Run** `ctest --test-dir build/native --output-on-failure`. Expected: PASS (nada regride).
- [ ] **Step 5: Commit.**

### Task 6: Scanner Logitech sobre hidraw

**Files:**
- Create: `src/Batto.Native/include/batto/linux/logitech_scanner.h`, `src/Batto.Native/src/linux/logitech_scanner.cpp`, `src/Batto.Native/tests/linux_logitech_tests.cpp`
- Modify: `CMakeLists.txt`, `tests/main.cpp`

**Interfaces:**
- Consumes: `batto::hidpp::*` e `IsConsideredConnected` da core.
- Produces (namespace `batto::lx`):
  - `struct HidIdentity { uint16_t bus, vendor, product; }; std::optional<HidIdentity> ParseHidId(std::string_view value);` (formato `0003:0000046D:0000C52B`)
  - `struct HidrawNode { std::string devPath; uint16_t product; }; std::vector<HidrawNode> ListLogitechHidraw(const std::string& sysClassHidraw);` (varre `<raiz>/hidraw*/device/uevent`, linha `HID_ID=`, vendor `0x046D`)
  - `struct LogitechSlot { std::string id; std::string name; };`
  - `class LogitechScanner { std::vector<LogitechSlot> Discover(); std::optional<int> ReadBattery(const std::string& id); static bool IsLogitechId(const std::string& id); };` (mesma semântica do scanner do Windows, com E/S serializada por mutex; chamar de worker)

- [ ] **Step 1: Write the failing tests:**
  - `ParseHidId("0003:0000046D:0000C52B")` dá `{3, 0x046D, 0xC52B}`; com hex minúsculo também; `"lixo"`, `""` e `"0003:046D"` dão `nullopt`.
  - `ListLogitechHidraw` sobre um sysfs falso em diretório temporário (`hidraw0` com `HID_ID=0003:0000046D:0000C52B`, `hidraw1` com `HID_ID=0003:00001234:00005678`): devolve só `/dev/hidraw0` com `product == 0xC52B`. Raiz inexistente devolve vetor vazio (Review Focus 5).
  - `IsLogitechId("logitech:C52B:1")` é `true`; `IsLogitechId("bluez:AA:BB")` é `false`.
  - `Discover()` e `ReadBattery("logitech:C52B:1")` num ambiente sem hidraw legível devolvem vazio / `nullopt` sem lançar.
- [ ] **Step 2: Run** `cmake --build build/native && build/native/batto_linux_tests`. Expected: FAIL.
- [ ] **Step 3: Implement** portando o algoritmo de `src/win/logitech_scanner.cpp` (slots 1 a 6, `kFullScanInterval`, `kReplyTimeoutMs` 800 ms, cache do nó que respondeu por receptor, abrir o receptor só durante a conversa). Troque a E/S Win32 por `open`/`read`/`write` em `/dev/hidrawN` com `poll` para o timeout. Id da fatia: `"logitech:%04X:%u"`.
- [ ] **Step 4: Run** os testes. Expected: PASS.
- [ ] **Step 5: Verify manually** (se houver receptor Logitech e a regra `70-batto-logitech.rules` instalada): chamar `Discover()` e `ReadBattery` por um programa de sonda temporário ou pela Task 11. Expected: o mesmo percentual do app Windows/Avalonia. Sem receptor, nada é impresso.
- [ ] **Step 6: Commit.**

### Task 7: Rasterizador do anel

**Files:**
- Create: `src/Batto.Native/include/batto/linux/ring_raster.h`, `src/Batto.Native/src/linux/ring_raster.cpp`, `src/Batto.Native/tests/ring_raster_tests.cpp`
- Modify: `CMakeLists.txt`, `tests/main.cpp`

**Interfaces:**
- Produces (namespace `batto::lx`):
  - `struct IconPixmap { int width = 0, height = 0; std::vector<uint8_t> argb; };` (4 bytes por pixel, ordem A,R,G,B, linha a linha: formato do `IconPixmap` do SNI)
  - `struct RingGeometry { float cx, cy, radius, stroke; }; RingGeometry GeometryFor(int size);` (`stroke = size >= 24 ? 4.5 : (size >= 20 ? 3.8 : 3.2)`, `inset = stroke/2 + 0.5`, `radius = (size - 2*inset)/2`, centro em `size/2`)
  - `IconPixmap RenderRing(const std::vector<const DeviceInfo*>& devices, int size)`

- [ ] **Step 1: Write the failing tests** (amostrar sobre a linha central do traço com `GeometryFor`; ponto no ângulo θ, em graus a partir das 12h, sentido horário):
  - Um dispositivo conectado a 100% (faixa Alta): pixel em 90° (3h) é `A=255, R=0x22, G=0xC5, B=0x5E`; centro e canto `(0,0)` têm `A == 0`.
  - Um dispositivo a 50%: 90° (3h) tem cor da faixa Média (`#38BDF8`); 270° (9h) tem só o trilho (`R=G=B=255`, `A` entre 60 e 80).
  - Dois dispositivos: 0° (12h) cai no vão entre os segmentos (`A == 0`).
  - Dispositivo desconectado ou sem nível: o segmento mostra só o trilho (`A` entre 60 e 80, sem cor de faixa).
  - Lista vazia: anel ocioso com `A` entre 60 e 80 em 90° e em 270°.
  - `RenderRing(..., 32).argb.size() == 32*32*4`.
- [ ] **Step 2: Run** `cmake --build build/native && build/native/batto_linux_tests`. Expected: FAIL.
- [ ] **Step 3: Implement** espelhando a geometria de `src/win/ring.cpp` (`DrawDeviceRing`): vão de 12° quando há mais de um dispositivo, `segment = (360 - gap*count)/count`, início em `-90 + gap/2 + i*(segment+gap)`, trilho branco com alpha 70, preenchimento com `GetHexColor(GetFaixa(level))` ocupando `segment*level/100`, nível clampado a 0 a 100 e `<= 0` sem preenchimento. Cobertura por supersampling (4x4 por pixel) sobre a distância ao arco; composição "over" sobre fundo transparente.
- [ ] **Step 4: Run** os testes. Expected: PASS.
- [ ] **Step 5: Commit.**

### Task 8: Modelo do menu e do tooltip (puro)

**Files:**
- Create: `src/Batto.Native/include/batto/linux/tray_model.h`, `src/Batto.Native/src/linux/tray_model.cpp`, `src/Batto.Native/tests/tray_model_tests.cpp`
- Modify: `CMakeLists.txt`, `tests/main.cpp`

**Interfaces:**
- Consumes: `DeviceMonitor` (`OrderedDevices`, `SetTrayVisibility`, `SetType`), `TypeLabel`, `DeviceType`.
- Produces (namespace `batto::lx`):
  - `struct MenuItem { int id = 0; std::string label; bool enabled = true; bool separator = false; std::optional<bool> checked; std::vector<MenuItem> children; };`
  - `struct TrayActions { std::function<void()> refreshAll, quit; std::function<void(bool)> setAutostart; };`
  - `class TrayMenu { TrayMenu(DeviceMonitor&, TrayActions); MenuItem Build(bool autostartEnabled); /* raiz id 0; ids dinâmicos reatribuídos a cada Build */ bool Activate(int id); /* chama a ação; false se o id é desconhecido */ };`
  - `std::string BuildTooltip(const std::vector<const DeviceInfo*>& devices)`

- [ ] **Step 1: Write the failing tests** (`TestMenuEmpty`, `TestMenuWithDevices`, `TestMenuActions`, `TestTooltip`):
  - Monitor vazio: filhos da raiz, em ordem: `"Atualizar Todos os Dispositivos"`, `"Iniciar com a sessão"` (`checked == false`; `true` quando `Build(true)`), separador, `"Dispositivos"` com um filho desabilitado `"Nenhum dispositivo pareado"`, separador, `"Dispositivos ocultos"` com um filho desabilitado `"Nenhum dispositivo oculto"`, separador, `"Sair do Batto"`.
  - Com dois dispositivos (A visível no tray, B oculto): `"Dispositivos"` contém só A; A tem os filhos `"Mostrar no tray"` (`checked == true`) e `"Tipo"` com 9 filhos (um por `DeviceType`, rótulo `TypeLabel`, o atual `checked`); `"Dispositivos ocultos"` contém B com o filho `"Mostrar dispositivo"`.
  - `Activate` do "Mostrar no tray" de A faz o monitor ter `isTrayVisible == false` para A; de um tipo chama `SetType`; de "Mostrar dispositivo" de B volta `isTrayVisible == true`; `refreshAll`, `quit` e `setAutostart(true)` (item de autostart desmarcado) são chamados pelos itens correspondentes; `Activate(999999) == false`.
  - `BuildTooltip` com `Fone XM5` a 82% e `Mouse MX` sem leitura devolve `"Fone XM5  82%\nMouse MX  --"`; lista vazia devolve `"Nenhum dispositivo conectado"`.
- [ ] **Step 2: Run** `cmake --build build/native && build/native/batto_linux_tests`. Expected: FAIL.
- [ ] **Step 3: Implement** `TrayMenu` com um mapa `id -> ação`, reconstruído em `Build`. "Dispositivos" lista `OrderedDevices()` com `isTrayVisible`; "Dispositivos ocultos" lista os com `isTrayVisible == false`.
- [ ] **Step 4: Run** os testes. Expected: PASS.
- [ ] **Step 5: Commit.**

### Task 9: StatusNotifierItem e dbusmenu sobre sd-bus

**Files:**
- Create: `src/Batto.Native/include/batto/linux/tray_service.h`, `src/Batto.Native/src/linux/tray_service.cpp`, `src/Batto.Native/tests/dbusmenu_label_tests.cpp`
- Modify: `CMakeLists.txt`, `tests/main.cpp`

**Interfaces:**
- Consumes: `MenuItem`, `TrayMenu` (Task 8); `IconPixmap` (Task 7); `EventLoop`, `Bus` (Task 4).
- Produces (namespace `batto::lx`):
  - `std::string EscapeMenuLabel(std::string_view label)` (cada `_` vira `__`)
  - `class TrayService { TrayService(EventLoop&, Bus& session, TrayMenu&, std::function<bool()> autostartEnabled); bool Start(); void Update(const std::vector<IconPixmap>& icons, const std::string& tooltipText); };`

- [ ] **Step 1: Write the failing test** `TestEscapeMenuLabel`: `EscapeMenuLabel("Fone_XM5") == "Fone__XM5"`, `EscapeMenuLabel("Mouse") == "Mouse"`, `EscapeMenuLabel("") == ""` (Review Focus 3).
- [ ] **Step 2: Run** `cmake --build build/native && build/native/batto_linux_tests`. Expected: FAIL.
- [ ] **Step 3: Implement** `EscapeMenuLabel` e `TrayService`. Objeto `/StatusNotifierItem`, interface `org.kde.StatusNotifierItem`: propriedades `Category=ApplicationStatus`, `Id="batto"`, `Title="Batto"`, `Status=Active`, `IconPixmap` (`a(iiay)`), `ToolTip` (`(sa(iiay)ss)` com título `"Batto"` e `tooltipText` como descrição), `Menu=/MenuBar`, `ItemIsMenu=true`; sinais `NewIcon`/`NewToolTip` emitidos em `Update` só quando o conteúdo mudou. Objeto `/MenuBar`, interface `com.canonical.dbusmenu` (`Version=3`): `GetLayout`, `GetGroupProperties`, `GetProperty`, `Event`/`EventGroup` (evento `clicked` chama `TrayMenu::Activate`), `AboutToShow` (chama `Build(autostartEnabled())` e incrementa a revisão, emitindo `LayoutUpdated`); rótulos passam por `EscapeMenuLabel`; filhos como `children` com `children-display=submenu`; `toggle-type=checkmark` e `toggle-state` quando `checked` tem valor. Pedir o nome `org.kde.StatusNotifierItem-<pid>-1` e chamar `RegisterStatusNotifierItem` em `org.kde.StatusNotifierWatcher`; assinar `NameOwnerChanged` do watcher e registrar de novo quando ele aparecer ou reaparecer (Review Focus 2).
- [ ] **Step 4: Run** os testes. Expected: PASS.
- [ ] **Step 5: Verify manually** no KDE Plasma, depois de ligar a Task 11 (ou com um `main` de teste): `busctl --user introspect org.kde.StatusNotifierItem-<pid>-1 /StatusNotifierItem` lista as propriedades; o ícone aparece na bandeja; clicar abre o menu com os submenus. Matar e reiniciar o `plasmashell` (ou iniciar o app antes do host do tray): Expected: o ícone reaparece sem reiniciar o Batto.
- [ ] **Step 6: Commit.**

### Task 10: Notificador

**Files:**
- Create: `src/Batto.Native/include/batto/linux/notifier.h`, `src/Batto.Native/src/linux/notifier.cpp`, `src/Batto.Native/tests/notifier_tests.cpp`
- Modify: `CMakeLists.txt`, `tests/main.cpp`

**Interfaces:**
- Consumes: `NotificationPayload` da core; `Bus` (Task 4).
- Produces (namespace `batto::lx`): `struct NotifyArgs { std::string appName, icon, summary, body; };` `NotifyArgs NotifyArgsFor(const NotificationPayload&);` `class Notifier { explicit Notifier(Bus& session); void Notify(const NotificationPayload&); };`

- [ ] **Step 1: Write the failing test** `TestNotifyArgs`: payload `{title="Bateria baixa", message="Fone XM5 está com 20%", isWarning=true}` dá `appName=="Batto"`, `icon=="battery-caution"`, `summary=="Bateria baixa"`, `body=="Fone XM5 está com 20%"`; com `isWarning=false` o ícone é `"bluetooth"`.
- [ ] **Step 2: Run** `cmake --build build/native && build/native/batto_linux_tests`. Expected: FAIL.
- [ ] **Step 3: Implement** `NotifyArgsFor` e `Notifier::Notify`: método `Notify` de `org.freedesktop.Notifications` em `/org/freedesktop/Notifications`, assinatura `susssasa{sv}i` (id 0, sem ações, sem hints, `expire_timeout` -1). Erros (serviço ausente) são ignorados sem lançar.
- [ ] **Step 4: Run** os testes. Expected: PASS.
- [ ] **Step 5: Commit.**

### Task 11: Composição do app

**Files:**
- Modify: `src/Batto.Native/src/linux/main.cpp` (substitui o provisório; mantém `--probe-bluez`), `CMakeLists.txt`

**Interfaces:**
- Consumes: tudo das Tasks 1 a 10 e `SettingsStore`, `NotificationManager`, `DeviceMonitor`, `ClassifyDeviceType`.
- Produces: o executável `batto` completo.

- [ ] **Step 1: Implement a composição** (espelha `win/app.cpp`, sem janela): objetos `SettingsStore(SettingsStore::DefaultPath())`, `NotificationManager` (sink para `Notifier::Notify`), `DeviceMonitor`, `BluezSource`, `LogitechScanner`, `TrayMenu` (ações: `refreshAll`, `quit` por `EventLoop::Quit`, `setAutostart` por `SetAutostart` e `settings.Mutable().startWithWindows` + `Save()`), `TrayService`. Ligar `BluezSource` ao monitor (`OnDiscovered` → `OnDiscovered`, `OnUpdated` → `OnUpdated`, `OnRemoved` → `OnRemoved` e `notifications.Forget`). `SetChangedCallback` → `UpdateTray`: `DevicesForTray()` truncado a `max(1, maxTrayIcons)`, `RenderRing` para 16, 22, 24, 32 e 48, `BuildTooltip`, `TrayService::Update`. Chamar `UpdateTray` uma vez na partida (anel ocioso).
- [ ] **Step 2: Implement `RefreshAll`:** na thread do loop, aplicar `monitor.ApplyQueryResult(id, bluez.ReadBattery(id))` para ids `bluez:`; numa `std::thread` à parte, `logitech.Discover()` (cada slot novo vira `OnDiscovered` por `Post`, com `ClassifyDeviceType(name)`) e `ReadBattery` por id, devolvendo `monitor.ApplyLogitechResult(id, level, now)` por `Post`. Flag `refreshing` impede chamadas simultâneas. `EventLoop::SetRepeating(refreshIntervalSeconds)` chama `RefreshAll`.
- [ ] **Step 3: Implement instância única e ciclo de vida:** pedir `org.batto.Batto` no session bus sem enfileirar; se já existir, escrever em stderr e sair com código 0 (Review Focus 4). `--minimized` e argumentos desconhecidos são aceitos e ignorados. SIGINT e SIGTERM por `sd_event_add_signal` chamam `Quit`. Sem session bus: stderr e saída 1. Sem system bus: segue com o tray vazio. Todo o `main` dentro de `try`/`catch` que chama `LogCrash`.
- [ ] **Step 4: Verify manually** no KDE Plasma:
  1. `cmake --build build/native && build/native/batto`. Expected: ícone em anel na bandeja, tooltip com `Nome  NN%` para os dispositivos conectados.
  2. Segunda execução de `build/native/batto`. Expected: sai na hora, o primeiro continua.
  3. Menu: "Atualizar Todos os Dispositivos" atualiza; "Mostrar no tray" desmarcado move o dispositivo para "Dispositivos ocultos" e tira o segmento do anel; "Tipo" muda e persiste em `~/.config/Batto/settings.json`; "Iniciar com a sessão" cria e remove `~/.config/autostart/batto.desktop`; "Sair do Batto" encerra.
  4. Desconectar um fone. Expected: notificação de desconexão e anel atualizado.
  5. `systemctl restart bluetooth`. Expected: o app não cai e volta a listar os dispositivos.
- [ ] **Step 5: Run** `ctest --test-dir build/native --output-on-failure`. Expected: PASS.
- [ ] **Step 6: Commit.**

### Task 12: Empacotamento, CI, documentação e medição de RAM

**Files:**
- Modify: `packaging/linux/PKGBUILD`, `scripts/linux/build.sh`, `scripts/linux/install.sh`, `scripts/linux/uninstall.sh`, `README.md`, `docs/linux-port.md` (aviso no topo)
- Create: `.github/workflows/native-linux.yml`, `scripts/linux/measure-rss.sh`

**Interfaces:**
- Consumes: o executável `batto` (Task 11).

- [ ] **Step 1: PKGBUILD:** `makedepends=('cmake' 'ninja' 'gcc')`, `depends=('bluez' 'systemd-libs')`; `build()` configura e compila `src/Batto.Native` em Release; `package()` instala o binário em `/usr/bin/batto`, o `.desktop`, o ícone `src/Batto.Linux/Assets/batto.png` e a regra udev (os mesmos destinos de hoje). Remover `icu`, `fontconfig`, `libxkbcommon`, `wayland`, `libx11` e `dotnet-sdk-10.0`. `scripts/linux/*.sh` passam a usar CMake.
- [ ] **Step 2: CI:** `.github/workflows/native-linux.yml` (arquivo novo, para não conflitar com as branches `ci/native-*` ainda não mescladas) roda em `ubuntu-latest`: instala `libsystemd-dev` e `ninja-build`, configura, compila e roda `ctest --output-on-failure` em PRs e pushes.
- [ ] **Step 3: `scripts/linux/measure-rss.sh <pid>`:** imprime `VmRSS` (de `/proc/<pid>/status`) e `Pss` (de `/proc/<pid>/smaps_rollup`) em MB.
- [ ] **Step 4: Verify:** `cd packaging/linux && makepkg -f` gera o pacote sem dependências de .NET; `namcap` ou `pacman -Qip` listam só `bluez` e `systemd-libs`. Medir o RSS em repouso, com os mesmos dispositivos, do app Avalonia (`v1.0.1-linux`) e do nativo. Expected: o nativo abaixo do Avalonia e, como alvo, abaixo de 10 MB. Se passar de 10 MB, registrar o número real e avisar o autor (o alvo é palpite do design, não requisito duro).
- [ ] **Step 5: README:** atualizar a árvore de módulos (`src/Batto.Native/` com `src/linux/`), a seção Linux (CMake, dependências, sem janela, menu) e o aviso de que o app C# do Linux permanece até haver paridade. Registrar no PR o RSS medido.
- [ ] **Step 6: Commit.**
