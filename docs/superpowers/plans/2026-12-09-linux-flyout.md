# Flyout do Linux (GTK4 + hover por script KWin) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans (execução nativa escolhida pelo autor). Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Cartão de dispositivos conectados e visíveis no Linux, aberto por hover na bandeja (KDE Wayland, via script do KWin) ou por clique.

**Architecture:** O daemon nativo (`batto`) ganha um objeto D-Bus `/org/batto/Flyout` e uma janela GTK4 no mesmo processo. Um script do KWin consulta o cursor e chama `Show`/`Hide` no daemon; o próprio script move a janela para perto da bandeja. A lógica de quando mostrar e esconder fica em código puro, testado sem barramento.

**Tech Stack:** C++20, sd-bus/sd-event (já existentes), GTK4 4.24 (novo, só para o flyout), JavaScript do KWin 6 (script), `kpackagetool6`.

**Spec:** `docs/superpowers/specs/2026-12-09-linux-native-port-design.md` (seção Flyout)

## Global Constraints

- GTK4 entra só para o flyout. O daemon sem flyout aberto deve continuar abaixo de 10 MB de PSS; medir antes e depois.
- Só dispositivos conectados e visíveis (`DevicesForTray`), igual ao Windows.
- O script do KWin não recebe dados pessoais além de posição de cursor e geometria do painel.
- Nada é instalado no sistema sem o autor confirmar a instalação do script. A instalação do script no KWin é uma ação de alteração do compositor.
- Sem commit, push ou merge sem pedido. Um commit por arquivo alterado, com `tipo: descrição` + `details:`.

## Review Focus

1. **Cursor saindo pela borda do painel:** o flyout some depois do atraso, sem ficar preso aberto (Task 1).
2. **Flyout aberto e o daemon recebe `Hide` com o cursor ainda sobre ele:** o cartão não fecha enquanto o cursor estiver sobre a janela (Task 1).
3. **KWin sem o script carregado:** o Batto carrega o script; se falhar, cai para clique sem erro na tela (Task 6).
4. **Lista vazia de dispositivos conectados:** o cartão não abre (Task 2).
5. **Nome com `_`:** o cartão mostra o nome literal, sem interpretar mnemônico (Task 2).

---

### Task 1: Máquina de estados do flyout (hover e clique)

**Files:**
- Create: `src/Batto.Native/include/batto/linux/flyout_state.h`, `src/Batto.Native/src/linux/flyout_state.cpp`, `src/Batto.Native/tests/linux_flyout_state_tests.cpp`
- Modify: `src/Batto.Native/CMakeLists.txt`, `src/Batto.Native/tests/linux_main.cpp`

**Interfaces:**
- Produces: `class FlyoutState { void Show(Clock::time_point now); void Hide(Clock::time_point now); void Toggle(Clock::time_point now); void HoverEnterTray(Clock::time_point now); void HoverLeaveTray(Clock::time_point now); void HoverEnterWindow(Clock::time_point now); void HoverLeaveWindow(Clock::time_point now); void Escape(); bool Visible(Clock::time_point now) const; bool PendingHide(...)...}` — o atraso de saída é `kHideDelay` (300 ms, constante em `flyout_state.h`).

- [ ] **Step 1: Escrever os testes primeiro.** Casos: entrar na bandeja mostra; sair da bandeja e não entrar na janela em 300 ms esconde; sair da bandeja e entrar na janela antes de 300 ms mantém aberto; `Toggle` alterna; `Escape` esconde.
- [ ] **Step 2: Rodar e ver falhar** (`cmake --build` do alvo de teste linux). Esperado: erro de compilação, símbolo ausente.
- [ ] **Step 3: Implementar** a máquina de estados com relógio injetado (`Clock::time_point`), sem timer próprio: o chamador pergunta `Visible(now)`.
- [ ] **Step 4: Rodar os testes.** Esperado: todos passam.
- [ ] **Step 5: Commit** (quando autorizado).

### Task 2: Modelo de linhas do cartão (puro)

**Files:**
- Create: `src/Batto.Native/include/batto/linux/flyout_model.h`, `src/Batto.Native/src/linux/flyout_model.cpp`, `src/Batto.Native/tests/linux_flyout_model_tests.cpp`
- Modify: `CMakeLists.txt`, `tests/linux_main.cpp`

**Interfaces:**
- Consumes: `DeviceMonitor::DevicesForTray()`, `GetHexColor`, `GetFaixa`, `TypeLabel`.
- Produces: `struct FlyoutRow { std::string id; std::string name; std::string statusText; std::optional<int> level; std::string colorHex; DeviceType type; }; std::vector<FlyoutRow> BuildFlyoutRows(const std::vector<const DeviceInfo*>& devices);` — `statusText` é `"Conectado"` (linhas vêm só de dispositivos conectados).

- [ ] **Step 1: Testes primeiro:** lista vazia → vazio; dispositivo com bateria 76 → `level == 76`, `colorHex` da faixa Média; sem bateria → `level` vazio e texto `"--"` na apresentação; nome com `_` preservado.
- [ ] **Step 2: Rodar e ver falhar.**
- [ ] **Step 3: Implementar.**
- [ ] **Step 4: Rodar os testes.**
- [ ] **Step 5: Commit** (quando autorizado).

### Task 3: Objeto D-Bus do flyout no daemon

**Files:**
- Create: `src/Batto.Native/include/batto/linux/flyout_service.h`, `src/Batto.Native/src/linux/flyout_service.cpp`
- Modify: `CMakeLists.txt`

**Interfaces:**
- Consumes: `Bus&` (sessão), `FlyoutState`.
- Produces: interface `org.batto.Flyout` em `/org/batto/Flyout` com métodos `Show(ii)` (x, y do cursor), `Hide()`, `Toggle()`, `HoverTray(b)`, `HoverWindow(b)`, `Escape()`. Sem teste unitário de barramento; verificação na Task 7.

- [ ] **Step 1: Implementar** a exportação do objeto com `sd_bus_add_object_vtable` e os handlers chamando `FlyoutState`. Quem chama `FlyoutState::*` é a thread do loop.
- [ ] **Step 2: Compilar** sem warnings.
- [ ] **Step 3: Commit** (quando autorizado).

### Task 4: Janela GTK4 integrada ao loop sd-event

**Files:**
- Create: `src/Batto.Native/include/batto/linux/flyout_window.h`, `src/Batto.Native/src/linux/flyout_window.cpp`
- Modify: `CMakeLists.txt` (`pkg_check_modules(GTK4 REQUIRED IMPORTED_TARGET gtk4)`)

**Interfaces:**
- Produces: `class FlyoutWindow { explicit FlyoutWindow(EventLoop&); void SetRows(const std::vector<FlyoutRow>&); void Present(); void Hide(); void SetTitle...; };` com título fixo `"Batto flyout"` para o script localizar a janela.

- [ ] **Step 1: Spike primeiro.** Integrar o contexto do GLib (`g_main_context_get_poll`/`g_main_context_prepare`) a um `sd_event_add_io` no loop, sem bloquear. Critério: a janela abre, redesenha e o loop continua respondendo ao D-Bus e ao timer. Se não der, o fallback é um `sd_event` timer de 16 ms enquanto a janela estiver visível. Registrar qual caminho foi escolhido.
- [ ] **Step 2: Implementar** o cartão com uma linha por dispositivo: anel (textura de `RenderRing` com um dispositivo, tamanho 40), ícone do tipo, nome, `Conectado` e percentual na cor da faixa.
- [ ] **Step 3: Medir RSS** com o cartão fechado e aberto (`scripts/linux/measure-rss.sh`). Registrar os números.
- [ ] **Step 4: Commit** (quando autorizado).

### Task 5: Script do KWin (hover)

**Files:**
- Create: `packaging/kwin/batto-hover/metadata.json`, `packaging/kwin/batto-hover/contents/code/main.js`

**Interfaces:**
- Consumes: `workspace.cursorPos`, `workspace.windowList()` (painel do tipo Dock), `callDBus("org.batto.Batto", "/org/batto/Flyout", "org.batto.Flyout", "HoverTray"|"HoverWindow"|"Show"|"Hide", ...)`.
- Produces: consulta do cursor a cada `kPollMs` (começa em 100 ms; medir CPU e ajustar), com comparação com o retângulo do painel onde fica a bandeja.

- [ ] **Step 1: Escrever o script** com o retângulo do painel (lado da tela da bandeja, aproximado pela região direita do painel, a confirmar no monitor do usuário) e os eventos de entrada e saída.
- [ ] **Step 2: Testar manualmente** no Plasma: `kpackagetool6 -t KWin/Script -i packaging/kwin/batto-hover` e `loadScript`/`start` pelo D-Bus. Verificar pelo `journalctl --user` (kwin) que o script roda.
- [ ] **Step 3: Medir** a CPU do `kwin_wayland` com o script ativo, em repouso.
- [ ] **Step 4: Commit** (quando autorizado).

### Task 6: Instalação e carregamento do script pelo Batto

**Files:**
- Create: `src/Batto.Native/src/linux/kwin_script.cpp`, `src/Batto.Native/include/batto/linux/kwin_script.h`
- Modify: `src/Batto.Native/src/linux/main.cpp`, `scripts/linux/install.sh`, `packaging/linux/PKGBUILD`

**Interfaces:**
- Produces: `bool EnsureHoverScriptLoaded(Bus& session);` — consulta `org.kde.kwin.Scripting.isScriptLoaded("batto-hover")`, carrega e inicia se faltar. Retorna `false` sem lançar quando o KWin não está presente.

- [ ] **Step 1: Implementar** a verificação e o carregamento; o instalador `install.sh` instala o script com `kpackagetool6` (confirmação do autor antes de rodar).
- [ ] **Step 2: Verificar** sem KWin (retorna `false`, o clique continua funcionando) e com KWin (script carregado).
- [ ] **Step 3: Commit** (quando autorizado).

### Task 7: Verificação no Plasma e medições

- [ ] **Step 1:** Hover na área da bandeja abre o cartão; sair fecha após o atraso; cartão não fecha com o cursor sobre ele.
- [ ] **Step 2:** Clique no ícone abre e fecha; Escape fecha.
- [ ] **Step 3:** Sem o script, o clique continua valendo.
- [ ] **Step 4:** Registrar RSS (fechado e aberto), CPU do `kwin_wayland` com o script, e o intervalo de polling escolhido.
- [ ] **Step 5:** Atualizar o PR #47 com esses números e a lista do que ficou sem verificar.
