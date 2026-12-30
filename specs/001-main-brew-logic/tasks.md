# Tasks: Main Brew Logic (EC685)

**Input**: Design documents from `/specs/001-main-brew-logic/`

**Prerequisites**: plan.md (required), spec.md (required for user stories), research.md, data-model.md, contracts/, quickstart.md

**Tests**: Manual stand validation only (per research.md / quickstart.md). No automated unit/contract test tasks.

**Organization**: Tasks are grouped by user story. **Phase 17 = CURRENT** (clarify/plan 2026-12-30 warmup: `ESPRESSO_WARMUP_TARGET_C` = 110 °C until the first pour completes). Phase 16 = DONE for code/docs (immediate `B2`); physical T139 **superseded** by T163. Phase 15 = DONE for code/docs 2026-12-27; T117 superseded by T139. Phase 14 = DONE (HE1/HE0 OLED FR-034); Phase 13 = dual steam/pot/OLED; Phase 12 = session 4; Phases 1–11 = baseline. Physical stand → T040 + T163.

**Delta scope (Phase 17)**: `scripts/015_feedforward_pid.cpp` only (`ESPRESSO_WARMUP_TARGET_C`, RAM `firstEspressoPourDone`, `espressoHoldTargetC()`, `HE0`/`LT0`, `espressoOff` after first pour, first `COLD_FLUSH` heater hold 110 °C, OLED `T_tar` via `activeTargetC`). Panel `scripts/011_button_panel_ui.cpp` **unchanged**. Docs: `docs/user-guide-015.md` (already drafted in plan; verify), `docs/main-brew-logic.md`, `docs/feedforward-pid.md`, `readme.md`. `013`/`012` — skip unless still assembled. **Do not** retune stand PI Kp/Ki/FF. **Do not** raise `TARGET_MAX_C`. Literal `110` only via `ESPRESSO_WARMUP_TARGET_C`. On working `015`, `B1_COLD_FLUSH_ENABLED=false`, so the practical first pour is `B2`; the first-flush heater rule still MUST be implemented for when flush is enabled.

## Format: `[ID] [P?] [Story] Description`

- **[P]**: Can run in parallel (different files, no dependencies)
- **[Story]**: Which user story this task belongs to (e.g., US1, US2, US3)
- Include exact file paths in descriptions

## Path Conventions

- Primary deliverable (Phase 17): `scripts/015_feedforward_pid.cpp`
- Panel `scripts/011_button_panel_ui.cpp`: out of scope for Phase 17 (no warmup change)
- Historical main sketch: `scripts/013_main_brew_logic.cpp` (оновити лише якщо ще збирається)
- Stand helper: `scripts/012_main_panel_link.cpp` (без логіки температури)
- Docs: `docs/user-guide-015.md`, `docs/main-brew-logic.md`, `docs/feedforward-pid.md`, `readme.md`
- Feature artifacts: `specs/001-main-brew-logic/` (зокрема `contracts/main-fsm.md`, `contracts/tunable-constants.md`, `quickstart.md`)

---

## Phase 1: Setup (Shared Infrastructure)

**Purpose**: Create the new main-board sketch skeleton and Tunables section from plan / contracts

- [X] T001 Create `scripts/013_main_brew_logic.cpp` by copying structure from `scripts/006_thermoblock_pi_heater.cpp` (header comment, includes: Wire/GFX/SSD1306/MAX6675/AC_Dimmer/avr/wdt/math/stdio/string + SoftwareSerial + EEPROM)
- [X] T002 Replace D8/D9 button stubs with panel UART pins (`PANEL_RX_PIN=9`, `PANEL_TX_PIN=8`, `LINK_BAUD=19200`, `PC_BAUD=115200`) per `specs/001-main-brew-logic/contracts/panel-uart.md` and `scripts/012_main_panel_link.cpp` in `scripts/013_main_brew_logic.cpp`
- [X] T003 Add full Tunables section at top of `scripts/013_main_brew_logic.cpp` with every constant from `specs/001-main-brew-logic/contracts/tunable-constants.md` (temperatures including `STEAM_TARGET_C=120`, `SAFETY_CUTOFF_C=130`, ready/brew/steam timings, powers, PI, decalc, link, `FLOW_PULSES_PER_ML`) and FR/SC comments — zero business magic literals in later body code
- [X] T004 [P] Draft stub outline for `docs/main-brew-logic.md` (purpose, pinout deltas vs `006`, Tunables pointer, link to `specs/001-main-brew-logic/`)

---

## Phase 2: Foundational (Blocking Prerequisites)

**Purpose**: Core heater, panel link, FSM shell, I/O, and safety that MUST exist before any user story

**⚠️ CRITICAL**: No user story work can begin until this phase is complete

- [X] T005 Port thermocouple read, pot EMA, PI heater window PWM, dimmer curve, OLED idle layout, watchdog, and unused-pin setup from `scripts/006_thermoblock_pi_heater.cpp` into `scripts/013_main_brew_logic.cpp` using Tunables (`SAFETY_CUTOFF_C` raised for steam)
- [X] T006 Implement panel UART framing (`sendToPanel`, RX line buffer ≤`LINK_CODE_MAX_LEN`, parse `B1`/`B2`/`B3`) in `scripts/013_main_brew_logic.cpp` per `specs/001-main-brew-logic/contracts/panel-uart.md`
- [X] T007 [P] Implement USB Serial service parser skeleton in `scripts/013_main_brew_logic.cpp` (accept `DC0`; optionally log unknown; leave DC handlers stubbed until US5)
- [X] T008 Define `MachineState` enum (`ESPRESSO_HEAT`, `ESPRESSO_READY`, `BREW_1`, `BREW_2`, `STEAM_HEAT`, `STEAM_READY`, `STEAM_FLOW`, `STEAM_COOL`, `FAULT` — без `COLD_START`) and central `onPanelButton` / `loop` dispatch stubs in `scripts/013_main_brew_logic.cpp` per `specs/001-main-brew-logic/data-model.md` and `contracts/main-fsm.md`
- [X] T009 Implement shared helpers in `scripts/013_main_brew_logic.cpp`: `espressoTargetC` from pot, `activeTargetC` mode ESPRESSO|STEAM, ready criterion (`READY_BAND_C` + `READY_HOLD_MS`), `setPumpPercent` / pump-authority default `PUMP_OFF_PCT` outside brew/steam flow, `enterFault` (heater OFF, pump 0, OLED fault)
- [X] T010 [P] Wire inputs in `scripts/013_main_brew_logic.cpp`: `STEAM_HANDLE_PIN` (D10) read API; `FLOWMETER_PIN` (D5) pulse counter ISR/poll with reset-on-brew-start hook (display units later)
- [X] T011 Implement `coolOrReady()` in `scripts/013_main_brew_logic.cpp` per `contracts/main-fsm.md` (target→espresso pot; if hotter → `LT1`/`STEAM_COOL`; else `LT0` then `HE1`/`ESPRESSO_HEAT` or `ESPRESSO_READY`)

**Checkpoint**: Foundation ready — heater, link, FSM shell, I/O, and helpers compile; user stories can start

---

## Phase 3: User Story 1 - Увімкнення та розігрів до готовності (Priority: P1) 🎯 MVP

**Goal**: Power-on espresso heat with `HE1`/`HE0`, ignore all buttons until ready

**Independent Test**: Power board with temp pot set; ≤1 s see `HE1`; buttons do not start pump/steam; after `Tt≥target−READY_BAND_C` for `READY_HOLD_MS` → `HE0` even if overshoot (quickstart S1)

### Implementation for User Story 1

- [X] T012 [US1] On `setup`/power-on in `scripts/013_main_brew_logic.cpp`: enter `ESPRESSO_HEAT`, set `activeTargetC` from espresso pot, send `HE1` immediately (FR-001, FR-002)
- [X] T013 [US1] In `ESPRESSO_HEAT` loop path of `scripts/013_main_brew_logic.cpp`: run PI to pot target; when ready criterion holds continuously → send `HE0`, transition `ESPRESSO_READY` (FR-002, SC-001)
- [X] T014 [US1] In button matrix for `ESPRESSO_HEAT` (and `FAULT`) in `scripts/013_main_brew_logic.cpp`: ignore `B1`/`B2`/`B3` with no pump/mode/indication side effects (FR-003)
- [X] T015 [US1] Keep pump at `PUMP_OFF_PCT` throughout heat/ready idle in `scripts/013_main_brew_logic.cpp` regardless of pump pot (FR-019)
- [X] T016 [US1] Ensure fault path in `scripts/013_main_brew_logic.cpp` latches `FAULT` (heater OFF, pump 0, OLED fault) and stays until **power cycle** — no auto-recovery (FR-018)

**Checkpoint**: US1 alone — heat → ready → buttons ignored until `HE0`

---

## Phase 4: User Story 2 - Приготування 1 еспресо з преінфузією (Priority: P1) ⚠️ SUPERSEDED by Phase 12

**Goal** *(historical)*: From ready, `B1` runs preinfusion/pause/flow… → **Session 4**: `B1` = cold flush (`COLD_FLUSH`); see Phase 12 T066–T068.

**Independent Test** *(historical S2 brew-1)* → **Current**: quickstart S2 cold flush; brew-flow only on US3/`BREW_2` (Phase 12 T069).

### Implementation for User Story 2

- [X] T017 [US2] On `B1` from `ESPRESSO_READY` in `scripts/013_main_brew_logic.cpp`: send `P11`, enter `BREW_1`, reset water counter, start `PREINFUSE` phase (FR-004)
- [X] T018 [US2] Implement brew phase machine for `BREW_1` in `scripts/013_main_brew_logic.cpp`: `PREINFUSION_MS` @ `PREINFUSION_PCT` → `PREINFUSION_PAUSE_MS` @ `PUMP_OFF_PCT` → `FLOW` at live pump pot (ignore pot during preinfusion) (FR-004, SC-002)
- [X] T019 [US2] On repeat `B1` in `BREW_1` in `scripts/013_main_brew_logic.cpp`: pump `PUMP_OFF_PCT`, send `P10`, return `ESPRESSO_READY` within `BUTTON_REACT_MAX_MS` budget (FR-005, SC-003)
- [X] T020 [US2] Ignore `B2`/`B3` during `BREW_1` in `scripts/013_main_brew_logic.cpp` (FR-005)
- [X] T021 [US2] During `BREW_1` OLED path in `scripts/013_main_brew_logic.cpp`: every `BREW_DISPLAY_INTERVAL_MS` show water counter (pulses or ml via `FLOW_PULSES_PER_ML`), block temp, pump % (FR-008, SC-004)
- [X] T022 [US2] Keep espresso PI target from temp pot during brew in `scripts/013_main_brew_logic.cpp`; on fault abort brew (pump 0, no dangling `P11`) — *delta PI gains: Phase 10 T054/T055*

**Checkpoint**: US1+US2 — single-shot brew works end-to-end from ready; brew-flow PI gains → Phase 10

---

## Phase 5: User Story 3 - Приготування 2 еспресо з преінфузією (Priority: P1)

**Goal**: Same brew profile as US2 with `B2` / `P21` / `P20`

**Independent Test**: From ready, `B2` → same timing/power sequence → stop with `B2`/`P20`; `B1`/`B3` ignored (quickstart S3); same brew-flow PI as US2 in `FLOW`

### Implementation for User Story 3

- [X] T023 [P] [US3] On `B2` from `ESPRESSO_READY` in `scripts/013_main_brew_logic.cpp`: send `P21`, enter `BREW_2`, reset counter, reuse shared brew phase machine (FR-006)
- [X] T024 [US3] On repeat `B2` in `BREW_2` in `scripts/013_main_brew_logic.cpp`: pump off, send `P20`, return `ESPRESSO_READY`; ignore `B1`/`B3` during `BREW_2` (FR-007)
- [X] T025 [US3] Confirm `BREW_2` uses same OLED brew display path as `BREW_1` in `scripts/013_main_brew_logic.cpp` (FR-008)

**Checkpoint**: Both shot modes independently stoppable; foreign buttons ignored

---

## Phase 6: User Story 4 - Режим пару (Priority: P2)

**Goal**: Steam heat to 120 °C, handle-driven pulses, idle/`B3` cancel via cool path; ignore espresso buttons in steam/cool

**Independent Test**: From ready run quickstart S4 (оновлений — Phase 9 + **Phase 10**)

### Implementation for User Story 4

> **Superseded by Phase 9 + Phase 10**. T026–T032 = baseline; T042–T051 = session 2; T048 behavior superseded by Phase 10 T056 (no flow pause).

- [X] T026 [US4] On `B3` from `ESPRESSO_READY` in `scripts/013_main_brew_logic.cpp`: send `HS1`, enter `STEAM_HEAT`, `activeTargetC=STEAM_TARGET_C` (FR-009, FR-013) — *delta: T044 `enterSteam()`*
- [X] T027 [US4] In `STEAM_HEAT` of `scripts/013_main_brew_logic.cpp`: heat to steam target; on `|Tt−STEAM_TARGET_C|≤STEAM_READY_BAND_C` send `HS0` immediately (**no** `READY_HOLD_MS`) and enter `STEAM_READY` (FR-011, SC-005) — *delta: T043/T045 `Tt ≥ STEAM_TARGET_C`*
- [X] T028 [US4] On `B3` during `STEAM_HEAT` in `scripts/013_main_brew_logic.cpp`: cancel via `coolOrReady()` (FR-010)
- [X] T029 [US4] In `STEAM_READY` of `scripts/013_main_brew_logic.cpp`: open handle → `SS1`/`STEAM_FLOW`; closed idle `STEAM_IDLE_EXIT_MS` → `LT1`/`STEAM_COOL`; `B3` → `coolOrReady()` without `SS1` (FR-012, FR-014, FR-021, SC-006/007) — *delta: T042 idle=3000, T046 auto-reheat*
- [X] T030 [US4] Implement steam pulse pump in `STEAM_FLOW` of `scripts/013_main_brew_logic.cpp`: `STEAM_PULSE_ON_MS`/`STEAM_PULSE_OFF_MS` @ `STEAM_PULSE_PCT`; handle close → `SS0`, pump 0, then `coolOrReady()` (not idle `HS0` / 3 s) (FR-012, FR-015, SC-006) — *delta: T047 close→HS0*
- [X] T031 [US4] Complete `STEAM_COOL` in `scripts/013_main_brew_logic.cpp`: target espresso pot; ready criterion → `LT0` → `ESPRESSO_READY`; ignore `B1`/`B2` in all steam/cool states; ignore `B3` in `STEAM_FLOW`/`STEAM_COOL` (FR-014, FR-022) — *delta: T050 `B3`→enterSteam*
- [X] T032 [US4] Hold steam PI near `STEAM_TARGET_C` until exit and keep `SAFETY_CUTOFF_C` protective in `scripts/013_main_brew_logic.cpp` (FR-013, FR-018) — *delta: T046/T049 maintain target; Phase 10 steam-flow gains*

**Checkpoint**: Baseline steam landed; complete **Phase 10** before stand S4 pass against current spec

---

## Phase 7: User Story 5 - Нагадування про декальцинацію (Priority: P3)

**Goal**: Non-blocking 28×86400 s accumulated-uptime EEPROM reminder (no RTC) with USB `DC0` clear

**Independent Test**: Shorten `DECALC_INTERVAL_S` or force; one `DC1`; power-cycle mid-interval keeps accumulated seconds; USB `DC0` clears panel + EEPROM accumulator (quickstart S5)

### Implementation for User Story 5

- [X] T033 [US5] Define EEPROM layout (`DECALC_EEPROM_MAGIC`, `accumulatedOnSeconds`, `dcLatched`) and load/save helpers in `scripts/013_main_brew_logic.cpp` per `data-model.md` / research (FR-016)
- [X] T034 [US5] In loop of `scripts/013_main_brew_logic.cpp`: accumulate on-seconds (uptime only while powered), persist every `DECALC_SAVE_EVERY_S`; when `≥ DECALC_INTERVAL_S` and not latched → send one `DC1`, set `dcLatched` (FR-016, SC-008)
- [X] T035 [US5] On USB `DC0` in `scripts/013_main_brew_logic.cpp`: send panel `DC0`, clear latch, zero `accumulatedOnSeconds` and persist (FR-023); optional test `DC1` force for stand
- [X] T036 [US5] Ensure decalc path never blocks brew/heat/steam transitions in `scripts/013_main_brew_logic.cpp` (SC-008)

**Checkpoint**: All user stories independently functional on stand

---

## Phase 8: Polish & Cross-Cutting Concerns

**Purpose**: Docs, compliance, and end-to-end stand validation

- [X] T037 [P] Complete `docs/main-brew-logic.md` (FSM summary, Tunables table pointer, Serial service commands, stand wiring, differences vs protocol example for `B3`@`HS0`)
- [X] T038 [P] Update `readme.md` to list `013_main_brew_logic.cpp` and link `docs/main-brew-logic.md` / feature specs
- [X] T039 Run magic-literal compliance check (`rg` for business literals like 120/2000/4000/40/500/1000/28/20.0/12.5/12.0/0.20/0.125/0.12 outside Tunables) on `scripts/013_main_brew_logic.cpp` per `contracts/tunable-constants.md` — після Phase 12 T078
- [ ] T040 Execute quickstart scenarios S1–S8 on dual-Nano stand; fix timing/SLA gaps against SC-001…SC-017 and SC-025 — після Phase 17 firmware; physical dual-Nano stand still required — *desk-check 2026-11-12: no serial devices; SLA logic fixes in 013 (heat-up only while Tt below target; fault clears P20/SS0; EEPROM defer in STEAM_COOL); Tunables drift synced in T041; pass criteria extended to SC-017 after T094 OLED desk-check; physical S1–S7 still required. After Phase 16: run on paired updated `011`+`015`; `B2` stop SLA = `BUTTON_REACT_MAX_MS`; `B1` stop SLA = `ESPRESSO_BUTTON_REACT_MAX_MS`. After Phase 17: include S8 and SC-025; S1 `HE0` is from 110 °C, not pot.*
- [X] T041 [P] Sync any Tunables default drift back into `specs/001-main-brew-logic/contracts/tunable-constants.md` if defaults changed during stand tuning — після T078; T077 aligns pulse ON=110 / idle=0 first — **DONE 2026-11-12**: contract defaults = firmware Tunables (stand-tuned)

---

## Phase 9: Delta — Steam clarify session 2 (US4) ✅ DONE

**Purpose**: Підтягнути `scripts/013_main_brew_logic.cpp` до clarify session 2. Не переписувати brew/decalc.

**Goal**: Пар: `Tt ≥ STEAM_TARGET_C` → `HS0`; idle 3 с → `LT1`; `SS0` → `HS0`; авто-догрів у `STEAM_READY`; `B3`@`STEAM_COOL` → `enterSteam()`

**Independent Test**: quickstart S4 session-2 subset (overshoot, close→HS0, idle→LT1, B3@cool). **Note**: flow Tt-drop behavior replaced by Phase 10.

**Depends on**: Phase 6 baseline; contracts session 2

### Implementation delta

- [X] T042 [US4] In Tunables of `scripts/013_main_brew_logic.cpp`: set `STEAM_IDLE_EXIT_MS=3000`, set `STEAM_READY_BAND_C=0.0f` (unused for HS0) with comments pointing to FR-011/FR-014 and `contracts/tunable-constants.md`
- [X] T043 [US4] Change steam-ready helper in `scripts/013_main_brew_logic.cpp` from `|Tt−STEAM_TARGET_C|≤STEAM_READY_BAND_C` to **`Tt ≥ STEAM_TARGET_C`** (no hold, no upper band; FR-011, SC-005)
- [X] T044 [US4] Add `enterSteam()` in `scripts/013_main_brew_logic.cpp` per `contracts/main-fsm.md`: `activeTargetC=STEAM_TARGET_C`; if `Tt ≥ STEAM_TARGET_C` → send `HS0`/`STEAM_READY` (+ reset idle clock); else `HS1`/`STEAM_HEAT`. Wire `B3` from `ESPRESSO_READY` through `enterSteam()` (FR-009)
- [X] T045 [US4] In `STEAM_HEAT` path of `scripts/013_main_brew_logic.cpp`: on steam-ready → `HS0`/`STEAM_READY`; if steam handle already open → immediately `SS1`/`STEAM_FLOW` (FR-026 resume from heat)
- [X] T046 [US4] In `STEAM_READY` of `scripts/013_main_brew_logic.cpp`: if `Tt < STEAM_TARGET_C` → send `HS1`, enter `STEAM_HEAT` (**not** `coolOrReady`); keep PI on `STEAM_TARGET_C` while handle open or closed until idle/cancel (FR-026, FR-013)
- [X] T047 [US4] In `STEAM_FLOW` of `scripts/013_main_brew_logic.cpp`: handle close → `SS0`, pump `PUMP_OFF_PCT`, return **`STEAM_READY`** and start/continue idle timer — **MUST NOT** call `coolOrReady()` (FR-015, SC-006)
- [X] T048 [US4] ~~In `STEAM_FLOW`: if `Tt < STEAM_TARGET_C` → `SS0`, pump 0, enter `STEAM_HEAT`~~ — **SUPERSEDED by Phase 10 T056** (session 3: stay in flow, no HS1/pause)
- [X] T049 [US4] In `STEAM_READY` idle of `scripts/013_main_brew_logic.cpp`: count `STEAM_IDLE_EXIT_MS` only with handle closed and no button events; open handle / `STEAM_FLOW` resets or pauses timer; on expiry → `LT1`/`STEAM_COOL` + drop steam target via same cool path as cancel (FR-014, SC-007)
- [X] T050 [US4] In `onPanelButton` for `STEAM_COOL` in `scripts/013_main_brew_logic.cpp`: `B3` → `enterSteam()` (FR-025, SC-009); keep `B1`/`B2` ignored; keep `B3` ignored only in `STEAM_FLOW` (FR-022)
- [X] T051 [P] [US4] Verify `docs/main-brew-logic.md` FSM/rules match Phase 9 behavior; fix any leftover «close→coolOrReady» / «idle=0» / «± band» wording
- [X] T052 [US4] Stand-validate quickstart S4 against SC-005…SC-010 (**після Phase 10**; includes continuous pulse + PI profiles) — **closed via T059 desk-check** (S4 continuous pulse + steam-flow PI / SC-006·SC-010 code paths); full physical S4 + SC-005…SC-009 timings remain under T040

**Checkpoint**: Session 2 steam landed; **Phase 10 required** before claiming S4 pass on current spec

---

## Phase 10: Delta — Clarify session 3 (US2 + US4) ✅ DONE (desk-check)

**Purpose**: Continuous steam pulse below 120 °C + three PI profiles (base / brew-flow 3× / steam-flow 2×) per clarify 2026-11-11 session 3, `plan.md`, `contracts/main-fsm.md`, `tunable-constants.md`.

**Goal**:
1. `STEAM_FLOW` + `Tt < STEAM_TARGET_C` → stay in flow, keep pulses, **no** `HS1`/`SS0` (FR-026).
2. Auto-`HS1` **only** from `STEAM_READY` with handle closed.
3. PI: base idle; brew-flow only in brew `FLOW`; steam-flow entire `STEAM_FLOW` (FR-027 / SC-010).

**Independent Test**: quickstart S2 (PI switches at `FLOW`) + S4 steps 8–9 (closed-handle auto-HS1; open-handle continuous pulse below target) + SC-010

**Depends on**: Phase 9 code; contracts/plan already refreshed by `/speckit-plan`

### Implementation delta

- [X] T053 [P] Add Tunables `HEATER_KP_BREW=15.0`, `HEATER_KI_BREW=0.15`, `HEATER_KP_STEAM=10.0`, `HEATER_KI_STEAM=0.10` (comments FR-027 / 3× & 2× of base) in `scripts/013_main_brew_logic.cpp` matching `specs/001-main-brew-logic/contracts/tunable-constants.md`
- [X] T054 In heater PI step of `scripts/013_main_brew_logic.cpp`: select active Kp/Ki — brew-flow iff `(BREW_1|BREW_2) && BrewPhase==FLOW`; steam-flow iff `STEAM_FLOW`; else base (`HEATER_KP`/`HEATER_KI`); switch within ≤ one `CONTROL_INTERVAL_MS`; keep `SAFETY_CUTOFF_C` common; no target-offset / no feed-forward (FR-027, SC-010)
- [X] T055 [US2] Confirm brew path in `scripts/013_main_brew_logic.cpp`: PREINFUSE/PAUSE use base PI; entering `FLOW` uses brew-flow gains; leaving brew (`P10`/`P20` / fault) returns to base (FR-027, SC-010; quickstart S2)
- [X] T056 [US4] In `STEAM_FLOW` of `scripts/013_main_brew_logic.cpp`: **remove** T048 branch (`Tt < STEAM_TARGET_C` → `SS0`/pump 0/`STEAM_HEAT`); keep pulse pump running while handle open; continue heating with steam-flow PI; **MUST NOT** send `HS1`/`SS0` solely due to temp drop (FR-026, SC-006)
- [X] T057 [US4] In `STEAM_READY` of `scripts/013_main_brew_logic.cpp`: keep auto-`HS1` only when handle is **closed** and `Tt < STEAM_TARGET_C`; do not apply that transition while already in `STEAM_FLOW` (FR-026)
- [X] T058 [P] [US4] Update `docs/main-brew-logic.md` if any leftover «flow Tt drop → HS1 / pause pump» wording remains; confirm three PI profiles documented
- [X] T059 [US4] Stand-validate quickstart S2 (brew-flow) + S4 (continuous pulse below 120 + steam-flow PI) against SC-006/SC-010; then resume Phase 8 T039–T041 / close T052 — **desk-check; hardware stand pending** (see Notes). Phase 8 T039–T041 unblocked; T052 closed.

**Checkpoint**: Phase 10 code + desk-check done; **Phase 11** raises gains + FF after stand showed B too weak

---

## Phase 11: Delta — Stand retune option C (US2 + US4) ✅ CODE DONE

**Purpose**: Після стенду 3×/2× без FF виявилось мало → option **C**: brew **4×** + FF, steam **2.5×** + FF (FR-027 / SC-010).

**Goal**:
1. Tunables: `HEATER_KP/KI_BREW=20/0.20`, `HEATER_FF_BREW_PCT=20`; `HEATER_KP/KI_STEAM=12.5/0.125`, `HEATER_FF_STEAM_PCT=12`.
2. `updateHeaterPi`: додавати FF лише в brew-`FLOW` / `STEAM_FLOW`, clamp 0…100 з anti-windup.
3. Docs/contracts already refreshed; verify `013` + `docs/main-brew-logic.md`.

**Independent Test**: quickstart S2/S4 — менше просідання Tt під час flow vs попередні 3×/2×; SC-010

### Implementation delta

- [X] T060 [P] Update Tunables in `scripts/013_main_brew_logic.cpp` to option C gains + `HEATER_FF_BREW_PCT` / `HEATER_FF_STEAM_PCT` per `contracts/tunable-constants.md`
- [X] T061 In `updateHeaterPi` of `scripts/013_main_brew_logic.cpp`: apply selected FF % additively during brew-`FLOW` / `STEAM_FLOW` only; include FF in anti-windup raw; clamp output 0…100 (FR-027)
- [X] T062 [P] Sync `docs/main-brew-logic.md` PI section to 4×/2.5× + FF (if not already)
- [ ] T063 Stand-validate S2/S4 temperature hold with option C — **deferred behind Phase 12** (re-run as part of T078 / T040 after session-4 behavior lands) — *desk-check 2026-11-12: PI select/FF/anti-windup/forced-OFF paths OK vs contracts; Tunables=stand-tuned 25/0.25+FF25 & 20/0.20+FF20 (option C evolved via T041); docs/comment drift synced; NO_SERIAL / physical dual-Nano still required. Post–Phase 12 hold scenarios: **S3** (brew-flow) + **S4** (steam-flow) (+ S7 heat-up); S2=COLD_FLUSH heater OFF*

**Checkpoint**: Option C in firmware; physical stand after Phase 12

---

## Phase 12: Delta — Clarify session 4 (US1 + US2 + US3 + US4) ✅ DONE

**Purpose**: Підтягнути `013` до clarify 2026-11-12 session 4 / refreshed plan+contracts: вихід з пару лише `B1`/`B2`; `B1`=холодний пролив; `STEAM_COOL`+ручка→імпульси/ТЕН OFF; heat-up ПІ. Панель `011` **без змін**.

**Goal**:
1. Idle/`B3`-cancel off; `B1`/`B2` у `HS1`/`HS0`/`STEAM_FLOW` → `coolOrReady()`/`LT1`.
2. `BREW_1` → `COLD_FLUSH` (4 с @ 100 %, ТЕН OFF, `P11`/`P10`); `B2` лишається єдиним еспресо.
3. `STEAM_COOL` (FR-028): ТЕН OFF; відкрита ручка → `STEAM_PULSE_*`; ready → помпа 0 + `LT0` навіть якщо ручка відкрита.
4. Heat-up профіль у `ESPRESSO_HEAT`/`STEAM_HEAT`; критерії `HE0`/`HS0` без змін.

**Independent Test**: quickstart S1 (heat-up), S2 (cold flush), S3 (brew-2 only), S4 (exit via B1/B2, no idle, LT1+handle pulses, SC-011) + SC-010/012

**Depends on**: Phase 11 code; plan/contracts/data-model/quickstart already refreshed by `/speckit-plan`

### Implementation delta

- [X] T064 [P] In Tunables of `scripts/013_main_brew_logic.cpp`: set `STEAM_IDLE_EXIT_MS=0`; add `COLD_FLUSH_MS=4000`, `COLD_FLUSH_PCT=100`, `HEATER_KP_HEAT`/`HEATER_KI_HEAT` (стартово ~2.4× base per contract), `HEAT_UP_OVERSHOOT_OK_C=5.0` with FR-014/027/028 comments matching `contracts/tunable-constants.md`
- [X] T065 In `scripts/013_main_brew_logic.cpp`: rename `MachineState::BREW_1` → `COLD_FLUSH` (and all case/labels/OLED strings); update comments that still say «1 espresso preinfusion» (data-model.md)
- [X] T066 [US2] Replace brew-1 preinfusion machine with cold flush in `scripts/013_main_brew_logic.cpp`: from `ESPRESSO_READY` + `B1` → `P11`, enter `COLD_FLUSH`, reset counter, pump `COLD_FLUSH_PCT` for `COLD_FLUSH_MS`; heater forced OFF; timeout → `P10`/`ESPRESSO_READY` (FR-004, SC-002)
- [X] T067 [US2] In `COLD_FLUSH` of `scripts/013_main_brew_logic.cpp`: repeat `B1` → early stop (`PUMP_OFF_PCT`, `P10`, `ESPRESSO_READY`); ignore `B2`/`B3`; OLED brew-metrics path reuse for flush (FR-005, FR-008, SC-003/004)
- [X] T068 [US2] Block cold-flush start in `scripts/013_main_brew_logic.cpp` when already in `BREW_2` / `STEAM_HEAT` / `STEAM_FLOW` / `STEAM_COOL` (and during `HS0`/`SS0` treat `B1` as steam-exit, not flush) per FR-004/FR-022
- [X] T069 [US3] Confirm `BREW_2` path in `scripts/013_main_brew_logic.cpp` remains sole espresso preinfusion/`P21`/`P20`; brew-flow PI only for `BREW_2`+`FLOW` (remove any `BREW_1`/`COLD_FLUSH` from brew-flow selector) (FR-006/007/027, SC-010)
- [X] T070 [US4] In `onPanelButton` of `scripts/013_main_brew_logic.cpp` for `STEAM_HEAT`/`STEAM_READY`/`STEAM_FLOW`: `B1`/`B2` → `coolOrReady()`; `B3` → ignore (supersede T028/T029/T050 cancel/`B1`ignore) (FR-010/014/021/022, SC-005/007)
- [X] T071 [US4] In `STEAM_READY` of `scripts/013_main_brew_logic.cpp`: **remove/disable** idle expiry → `LT1` (T049 path); with `STEAM_IDLE_EXIT_MS=0` MUST NOT auto-cool (FR-014, SC-007)
- [X] T072 [US4] Update `coolOrReady()` in `scripts/013_main_brew_logic.cpp` per session-4 `contracts/main-fsm.md`: only entry from `B1`/`B2` steam-exit; stop steam pulses; enter `STEAM_COOL` with heater OFF; do not call from idle/`B3`/`SS0` (FR-014/028)
- [X] T073 [US4] In `STEAM_COOL` of `scripts/013_main_brew_logic.cpp`: force heater OFF; if handle open run `STEAM_PULSE_*` @ `STEAM_PULSE_PCT`; on espresso ready criterion → pump 0 even if handle open, send `LT0`, `ESPRESSO_READY`; keep `B3`→`enterSteam()`; keep `B1`/`B2` blocked for flush/brew (FR-025/028, SC-011)
- [X] T074 [US1] In `updateHeaterPi` of `scripts/013_main_brew_logic.cpp`: select heat-up (`HEATER_KP_HEAT`/`HEATER_KI_HEAT`) for `ESPRESSO_HEAT` and `STEAM_HEAT`; keep base for ready/preinfuse/pause/`STEAM_READY`; forced OFF for `COLD_FLUSH`/`STEAM_COOL`/`FAULT`; brew/steam-flow unchanged; no change to `HE0`/`HS0` criteria (FR-027, SC-010/012)
- [X] T075 [P] [US4] Sync `docs/main-brew-logic.md` to session 4: cold flush, steam exit via B1/B2, idle=0, B3 ignore in HS/SS, LT1+handle pulses, four PI profiles, panel unchanged
- [X] T076 [P] Update Phase 4/US2 wording leftovers in `specs/001-main-brew-logic/tasks.md` Notes only if needed; ensure `readme.md` still points at current docs (no panel change)
- [X] T077 Align Tunables drift from T041 notes in `scripts/013_main_brew_logic.cpp`: `STEAM_PULSE_ON_MS` → contract **110** (unless stand retunes into contract); `STEAM_IDLE_EXIT_MS` → **0** (session 4)
- [X] T078 Desk-check / stand-validate quickstart S1–S4 + S7 against SC-001…SC-012 after T064–T074; then resume Phase 8 T039–T041 / T040 / T063 — **desk-check PASS** (enterSteam open-handle→SS1 + HE0 band/hold fixed); physical dual-Nano stand still needed for T040/T063

**Checkpoint**: Session 4 behavior in `013`; physical stand → polish (superseded focus → Phase 13)

---

## Phase 13: Delta — Clarify 2026-11-15 (US1 + US2 + US3 + US4) ✅ DONE

**Purpose**: Підтягнути `013` до clarify/plan 2026-11-15: дві цілі пару (120/128), діапазони pot (85…105 °C, 50…100 %), OLED layouts (brew / cold flush countdown / steam+cool). Панель `011` **без змін**. Стендові ПІ **не чіпати**.

**Goal**:
1. `STEAM_READY_TARGET_C=120` / `STEAM_FLOW_TARGET_C=128`; `HS0`/auto-`HS1` на 120; `STEAM_FLOW` тримає 128; `SS0` → знову 120.
2. `TARGET_MIN/MAX_C=85/105` (підтвердити); `PUMP_MIN/MAX_PCT=50/100` + мапінг A0.
3. OLED `BREW_2`: Tt / уставка / ТЕН% / помпа% (FR-008) — **labels superseded by Phase 14**.
4. OLED `COLD_FLUSH`: «Cold flush N s» countdown (FR-033).
5. OLED пар + `STEAM_COOL`: Tt / ТЕН% / `open`|`close` (FR-029) — **labels superseded by Phase 14**.
6. **MUST NOT** змінювати `HEATER_KP_*` / `HEATER_KI_*` / `HEATER_FF_*` у цій фазі.

**Independent Test**: quickstart S2 (countdown), S3 (brew OLED + pump 50…100), S4 (120/128 + steam OLED), S7 (pot ranges) + SC-013…SC-016

**Depends on**: Phase 12 code done; plan/contracts/data-model/quickstart refreshed by `/speckit-plan` 2026-11-15

### Implementation delta

- [X] T079 In Tunables of `scripts/013_main_brew_logic.cpp`: add `STEAM_READY_TARGET_C=120.0f`, `STEAM_FLOW_TARGET_C=128.0f`, `PUMP_MIN_PCT=50`, `PUMP_MAX_PCT=100`; keep/confirm `TARGET_MIN_C=85` / `TARGET_MAX_C=105`; ensure `SAFETY_CUTOFF_C > STEAM_FLOW_TARGET_C`; leave legacy `STEAM_TARGET_C` only as alias=`STEAM_READY_TARGET_C` or remove; **do not change** any `HEATER_KP_*`/`HEATER_KI_*`/`HEATER_FF_*` (FR-030/031/032, contracts/tunable-constants.md)
- [X] T080 [US4] In `scripts/013_main_brew_logic.cpp`: replace single-steam-target usage so `enterSteam()` / `STEAM_HEAT` / `STEAM_READY` / steam-ready helper / auto-`HS1` use `STEAM_READY_TARGET_C` (120); on handle open → `STEAM_FLOW` set `activeTargetC=STEAM_FLOW_TARGET_C` (128); on handle close/`SS0` restore 120 (FR-009/011/012/015/026/032, SC-015)
- [X] T081 [US4] In `STEAM_FLOW` of `scripts/013_main_brew_logic.cpp`: keep PI target 128 while handle open; Tt drop below 128 (or 120) MUST stay in flow with continuous pulses and no `HS1`/`SS0` (FR-026, SC-006)
- [X] T082 [US3] In pot-read path of `scripts/013_main_brew_logic.cpp`: map pump pot A0 to `PUMP_MIN_PCT`…`PUMP_MAX_PCT` (50…100) the same way A1 maps to `TARGET_MIN_C`…`TARGET_MAX_C`; confirm espresso target stays 85…105 (FR-030/031, SC-014)
- [X] T083 [US3] In OLED `BREW_2` path of `scripts/013_main_brew_logic.cpp`: every `BREW_DISPLAY_INTERVAL_MS` show current Tt, setpoint (`espressoTargetC`/`activeTargetC`), heater %, pump % — water counter NOT required on OLED (FR-008, SC-004)
- [X] T084 [US2] In OLED `COLD_FLUSH` path of `scripts/013_main_brew_logic.cpp`: show countdown `Cold flush N s` where `N=ceil(remainingMs/1000)`; do not reuse brew-metrics layout (FR-033, SC-016)
- [X] T085 [US4] In OLED path of `scripts/013_main_brew_logic.cpp` for `STEAM_HEAT`/`STEAM_READY`/`STEAM_FLOW`/`STEAM_COOL`: show Tt, heater % (0 in cool), and handle state `open` or `close` (FR-029, SC-013)
- [X] T086 [P] Sync `docs/main-brew-logic.md` to 2026-11-15: dual steam targets, pot ranges, OLED layouts; note PI stand values left unchanged
- [X] T087 Desk-check / stand-validate quickstart S2–S4 + S7 against SC-013…SC-016 (and still SC-001…SC-012) after T079–T085; then resume Phase 8 T040 physical dual-Nano — **desk-check PASS 2026-11-15** (S2–S4/S7 + SC-013…016 + SC-001…012 code paths OK after T079–T085); physical dual-Nano stand / T040 still pending (NO_SERIAL in this environment)
- [X] T088 [P] Run magic-literal compliance `rg` on `scripts/013_main_brew_logic.cpp` for business literals 85/105/120/128/50 (pot/steam) outside Tunables per `contracts/tunable-constants.md`

**Checkpoint**: Phase 13 DONE; OLED label / HE1–HE0 telemetry → Phase 14; physical stand → T040 (після Phase 14 desk-check)

---

## Phase 14: Delta — HE1/HE0 OLED + shared labels (US1 + US3 + US4) ✅ DONE (desk-check; physical → T040)

**Purpose**: Підтягнути OLED у `013` до clarify/plan 2026-11-15 (другий раунд): FR-034 для `ESPRESSO_HEAT`/`ESPRESSO_READY` (`HE1`/`HE0`) і спільний зрозумілий словник labels для brew/steam. Панель `011` **без змін**. Стендові ПІ **не чіпати**.

**Goal**:
1. **FR-034 / SC-017**: у `ESPRESSO_HEAT` і `ESPRESSO_READY` показувати `T_current`, `T_target`, `Heat_power`, `Pump_current` (команда; зазвичай 0), `Pump_target` (pot A0); layout **4 рядки** (помпи на одному); refresh @ `BREW_DISPLAY_INTERVAL_MS`.
2. **FR-008**: `BREW_2` — ті самі labels для спільних полів; **без** `Pump_target`; прибрати сирі `Tt`/`S`/`H`/`Pp`.
3. **FR-029 / FR-024**: пар + `STEAM_COOL` — `T_current` / `Heat_power` / `Valve open`|`Valve close` (short `T_now`/`Heat`/`V open`|`V close`); прибрати голі `open`/`close`.
4. Short aliases з `contracts/tunable-constants.md` § OLED labels, якщо повний текст не вміщується в 128 px.
5. **MUST NOT** змінювати `HEATER_KP_*` / `HEATER_KI_*` / `HEATER_FF_*`.

**Independent Test**: quickstart S1 (FR-034 / SC-017), S3 (labeled brew OLED), S4 (Valve labels) + SC-004/013/017

**Depends on**: Phase 13 DONE; plan/contracts/data-model/quickstart refreshed by `/speckit-plan` (HE1/HE0 + labels)

### Implementation delta

- [X] T089 [US1] In `scripts/013_main_brew_logic.cpp`: add `showEspressoHeatReadyOled()` (або еквівалент) for `ESPRESSO_HEAT`/`ESPRESSO_READY` per FR-034 — 4 rows: `T_current` → `T_target` → `Heat_power` → (`Pump_current` + `Pump_target`); values from `tempBlockC`, `activeTargetC`/`espressoTargetC`, `heaterPercent`, `pumpCommandPct`, `potPumpPercent` (A0 mapped to `PUMP_MIN_PCT`…`PUMP_MAX_PCT`); use short aliases `T_now`/`T_tar`/`Heat`/`P_now`/`P_tar` if width requires; forbid raw `Tt`/`S`/`H`/`Pp`/`Ps` (SC-017, contracts/main-fsm.md OLED authority, contracts/tunable-constants.md § OLED labels)
- [X] T090 [US1] In `updateOled` of `scripts/013_main_brew_logic.cpp`: route `ESPRESSO_HEAT` and `ESPRESSO_READY` to the FR-034 renderer; refresh at `BREW_DISPLAY_INTERVAL_MS` (same cadence as brew/flush); do not use legacy `006`-style idle-only layout for these states (FR-034, quickstart S1)
- [X] T091 [US3] In `showBrew2Oled` of `scripts/013_main_brew_logic.cpp`: replace `Tt=`/`S=`/`H=`/`Pp=` with shared labels `T_current`/`T_target`/`Heat_power`/`Pump_current` (short `T_now`/`T_tar`/`Heat`/`P_now`); MUST NOT add `Pump_target` (FR-008, SC-004)
- [X] T092 [US4] In `showSteamOled` of `scripts/013_main_brew_logic.cpp`: replace `Tt=`/`H=` and bare `open`/`close` with `T_current`/`Heat_power`/`Valve open`|`Valve close` (short `T_now`/`Heat`/`V open`|`V close`); keep `Heat_power=0` in `STEAM_COOL` (FR-024/029, SC-013)
- [X] T093 [P] Sync `docs/main-brew-logic.md` to FR-034 + shared OLED label dictionary (heat/ready 5 fields / 4 rows; brew 4 fields; steam Valve labels); note Phase 13 OLED field sets still apply with new names
- [X] T094 Desk-check / stand-validate quickstart S1 (HE1/HE0 OLED), S3 (brew labels), S4 (Valve labels) against SC-004/013/017 after T089–T092; then resume Phase 8 T040 physical dual-Nano (extend pass criteria to SC-017) — **desk-check PASS 2026-11-15** (S1 FR-034/`showEspressoHeatReadyOled` @500 ms: `T_now`/`T_tar`/`Heat`/`P_now`/`P_tar`; S3 FR-008/`showBrew2Oled`: same without `P_tar`; S4 FR-029/`showSteamOled`: `T_now`/`Heat`/`V open|V close`, Heat=0 in `STEAM_COOL`; routing matches contracts); physical dual-Nano / T040 still pending (NO_SERIAL in this environment); T040 pass criteria now SC-001…SC-017
- [X] T095 [P] Grep `scripts/013_main_brew_logic.cpp` for forbidden OLED label leftovers (`Tt=`, `S=`, `H=`, `Pp=`, bare `print(F("open"))` / `close` in steam path) and remove/replace per contracts/tunable-constants.md § OLED labels — **clean after fix 2026-11-15**: fallback `updateOled` path had `Tt=`/`S=`/`P=` → replaced with `T_now`/`T_tar`/`Heat`; brew/steam/FR-034 paths already clean; steam `V open`/`V close` OK; Serial `Tt=` warn left (not OLED)
- [X] T096 [P] Confirm `specs/001-main-brew-logic/contracts/tunable-constants.md` § OLED labels and `contracts/main-fsm.md` OLED authority stay aligned with code comments in `scripts/013_main_brew_logic.cpp` after T089–T092 (no PI retune) — **aligned 2026-11-15**: contracts § OLED labels + main-fsm OLED authority match `showEspressoHeatReadyOled` / `showBrew2Oled` / `showSteamOled` / cold-flush / FAULT comments+strings (short `T_now`/`T_tar`/`Heat`/`P_now`/`P_tar`/`V open|V close`); stale file-header 006 OLED (`Tt`/`S`/`P`) + `BREW_DISPLAY_INTERVAL_MS` comment updated to Phase 14; PI Tunables untouched

**Checkpoint**: Phase 14 DONE (T089–T096); desk-check T094 PASS; physical dual-Nano stand → T040 (SC-001…SC-017) only deferred item

---

## Phase 15: Delta — Espresso button gestures on panel (US1–US5)

**Purpose**: Розпізнавати одиночне / подвійне / довге «1»/«2» на платі кнопок; основна споживає готові коди. Одиночні дії матриці лишаються; `D*`/`L*` у цій фічі ігноруються.

**Goal**:
1. **FR-035 / FR-041**: `BTN_DOUBLE_CLICK_MS` (дефолт 600) і `BTN_LONG_PRESS_MS` (дефолт 2000) — іменовані константи на початку `011`; у класифікаторі немає літералів `600`/`2000`.
2. **FR-036 / FR-017**: панель класифікує «1»/«2»; коди `B1`/`B2`/`D1`/`D2`/`L1`/`L2`; `B3`/`R3` без змін; кадр ≤ 3 символи.
3. **FR-037 / FR-039 / FR-040**: `B*` лише коли жест уже не double/long; `D*` на початку другого press у вікні від першого press; `L*` у момент long, без очікування release і без `B*` після release.
4. **FR-035**: основна ігнорує `D*`/`L*` (без помпи / режиму / LED); одиночні `B1`/`B2` зберігають матрицю.
5. **SC-003**: зупинка повторним одиночним `B1`/`B2` ≤ `ESPRESSO_BUTTON_REACT_MAX_MS` (`BTN_DOUBLE_CLICK_MS` + debounce + UART).
6. **FR-038 / SC-022**: приймання лише на парі оновлених `011`+`015`.
7. Research defaults: незалежні класифікатори «1» і «2»; після `D*`/`L*` новий жест; друге press double, утримане ≥ long, дає лише `D*`.

**Independent Test**:
- **US1**: S1 + G2/G3 під час `ESPRESSO_HEAT` — помпа 0; `D*`/`L*` не змінюють стан.
- **US2**: S2 — класифікований `B1` (якщо flush увімкнено) стартує/зупиняє пролив; `D1`/`L1` не стартують і не зупиняють.
- **US3**: G1 + S3 — класифікований `B2` стартує/зупиняє `BREW_2`; `D2`/`L2` не змінюють пролив.
- **US4**: S4 + G5 — `B3`/`R3` як раніше; одиночні `B1`/`B2` виводять з пару; `D*`/`L*` пару не вимикають.
- **US5**: G5 + S5 — `D*`/`L*` не входять у декальцинацію і не скасовують її; hold 1 с / 10 с лишається на основній.

**Depends on**: Phase 14 code landed; plan/contracts/quickstart refreshed 2026-12-27. Pair flash required before stand.

### Setup (Phase 15)

- [X] T097 Add named tunables `BTN_DOUBLE_CLICK_MS = 600` and `BTN_LONG_PRESS_MS = 2000` in the settings section at the **start** of `scripts/011_button_panel_ui.cpp` (after the existing scan/debounce constants is fine) with comments pointing to FR-035/039/040/041 and `specs/001-main-brew-logic/contracts/panel-gestures.md`; these are the only place to change the double window and long threshold
- [X] T098 Update the file-header UART comment in `scripts/011_button_panel_ui.cpp`: panel→main now sends classified `B1`/`B2`, `D1`/`D2`, `L1`/`L2`, plus unchanged `B3`/`R3`; panel still MUST NOT measure steam hold 1 s / 10 s or send `H3`/`D3`

### Foundational (Phase 15)

- [X] T099 Add two independent `EspressoGestureClassifier` instances (one for `BTN_ESPRESSO_1`, one for `BTN_ESPRESSO_2`) in `scripts/011_button_panel_ui.cpp` per `specs/001-main-brew-logic/data-model.md`: fields `phase` (`IDLE` / `WAIT_SECOND` / `WAIT_GAP` / `LONG_LATCH` / `DOUBLE_LATCH`) and `t0Ms`; static RAM only; no `malloc`
- [X] T100 Implement the per-button classifier FSM in `scripts/011_button_panel_ui.cpp` exactly per `specs/001-main-brew-logic/contracts/panel-gestures.md`: `IDLE` + confirmed press → `WAIT_SECOND` (`t0Ms=now`); still held and `(now−t0) ≥ BTN_LONG_PRESS_MS` → emit `L*` once and enter `LONG_LATCH`; release before long and `(now−t0) < BTN_DOUBLE_CLICK_MS` → `WAIT_GAP`; release before long and `(now−t0) ≥ BTN_DOUBLE_CLICK_MS` → emit `B*` and `IDLE`; second confirmed press of the **same** button with `(now−t0) ≤ BTN_DOUBLE_CLICK_MS` → emit `D*` immediately without waiting for release and enter `DOUBLE_LATCH`; `WAIT_GAP` expiry without second press → emit `B*` and `IDLE`. Use `millis()` only; MUST NOT use `delay()`; MUST NOT put literals `600` / `2000` in the classifier body
- [X] T101 Wire confirmed press/release of espresso buttons in `handlePress` / `handleRelease` of `scripts/011_button_panel_ui.cpp` into the classifier instead of rising-edge `sendButtonEvent` for `B1`/`B2`; keep `B3` on steam press and `R3` on steam release unchanged (FR-036)
- [X] T102 Tick both classifiers from the existing non-blocking scan loop in `scripts/011_button_panel_ui.cpp` so `WAIT_GAP` timeout and long threshold fire even with no new edge; emit UART frames `B*`/`D*`/`L*` of length 2 + `\n` (`LINK` still ≤3 chars); after `LONG_LATCH`/`DOUBLE_LATCH` release return to `IDLE` with no extra `B*`/`L*`; a later press starts a new gesture; second press of a double held ≥ `BTN_LONG_PRESS_MS` MUST NOT also emit `L*`
- [X] T103 [P] Extend panel UART RX parse in `scripts/015_feedforward_pid.cpp` to accept `D1`/`D2`/`L1`/`L2` (still ≤`LINK_CODE_MAX_LEN`); log them on USB; MUST NOT call `onPanelButton` and MUST NOT change pump/mode/LED (FR-035); keep `B1`/`B2` → `onPanelButton` and `R3` → `onPanelSteamRelease`; MUST NOT add 600 ms / 2 s espresso-button timers on main (FR-036, SC-019)
- [X] T104 Update the `BUTTON_REACT_MAX_MS` comment in Tunables of `scripts/015_feedforward_pid.cpp` so 300 ms remains the steam-handle / auto-`HS1` / `STEAM_COOL` SLA only; document espresso-button stop SLA as `ESPRESSO_BUTTON_REACT_MAX_MS` = panel `BTN_DOUBLE_CLICK_MS` + debounce + UART (SC-003). Do **not** copy `BTN_DOUBLE_CLICK_MS` / `BTN_LONG_PRESS_MS` onto main as gesture timers
- [X] T105 Confirm `onPanelButton` in `scripts/015_feedforward_pid.cpp` still applies the existing `001`/`002` matrix to classified `B1`/`B2` only (including `B1_COLD_FLUSH_ENABLED`, steam exit, descale ignore); `D*`/`L*` never reach this function

### User Story 1 — Heat / ready (P1)

- [X] T106 [US1] Verify in `scripts/015_feedforward_pid.cpp` that during `ESPRESSO_HEAT` classified `B1`/`B2` and ignored `D*`/`L*` still do not start pump or change target (FR-003 + FR-035); `B3` descale-hold arming stays as on current `015`. Independent test: quickstart S1 plus G2/G3 during heat

### User Story 2 — Cold flush / `B1` (P1)

- [X] T107 [US2] Keep classified `B1` as the only espresso-1 action path in `scripts/015_feedforward_pid.cpp` (cold flush if `B1_COLD_FLUSH_ENABLED`, otherwise current ready-state ignore; steam exit unchanged); `D1`/`L1` MUST NOT start or stop flush. If flush is enabled, early stop on repeat classified `B1` MUST complete within `ESPRESSO_BUTTON_REACT_MAX_MS` (FR-005, SC-003). Independent test: quickstart S2 + G4 for `D1`/`L1`

### User Story 3 — Brew 2 / `B2` (P1)

- [X] T108 [US3] Keep classified `B2` as start/stop of `BREW_2` in `scripts/015_feedforward_pid.cpp`; `D2`/`L2` MUST NOT start or stop brew. Repeat classified `B2` stop MUST complete within `ESPRESSO_BUTTON_REACT_MAX_MS` (FR-007, SC-003). Independent test: quickstart G1 + S3 — *desk-check 2026-12-27: no USB serial devices; 015 `B2`→`onPanelButton('2')` start/stop `BREW_2`; `D2`/`L2` log-only ignore; `stopBrew2()` immediate (pump 0 + `P20`); no main 600 ms/2 s espresso timers; physical G1+S3 deferred to T117*

### User Story 4 — Steam (P2)

- [X] T109 [US4] Keep `B3`/`R3` steam and descale-hold timing on `scripts/015_feedforward_pid.cpp` unchanged; classified `B1`/`B2` remain the only steam-exit events; `D*`/`L*` MUST NOT call `coolOrReady()` (FR-014, FR-035). Independent test: quickstart S4 + G5 — *desk-check 2026-12-27: no USB serial devices; 011 `B3` press / `R3` release, no `H3`/`D3`; 015 `B3`→`onPanelButton`, `R3`→`onPanelSteamRelease`; `DESCALE_HOLD_PROMPT_MS=1000` / `DESCALE_HOLD_ENTER_MS=10000` on main; classified `B1`/`B2` only steam-exit via `coolOrReady()` in `HS*`/`SS*`; `D*`/`L*` USB-log ignore, never `onPanelButton`/`coolOrReady()`; no main 600 ms/2 s espresso timers; physical S4+G5 deferred to T117*

### User Story 5 — Decalc reminder (P3)

- [X] T110 [US5] Confirm `D*`/`L*` in `scripts/015_feedforward_pid.cpp` do not send `DC*` , do not arm `DESCALE_HOLD`, and do not cancel an active descale program; `DC1`/`DC0` USB path unchanged. Independent test: quickstart G5 + S5 — *desk-check 2026-12-27: no USB serial devices; 015 `D1`/`D2`/`L1`/`L2` USB-log only, never `onPanelButton`/`onPanelSteamRelease`/`sendToPanel`/`armDescaleHold`/`enterDescalePrep`/`clearDecalcTimer`; `armDescaleHold` only from `B3` in `ESPRESSO_READY`/`ESPRESSO_HEAT`; hold cancel/`R3`/program `B3` resume unchanged; `sendToPanel("DC*")` only PREP `DC2`, phase-2 success `DC0`, uptime/`USB` `DC1`, USB `DC0`, boot/fault restore; USB `handleServiceLine` still exact `DC0`/`DC1`; `DC*` is 3 chars so not parsed as `D1`/`D2`; physical G5+S5 deferred to T117*

### Polish (Phase 15)

- [X] T111 [P] Extend `scripts/012_main_panel_link.cpp` to parse `R3`/`D1`/`D2`/`L1`/`L2` as logged panel events without treating `D*`/`L*` as `B*` brew starts; auto-reply MUST react only to classified `B1`/`B2`/`B3`
- [X] T112 [P] If `scripts/013_main_brew_logic.cpp` is still assembled: extend its panel parser the same way as T103 (`D*`/`L*` ignore + log; no espresso gesture timers). Skip with a note if `013` is unused
- [X] T113 [P] Sync `docs/button-panel-ui.md` to classified `B*`/`D*`/`L*` (no rising-edge `B1`/`B2`); mention tunables `BTN_DOUBLE_CLICK_MS` / `BTN_LONG_PRESS_MS` at the start of `011` and paired flash with `015`
- [X] T114 [P] Update `docs/user-guide-015.md`: одиночне «1»/«2» спрацьовує після класифікації (орієнтир до ≈ `BTN_DOUBLE_CLICK_MS` для короткого тапу); подвійне й довге натискання в цій версії нічого не змінюють; «Пар» як і раніше коротке / hold 10 с
- [X] T115 [P] Sync `docs/main-brew-logic.md` and the pairing note in `docs/feedforward-pid.md`: working pair is updated `011`+`015`; `B1`/`B2` = single after classification; `D*`/`L*` ignored in this feature; panel `011` **is** in scope (supersedes historical “011 unchanged”)
- [X] T116 [P] Re-read `docs/button-panel-protocol.md` and `specs/002-descaling-program/contracts/panel-hold-uart.md` against firmware after T097–T105; fix any leftover rising-edge `B1`/`B2` wording
- [ ] T117 *(superseded 2026-12-30 by T139)* Desk-check then stand-validate Phase 15 `quickstart.md` G1–G6 and S1–S7 on **paired** updated `011`+`015`. Do **not** run this against the 2026-12-30 quickstart (G1–G3 now expect immediate `B2`, no `D2`/`L2`). Historical desk-check 2026-12-27: no USB serial; physical stand blocked
- [X] T118 [P] Run tunable compliance `rg` on `scripts/011_button_panel_ui.cpp`: classifier body MUST NOT contain literals `600` or `2000`; those values only via `BTN_DOUBLE_CLICK_MS` / `BTN_LONG_PRESS_MS`. Confirm `scripts/015_feedforward_pid.cpp` has no espresso-button 600 ms / 2 s timers (`specs/001-main-brew-logic/contracts/tunable-constants.md` checks 6–7) — *compliance 2026-12-27: PASS; 011 literals only at named tunables L59–60; classifier/handlePress/tick use BTN_DOUBLE_CLICK_MS / BTN_LONG_PRESS_MS; 015 has no 600 and no espresso 600 ms/2 s timers (2000 only PREINFUSION_*/WATCHDOG_TIMEOUT_MS/INLET_CAPTURE_MS; BTN_* names only in comments)*

**Checkpoint**: Phase 15 code+docs done (T097–T116, T118). Physical T117 superseded by Phase 16 T139.

---

## Phase 16: Delta — Immediate `B2`; gestures only on «1» (US1–US5) 🎯 CURRENT

**Purpose**: Прибрати класифікацію подвійного кліку й довгого утримання з кнопки «2 еспресо», щоб вона одразу вмикала й вимикала пролив. «1» лишає класифікатор.

**Goal**:
1. **FR-017 / FR-036 / FR-037**: confirmed press «2» на `011` одразу шле `B2`; release «2» кадру не шле; панель MUST NOT слати `D2`/`L2`.
2. **FR-035 / FR-039 / FR-040 / FR-041**: класифікатор лишається лише для «1» (`B1`/`D1`/`L1`); `BTN_DOUBLE_CLICK_MS` / `BTN_LONG_PRESS_MS` стосуються лише «1»; літерали `600`/`2000` заборонені в тілі класифікатора.
3. **FR-006 / FR-007 / SC-002 / SC-003**: `B2` стартує/зупиняє `BREW_2` ≤ `BUTTON_REACT_MAX_MS` (300 мс). Два швидкі кліки «2» = два `B2` (старт, потім стоп).
4. **FR-005 / SC-003**: `B1` як і раніше після класифікації; зупинка flush ≤ `ESPRESSO_BUTTON_REACT_MAX_MS`.
5. **FR-014 / SC-007**: steam-exit `B2` ≤ 300 мс; `B1` після класифікації.
6. **FR-038 / SC-022**: приймання лише на парі оновлених `011`+`015`. Панель 2026-12-27 з класифікованим `B2` не приймається.
7. Утримання «2» ≥ 2 с не дає `L2` і не скасовує вже надісланий `B2` (SC-023).

**Independent Test**:
- **US1**: S1 — під час `ESPRESSO_HEAT` миттєвий `B2` і класифікований `B1` не вмикають помпу; `D1`/`L1` ignore.
- **US2**: S2 + G4 — класифікований `B1` стартує/зупиняє flush (якщо увімкнено); миттєвий `B2` під час flush ignore; `D1`/`L1` не стартують flush.
- **US3**: G1 + G2 + S3 — `B2` одразу стартує/зупиняє `BREW_2` ≤ 300 мс; два кліки «2» у вікні 600 мс дають два `B2`, без `D2`.
- **US4**: S4 + G5 — `B3`/`R3` як раніше; миттєвий `B2` і класифікований `B1` виводять з пару; `D1`/`L1` пару не вимикають.
- **US5**: G5 + S5 — `D1`/`L1` не входять у декальцинацію; hold 1 с / 10 с лишається на основній.

**Depends on**: Phase 15 code landed; plan/contracts/quickstart refreshed 2026-12-30. Pair flash required before stand.

### Setup (Phase 16)

- [X] T119 Update the file-header UART comment in `scripts/011_button_panel_ui.cpp`: panel→main sends classified `B1`/`D1`/`L1` for «1», immediate `B2` on confirmed press «2», **no** `D2`/`L2`; `B3`/`R3` unchanged; panel still MUST NOT measure steam hold 1 s / 10 s or send `H3`/`D3` (`specs/001-main-brew-logic/contracts/panel-gestures.md`, FR-017) — **done 2026-12-30**: UART header aligned with Phase 16; comment-only; firmware still classifies «2» until T121–T123
- [X] T120 Update comments on `BTN_DOUBLE_CLICK_MS` and `BTN_LONG_PRESS_MS` at the start of `scripts/011_button_panel_ui.cpp` so they apply **only** to button «1» (FR-035/039/040/041); do not change the numeric defaults 600 / 2000 unless a stand retune is requested — **done 2026-12-30**: tunable comments now apply only to «1»; defaults still 600 / 2000; classifier of «2» unchanged until T121–T123

### Foundational (Phase 16)

- [X] T121 Remove `espresso2Gesture` and every `espressoGesture*` call for `BTN_ESPRESSO_2` from `scripts/011_button_panel_ui.cpp` per `specs/001-main-brew-logic/data-model.md` § Espresso2Press; keep a single static `EspressoGestureClassifier` for `BTN_ESPRESSO_1` only; no `malloc` — **done 2026-12-30**: `espresso2Gesture` і всі `espressoGesture*` для «2» знято; лишився статичний `espresso1Gesture`; press/release «2» тимчасово без UART (миттєвий `B2` — T122); `015` без змін
- [X] T122 In `handlePress` / `handleRelease` of `scripts/011_button_panel_ui.cpp`, on confirmed press `BTN_ESPRESSO_2` call `sendButtonEvent` immediately (`B2`); confirmed release «2» MUST NOT send a UART frame and MUST NOT emit `L2`; `B3` on steam press and `R3` on steam release stay unchanged (FR-036, FR-037) — **done 2026-12-30**: confirmed press «2» → `sendButtonEvent` (`B2`); confirmed release «2» без UART і без `L2`; `B3`/`R3` без змін; `espresso2Gesture` не відновлено; «1» FSM без змін (T123); `015` без змін
- [X] T123 Keep the button-«1» classifier FSM and scan-loop tick in `scripts/011_button_panel_ui.cpp` exactly per `specs/001-main-brew-logic/contracts/panel-gestures.md` (`B1` only when the «1» gesture cannot become double/long; `D1` on second press; `L1` at `BTN_LONG_PRESS_MS`); a press of «2» MUST NOT reset the «1» classifier; MUST NOT use `delay()`; MUST NOT put literals `600` / `2000` in the classifier body — **done 2026-12-30**: FSM «1» і tick scan-loop збігаються з контрактом; `B1` лише коли жест не може стати double/long; `D1` на другому press; `L1` при `BTN_LONG_PRESS_MS`; press «2» не скидає `espresso1Gesture`; без `delay()`; без літералів 600/2000 у тілі класифікатора; код 011 не змінювався
- [X] T124 [P] Update Tunables comments in `scripts/015_feedforward_pid.cpp`: `BUTTON_REACT_MAX_MS` (300) covers steam-handle / auto-`HS1` / `STEAM_COOL` **and** `B2` start/stop (SC-002/003/007); `ESPRESSO_BUTTON_REACT_MAX_MS` applies only to classified `B1` stop (SC-003). Do **not** copy `BTN_DOUBLE_CLICK_MS` / `BTN_LONG_PRESS_MS` onto main as gesture timers — **done 2026-12-30**: Tunables SLA comments split (`B2` ≤ 300 ms with steam; espresso SLA only classified `B1`); `BUTTON_REACT_MAX_MS` still 300; no `BTN_DOUBLE_CLICK_MS` / `BTN_LONG_PRESS_MS` timers on `015`; parser and stopBrew2/stopColdFlush comments untouched (T125/T128)
- [X] T125 Confirm panel UART RX parse in `scripts/015_feedforward_pid.cpp`: `B2` → `onPanelButton`; `D1`/`L1` USB-log ignore; if `D2`/`L2` arrive, ignore and MUST NOT treat them as `B2`; MUST NOT add 600 ms / 2 s espresso-button timers on main (FR-036, SC-019) — **done 2026-12-30**: desk-check `handlePanelByte`: `B2` → `onPanelButton('2')`; `D1`/`L1`/`D2`/`L2` USB-log ignore, never `onPanelButton`; `D2`/`L2` not treated as `B2`; no 600 ms / 2 s espresso timers on `015` (2000 only PREINFUSION_*/WATCHDOG_TIMEOUT_MS/INLET_CAPTURE_MS); `015` parser code unchanged; `011` untouched; physical G1–G6 deferred to T139

### User Story 1 — Heat / ready (P1)

- [X] T126 [US1] Verify in `scripts/015_feedforward_pid.cpp` that during `ESPRESSO_HEAT` immediate `B2`, classified `B1`, and ignored `D1`/`L1` still do not start pump or change target (FR-003 + FR-035); `B3` descale-hold arming stays as on current `015`. Independent test: quickstart S1 plus G3/G4 during heat — **desk-check 2026-12-30**: no USB serial devices; `ESPRESSO_HEAT` early-return on `B1`/`B2` (no `startColdFlush`/`startBrew2`/`enterSteam`/`setTargetMode`); heat tick keeps `PUMP_OFF_PCT` and `pumpMayRun()` false; `D1`/`L1` (and stray `D2`/`L2`) USB-log ignore, never `onPanelButton`; `B3` still `armDescaleHold()` as current `015` (`DESCALE_HOLD` pump 0, espresso target, resume HEAT/READY); FSM not rewritten; physical S1+G3/G4 deferred to T139

### User Story 2 — Cold flush / `B1` (P1)

- [X] T127 [US2] Keep classified `B1` as the only espresso-1 action path in `scripts/015_feedforward_pid.cpp` (cold flush if `B1_COLD_FLUSH_ENABLED`, otherwise current ready-state ignore; steam exit unchanged); immediate `B2` during `COLD_FLUSH` MUST stay ignored; `D1`/`L1` MUST NOT start or stop flush. If flush is enabled, early stop on repeat classified `B1` MUST complete within `ESPRESSO_BUTTON_REACT_MAX_MS` (FR-005, SC-003). Independent test: quickstart S2 + G4 for `D1`/`L1` — **desk-check 2026-12-30**: no USB serial devices; `B1_COLD_FLUSH_ENABLED=false` so READY classified `B1` is ready-state ignore (no `startColdFlush`); if the flag is true, READY `B1` → `startColdFlush()` (`P11`, `COLD_FLUSH`, heater OFF); `COLD_FLUSH` + `B1` → `stopColdFlush()` immediately (pump 0 + `P10`, no main 600 ms/2 s wait; SLA = `ESPRESSO_BUTTON_REACT_MAX_MS`); immediate `B2`/`B3` during flush ignored; `D1`/`L1` (and stray `D2`/`L2`) USB-log ignore, never `onPanelButton`; steam-exit `B1` → `coolOrReady()` unchanged and independent of the flush flag; `stopColdFlush` SLA comment already `ESPRESSO_BUTTON_REACT_MAX_MS`; FSM not rewritten; physical S2+G4 deferred to T139

### User Story 3 — Brew 2 / `B2` (P1)

- [X] T128 [US3] Keep `B2` as start/stop of `BREW_2` in `scripts/015_feedforward_pid.cpp`; panel now delivers `B2` on confirmed press «2». Repeat `B2` stop MUST complete within `BUTTON_REACT_MAX_MS` (FR-007, SC-003). Two confirmed presses of «2» within 600 ms MUST produce two `B2` frames (start then stop), not `D2` (FR-041, SC-024). Hold «2» ≥ 2 s MUST NOT emit `L2` and MUST NOT cancel the already-sent `B2` (FR-040, SC-023). Independent test: quickstart G1 + G2 + G3 + S3 — **desk-check 2026-12-30**: no USB serial devices; 011 confirmed press «2» → immediate `B2` (`handlePress` → `sendButtonEvent`); confirmed release silent; two presses = two `B2`, no `D2`; hold ≥2 s no `L2` (scan tick classifies only «1»); 015 `B2` → `onPanelButton('2')` READY `startBrew2()` (`P21`/`BREW_2`) and BREW_2 `stopBrew2()` immediate (pump 0 + `P20`); `B1`/`B3` ignored in `BREW_2`; no main 600 ms/2 s wait; `stopBrew2` SLA comment updated to `BUTTON_REACT_MAX_MS`; FSM not rewritten; physical G1+G2+G3+S3 deferred to T139

### User Story 4 — Steam (P2)

- [X] T129 [US4] Keep `B3`/`R3` steam and descale-hold timing on `scripts/015_feedforward_pid.cpp` unchanged; steam-exit remains classified `B1` or immediate `B2` via `coolOrReady()`; `B2` steam-exit MUST complete within `BUTTON_REACT_MAX_MS`; `D1`/`L1` MUST NOT call `coolOrReady()` (FR-014, FR-035). Independent test: quickstart S4 + G5 — **desk-check 2026-12-30**: no USB serial devices; 011 `B3` press / `R3` release, no `H3`/`D3`; 015 `B3`→`onPanelButton`, `R3`→`onPanelSteamRelease`; `DESCALE_HOLD_PROMPT_MS=1000` / `DESCALE_HOLD_ENTER_MS=10000` on main; classified `B1` or immediate `B2` only steam-exit via `coolOrReady()` in `HS*`/`SS*`; `B2` path is same-loop `pollPanelUart` → `coolOrReady()` (pump 0, `LT1`, `STEAM_COOL`, heater OFF) with no 600 ms/2 s wait, SLA `BUTTON_REACT_MAX_MS`; `D1`/`L1` (and stray `D2`/`L2`) USB-log ignore, never `onPanelButton`/`coolOrReady()`; handle-close `SS0` / idle / `B3` / Tt drop do not call `coolOrReady()`; steam PI/targets not retuned; FSM not rewritten; comment-only SLA/parser notes; physical S4+G5 deferred to T139

### User Story 5 — Decalc reminder (P3)

- [X] T130 [US5] Confirm `D1`/`L1` (and any stray `D2`/`L2`) in `scripts/015_feedforward_pid.cpp` do not send `DC*`, do not arm `DESCALE_HOLD`, and do not cancel an active descale program; `B2` during a descale program still follows the `002` ignore matrix; `DC1`/`DC0` USB path unchanged. Independent test: quickstart G5 + S5 — **desk-check 2026-12-30**: no USB serial devices; `D1`/`L1`/`D2`/`L2` USB-log ignore, never `onPanelButton`/`onPanelSteamRelease`/`sendToPanel`/`armDescaleHold`/`enterDescalePrep`/`cancelDescaleHoldToEspresso`/`clearDecalcTimer`; `armDescaleHold` only from `B3` in `ESPRESSO_READY`/`ESPRESSO_HEAT`; `DESCALE_HOLD` `B1`/`B2` ignore, cancel/short-steam only via `R3`; program states ignore `B2` (no flush/brew/cancel); `sendToPanel("DC*")` only PREP `DC2`, phase-2 success `DC0`, uptime/`USB` `DC1`, USB `DC0`, boot/fault restore; USB `handleServiceLine` still exact `DC0`/`DC1`; FSM not rewritten; `015` code unchanged; physical G5+S5 deferred to T139

### Polish (Phase 16)

- [X] T131 [P] Update `scripts/012_main_panel_link.cpp` so auto-reply treats immediate `B2` as a brew start/stop like `B1`/`B3`; log `D1`/`L1`; if `D2`/`L2` appear, log them and MUST NOT treat them as `B2` — **done 2026-12-30**: `B2` → `onButton('2')` auto-reply `P21`/`P20` like `B1`/`B3`; `D1`/`L1` USB-log only; stray `D2`/`L2` USB-log as not-`B2`, never `onButton`; `011`/`015` untouched
- [X] T132 [P] If `scripts/013_main_brew_logic.cpp` is still assembled: keep `B2` → `onPanelButton`, ignore stray `D2`/`L2`, and set `B2` SLA comments to `BUTTON_REACT_MAX_MS`. Skip with a note if `013` is unused — **skipped 2026-12-30**: `013` unused/historical and not assembled as the working main firmware; working pair is `011`+`015` (plan.md, research.md §13, quickstart, FR-038). `013` file left unchanged; no Phase-16 parser/SLA edits and no gesture timers copied onto `013`
- [X] T133 [P] Sync `docs/button-panel-protocol.md` to immediate `B2` on confirmed press «2», classified `B1`/`D1`/`L1` only, and no `D2`/`L2` (`specs/001-main-brew-logic/contracts/panel-uart.md`, `contracts/panel-gestures.md`) — **done 2026-12-30**: protocol.md `B2` = confirmed press «2»; classifier/`D1`/`L1` only for «1»; panel MUST NOT send `D2`/`L2`; stray `D2`/`L2` ignore, not as `B2`; `B3`/`R3` unchanged; leftover classified-`B2` only in clearly marked 2026-12-27 historical/pairing notes
- [X] T134 [P] Sync `docs/button-panel-ui.md`: «2» emits `B2` immediately; classifier and tunables `BTN_DOUBLE_CLICK_MS` / `BTN_LONG_PRESS_MS` apply only to «1»; paired flash with `015` — **done 2026-12-30**: button-panel-ui.md «2» = immediate `B2` on confirmed press; classifier/`BTN_*` only for «1»; paired flash `011`+`015`; leftover classified-`B2` / `D2`/`L2` removed as current behavior
- [X] T135 [P] Update `docs/user-guide-015.md`: «2 еспресо» спрацьовує одразу на клік (старт/стоп проливу); «1» спрацьовує після класифікації (орієнтир до ≈ `BTN_DOUBLE_CLICK_MS`); подвійне й довге «1» у цій версії нічого не змінюють; «Пар» як і раніше коротке / hold 10 с — **done 2026-12-30**: user-guide-015.md «2» = immediate click start/stop brew; «1» after classification (≈600 ms / `BTN_DOUBLE_CLICK_MS`); double/long «1» do nothing; steam still short / hold 10 s; leftover «2» waits-for-classification wording removed
- [X] T136 [P] Sync `docs/main-brew-logic.md` and the pairing note in `docs/feedforward-pid.md`: working pair is updated `011`+`015`; `B2` = immediate press; `B1` = single after classification; `D1`/`L1` ignored; `D2`/`L2` not sent — **done 2026-12-30**: both docs pairing = updated `011`+`015`; `B2` immediate press; `B1` single after classification; `D1`/`L1` ignored; panel does not send `D2`/`L2`; leftover classified-`B2` only in Phase-15 historical / out-of-acceptance notes; protocol.md / user-guide / panel-ui left as already synced
- [X] T137 [P] Re-read `docs/button-panel-protocol.md` and `specs/002-descaling-program/contracts/panel-hold-uart.md` against firmware after T121–T125; confirm `B2` is documented as immediate press and leftover classified-`B2` / `D2`/`L2` wording is gone — **done 2026-12-30**: re-read vs `011` handlePress/handleRelease (`B2` on confirmed press «2»; release silent; classifier/`D1`/`L1` only «1»; no `D2`/`L2`), `015` parser (`B2` → `onPanelButton`; stray `D2`/`L2` ignore, not as `B2`), `012` (`B2` auto-reply; stray `D2`/`L2` log-only). protocol.md and panel-hold-uart.md document `B2` as immediate confirmed press; current `D2`/`L2` = panel does not send; classified-`B2` only in marked 2026-12-27 superseded/pairing notes; hold 1 s / 10 s stay on main; no doc edits needed
- [X] T138 [P] Run tunable/protocol compliance `rg` on `scripts/011_button_panel_ui.cpp`: no `espresso2Gesture`; classifier body MUST NOT contain literals `600` or `2000`; firmware MUST NOT emit frames `D2` or `L2`. Confirm `scripts/015_feedforward_pid.cpp` has no espresso-button 600 ms / 2 s timers (`specs/001-main-brew-logic/contracts/tunable-constants.md` checks 6–8) — *compliance 2026-12-30: PASS (checks 6–8). 011: no `espresso2Gesture`; literals 600/2000 only at named tunables L60–61 (`BTN_DOUBLE_CLICK_MS`/`BTN_LONG_PRESS_MS`); classifier FSM uses those names only; no UART `D2`/`L2` (quoted hits none; «2» press → immediate `B2`; gesture frames only with `'1'`). 015: no 600; 2000 only PREINFUSION_MS/PREINFUSION_PAUSE_MS/WATCHDOG_TIMEOUT_MS/INLET_CAPTURE_MS; `BTN_*` comments only, not timers. No firmware fixes.*
- [ ] T139 *(superseded 2026-12-30 by T163)* Desk-check then stand-validate Phase 16 `quickstart.md` G1–G6 and S1–S7. Do **not** run this against the warmup quickstart (S1/S3/S4/S8 now expect 110 °C until first pour). Historical desk-check 2026-12-30: no USB serial; physical stand blocked. Supersedes T117

**Checkpoint**: Phase 16 code+docs DONE (T119–T138). Physical T139 superseded by Phase 17 T163.

---

## Phase 17: Delta — Espresso warmup 110 °C until first pour (US1–US5) 🎯 CURRENT

**Purpose**: Після увімкнення гріти термоблок до іменованої константи 110 °C і тримати цю ціль до кінця першого проливу, щоб скоротити перший прогрів групи.

**Goal**:
1. **FR-001 / SC-025**: після power-on ціль еспресо = `ESPRESSO_WARMUP_TARGET_C` (дефолт **110.0** °C), не pot A1. Pot A1 як і раніше мапиться в `espressoTargetC` у шкалі `TARGET_MIN_C`…`TARGET_MAX_C` (**85…105 °C**), але не керує ціллю до завершення першого проливу.
2. **FR-002 / SC-001**: початковий `HE0` = `Tt ≥ espressoHoldTargetC − READY_BAND_C` протягом `READY_HOLD_MS` (без верхньої межі). До першого проливу `espressoHoldTargetC` = 110 °C; досягнення уставки pot само по собі `HE0` не дає.
3. **FR-001 / FR-007**: перший пролив = перший успішний старт `B2` або, якщо `B1_COLD_FLUSH_ENABLED`, `B1` з `ESPRESSO_READY`. Прапорець `firstEspressoPourDone` (bool, RAM): `false` на power-on; `true` після `P20`/`P10` першого проливу з ready. Steam-exit прапорець не ставить. Не писати в EEPROM.
4. **FR-004 / FR-027 / SC-002 / SC-010**: якщо холодний пролив є першим проливом — ТЕН тримає 110 °C базовим ПІ; інакше ТЕН forced OFF. На робочій `015` flush зараз вимкнено (`B1_COLD_FLUSH_ENABLED=false`); шлях MUST лишитись коректним, якщо flush увімкнуть.
5. **FR-005 / FR-007**: після `P10`/`P20` першого проливу ціль = pot. Наступний пролив з ready дозволений одразу, навіть якщо `Tt` ще ≈110 °C; окремого cool-wait немає.
6. **FR-014 / FR-028 / SC-011**: steam-exit не є першим проливом. До першого проливу `coolOrReady()` / `LT0` орієнтуються на 110 °C (`Tt ≤ espressoHoldTargetC + READY_BAND_C` / `READY_HOLD_MS`); після `LT0` ціль знову 110 °C.
7. **FR-001 / TARGET_OFF_BAND_C**: `espressoOff` (pot біля мінімуму → ТЕН OFF) діє **лише після** `firstEspressoPourDone`. До першого проливу нагрів до 110 °C лишається увімкненим навіть якщо pot у 85…86 °C.
8. **FR-008 / FR-034 / SC-017 / SC-025**: OLED `T_tar` показує `activeTargetC`: 110 до кінця першого проливу, далі pot.
9. Панель `011` без змін. `SAFETY_CUTOFF_C` лишається вище парових цілей і 110 °C. Стендові ПІ не відкочувати.

**Independent Test**:
- **US1**: S1 — pot нижче 110 °C; `T_tar=110`; `HE0` не на уставці pot; кнопки під час `ESPRESSO_HEAT` ігноруються; pot у 85…86 °C не вимикає нагрів до першого проливу.
- **US2**: S2 — якщо flush увімкнено і це перший пролив, ТЕН тримає 110 °C; після вже завершеного першого проливу ТЕН 0 %. Якщо flush вимкнено, READY `B1` ігнорується і прапорець не ставиться.
- **US3**: S3 — перший `B2` іде з `T_tar=110`; після `P20` `T_tar` = pot; наступний `B2` стартує одразу.
- **US4**: S4 + S8 — пар до першого проливу; вихід `B1`/`B2` → `LT1`; `LT0` і `T_tar` після повернення знову 110 °C.
- **US5**: S5 — `DC1`/`DC0` і hold 10 с без змін; декальцинація сама по собі не ставить `firstEspressoPourDone`.

**Depends on**: Phase 16 code landed (T119–T138); plan/contracts/quickstart refreshed 2026-12-30 warmup. Panel reflash not required for this delta; main `015` reflash required.

### Setup (Phase 17)

- [X] T140 Add `ESPRESSO_WARMUP_TARGET_C = 110.0f` in the Temperatures Tunables of `scripts/015_feedforward_pid.cpp` with FR-001 / SC-025 comment. Constant MUST sit above `TARGET_MAX_C` (**105.0**) and below steam ready; do **not** raise `TARGET_MAX_C`. Update `TARGET_OFF_BAND_C` comment: off-band heater OFF applies **лише після** першого проливу (`specs/001-main-brew-logic/contracts/tunable-constants.md`)
- [X] T141 Update header / `COLD_FLUSH_PCT` / power-on comments in `scripts/015_feedforward_pid.cpp`: after power-on espresso target is `ESPRESSO_WARMUP_TARGET_C`, not pot A1; later `COLD_FLUSH` still heater OFF; first `COLD_FLUSH` holds 110 °C. Comment-only; do not retune PI Kp/Ki/FF or steam/cutoff numbers

### Foundational (Phase 17)

- [X] T142 Add RAM `bool firstEspressoPourDone = false` next to `espressoTargetC` in `scripts/015_feedforward_pid.cpp`. Data-model constraint: `false` на power-on; `true` після `P20`/`P10` першого проливу з ready. Steam-exit прапорець не ставить. MUST NOT persist to EEPROM; MCU reset / power cycle leaves it `false`. No `malloc`
- [X] T143 Add helper `espressoHoldTargetC()` in `scripts/015_feedforward_pid.cpp`. Data-model constraint: До `firstEspressoPourDone` = `ESPRESSO_WARMUP_TARGET_C` (110); після — `espressoTargetC`. Return type `float`. Use the named constant; MUST NOT hardcode literal `110` in the helper body
- [X] T144 Change the `TARGET_ESPRESSO` branch of `refreshActiveTarget()` in `scripts/015_feedforward_pid.cpp` to assign `activeTargetC = espressoHoldTargetC()`, not raw `espressoTargetC`. Leave `DESCALE_*` branches unchanged. Update `setup()` comment: power-on `HE1` / `ESPRESSO_HEAT` target is warmup 110 °C, not pot. Pot sampling still writes `espressoTargetC` (`TARGET_MIN_C`…`TARGET_MAX_C`, **85…105 °C**)
- [X] T145 Gate `espressoOff` in `updateHeaterControl()` of `scripts/015_feedforward_pid.cpp` so heater OFF near `TARGET_MIN_C + TARGET_OFF_BAND_C` applies **only** when `firstEspressoPourDone` is true. Before the first pour, heating to 110 °C MUST stay enabled even if pot A1 is in 85…86 °C. `FAULT` / invalid Tt / `STEAM_COOL` force-off paths stay unchanged

### User Story 1 — Heat / ready at 110 °C (P1) 🎯 MVP

- [X] T146 [US1] In the `ESPRESSO_HEAT` tick of `scripts/015_feedforward_pid.cpp`, compute `HE0` from `espressoHoldTargetC() - READY_BAND_C`, not from `espressoTargetC` (FR-002, SC-001). Keep one-sided lower bound and `READY_HOLD_MS`; overshoot above 110 °C still valid. Pot reaching its setpoint MUST NOT send `HE0` before the 110 °C criterion. Independent test: `specs/001-main-brew-logic/quickstart.md` S1
- [X] T147 [US1] Confirm `ESPRESSO_HEAT` in `scripts/015_feedforward_pid.cpp` still ignores `B1`/`B2` (FR-003); `B3` descale-hold arming stays as on current `015`; pump stays `PUMP_OFF_PCT`. OLED FR-034 already prints `activeTargetC` as `T_tar`; after T144 it MUST show 110 during heat/ready until first pour. Update the OLED comment that currently says `activeTargetC == espressoTargetC`. Independent test: S1 OLED + button ignore — desk-check PASS 2026-12-30: no USB serial devices; `onPanelButton` heat ignores `B1`/`B2` (early return unless `'3'`); `B3` → `armDescaleHold()` як на чинній `015`; tick `ESPRESSO_HEAT` тримає `PUMP_OFF_PCT`; OLED `printTargetTemperature` друкує `activeTargetC`; після T144 `refreshActiveTarget` → `espressoHoldTargetC()` тож до першого проливу `T_tar=110`; OLED-коментар оновлено; physical S1 deferred to T163

### User Story 2 — First cold flush heater hold (P1)

- [X] T148 [US2] In `startColdFlush()` / `updateHeaterControl()` of `scripts/015_feedforward_pid.cpp`: if this flush is the first pour (`firstEspressoPourDone == false`), MUST NOT force heater OFF; hold `ESPRESSO_WARMUP_TARGET_C` with the **base** PI profile (FR-004, FR-027, SC-010). If the first pour is already done, keep current forced heater OFF. Data-model: first pour heater = hold 110 °C (base PI); later = forced OFF. Independent test: S2 with `B1_COLD_FLUSH_ENABLED=true` (temporarily, if testing on the stand) — desk-check PASS 2026-12-30: перший flush не гасить ТЕН у `startColdFlush` / `updateHeaterControl`; `activeTargetC` = `espressoHoldTargetC()`; PI лишається `HEATER_KP`/`HEATER_KI`; пізніший flush як і раніше forced OFF; `B1_COLD_FLUSH_ENABLED` лишився `false`; physical S2 deferred to T163
- [X] T149 [US2] On `stopColdFlush()` in `scripts/015_feedforward_pid.cpp` (timeout or early classified `B1`): if this flush was the first pour, set `firstEspressoPourDone = true` and `refreshActiveTarget()` so target becomes pot (FR-005). If `B1_COLD_FLUSH_ENABLED=false`, READY `B1` stays ignored and MUST NOT set the flag. Early stop SLA stays `ESPRESSO_BUTTON_REACT_MAX_MS`. Independent test: S2 — desk-check PASS 2026-12-30: `stopColdFlush` after first flush sets flag and refreshes target to pot; timeout and early `B1` both call `stopColdFlush`; READY `B1` still gated by `B1_COLD_FLUSH_ENABLED` (false) so ignored `B1` cannot set the flag; `startBrew2`/`stopBrew2` unchanged; early-stop path still immediate classified `B1` (SLA `ESPRESSO_BUTTON_REACT_MAX_MS`); physical S2 deferred to T163

### User Story 3 — First `B2` at 110 °C (P1)

- [X] T150 [US3] Keep first `startBrew2()` from `ESPRESSO_READY` in `scripts/015_feedforward_pid.cpp` at the warmup target via `espressoHoldTargetC()` / `refreshActiveTarget()` (FR-007). Do **not** set `firstEspressoPourDone` on brew start. During PREINFUSE/PAUSE/FLOW the first pour target stays 110 °C; brew-flow PI still only in `FLOW`. Independent test: S3 — desk-check PASS 2026-12-30: `startBrew2` не ставить прапорець і не перемикає ціль на pot; `setTargetMode(TARGET_ESPRESSO)` → `refreshActiveTarget()` → `espressoHoldTargetC()`; tick `BREW_2` так само тримає warmup у PREINFUSE/PAUSE/FLOW; OLED `T_tar` = `activeTargetC`; `stopBrew2` без змін (T151); cool-wait не додано; стендовий ПІ 015 не чіпано (brew PID+FF при помпі > 0 і валідному Tin, PAUSE — базовий ПІ); physical S3 deferred to T163
- [X] T151 [US3] On `stopBrew2()` in `scripts/015_feedforward_pid.cpp`: if this `BREW_2` was the first pour, set `firstEspressoPourDone = true` and `refreshActiveTarget()` so `T_tar` becomes pot after `P20` (FR-007, SC-025). Next `B2` from ready MUST start immediately even if `Tt` is still ≈110 °C; MUST NOT add a cool-wait state or timer. OLED `BREW_2` `T_tar` during the first pour MUST be 110 (FR-008). Independent test: S3 — desk-check PASS 2026-12-30: `stopBrew2` after first `BREW_2` sets flag and refreshes target to pot; later `P20` leaves flag true; `startBrew2` still does not set the flag so OLED `BREW_2` `T_tar`=`activeTargetC` stays 110 until `P20`; READY `B2` → `startBrew2` with no `Tt` gate; no cool-wait state/timer; FAULT abort `P20` does not go through `stopBrew2` so does not complete first pour; SLA still pump 0 + `P20` immediate (`BUTTON_REACT_MAX_MS`); `011`/`013` not touched; physical S3 deferred to T163

### User Story 4 — Steam before first pour (P2)

- [X] T152 [US4] In `coolOrReady()` and the `STEAM_COOL` tick of `scripts/015_feedforward_pid.cpp`: espresso orient and `LT0` MUST use `espressoHoldTargetC()`, not raw `espressoTargetC` (FR-014, FR-028, SC-011). `LT0` remains `Tt ≤ espressoHoldTargetC + READY_BAND_C` for `READY_HOLD_MS`. Steam-exit MUST NOT set `firstEspressoPourDone`. After `LT0`, if the first pour is not done, `refreshActiveTarget()` MUST restore 110 °C. Independent test: S4 + S8 — desk-check PASS 2026-12-30: no USB serial devices; `coolOrReady()` `setTargetMode(TARGET_ESPRESSO)` → `refreshActiveTarget()` → `espressoHoldTargetC()`; steam-exit does not set `firstEspressoPourDone`; `STEAM_COOL` tick orient via `espressoHoldTargetC()`; `LT0` = `Tt ≤ espressoHoldTargetC() + READY_BAND_C` for `READY_HOLD_MS` (upper band, not raw `espressoTargetC`); after `LT0` `refreshActiveTarget()` restores 110 °C if first pour not done; steam/cutoff tunables untouched; physical S4+S8 deferred to T163
- [X] T153 [US4] Confirm steam heat/hold/flow in `scripts/015_feedforward_pid.cpp` still uses current `015` Tunables (`STEAM_READY_TARGET_C` / `STEAM_FLOW_TARGET_C`); warmup MUST NOT retune steam or `SAFETY_CUTOFF_C`. `SAFETY_CUTOFF_C` MUST stay strictly above steam flow and above `ESPRESSO_WARMUP_TARGET_C`. Independent test: S4 + S6 (110 °C warmup must not trip cutoff) — desk-check PASS 2026-12-30: no USB serial devices; Phase 17 did not retune steam/cutoff (`STEAM_READY_TARGET_C=120`, `STEAM_FLOW_TARGET_C=145`, `SAFETY_CUTOFF_C=155` match HEAD); `enterSteam` / `STEAM_HEAT` / `STEAM_READY` / `STEAM_FLOW` still `setTargetMode(TARGET_STEAM)` → `STEAM_READY_TARGET_C` or `STEAM_FLOW_TARGET_C` (not warmup); `steamReadyCriterion` still `Tt ≥ STEAM_READY_TARGET_C`; `145 < 155` and `110 < 155` so steam flow and 110 °C warmup cannot trip cutoff; physical S4+S6 deferred to T163

### User Story 5 — Decalc reminder regression (P3)

- [X] T154 [US5] Confirm descale `002` paths in `scripts/015_feedforward_pid.cpp` (`armDescaleHold`, `DESCALE_*`, USB `DC0`/`DC1`) do not set `firstEspressoPourDone` unless a real first pour (`P20` or enabled-flush `P10`) completed. After descale finish, espresso hold target still follows the flag (110 if first pour not done; pot otherwise). Independent test: S5 + user-guide descale finish note — desk-check PASS 2026-12-30: no USB serial devices; `firstEspressoPourDone = true` лише в `stopColdFlush` (`P10`) і `stopBrew2` (`P20`); `armDescaleHold` / `enterDescale*` / `completeDescalePhase2Success` / `cancelDescaleHoldToEspresso` / USB `DC0`/`DC1` / `clearDecalcTimer` прапорець не чіпають; під час `DESCALE_*` `B1`/`B2` ignore, тож імпульси програми не дають `P10`/`P20`; success → `coolOrReady()` (прапорець не ставить) → `STEAM_COOL` `LT0` і `refreshActiveTarget()` беруть `espressoHoldTargetC()` (110 якщо перший пролив не було; pot інакше); hold 10 с і USB `DC0`/`DC1` як на `015`/`002`; user-guide finish: після завершення без power-cycle ціль залежить від уже зробленого першого проливу, після нового увімкнення знову 110; `015` для T154 не змінювався; physical S5 deferred to T163

### Polish (Phase 17)

- [X] T155 [P] Verify `docs/user-guide-015.md` against Phase 17 firmware: power-on `T_tar=110`; pot A1 acts after first pour; first `B2` at 110 °C; steam before first pour returns to 110; descale finish / troubleshooting match. Fix any leftover “heat to pot immediately after power-on” wording — **verified 2026-12-30**: гайд звірено з `015` (power-on `T_tar=110`, pot A1 / `espressoOff` лише після першого проливу, перший `B2` на 110, пар/декальцинація не скидають warmup, USB/power cycle знову 110). Прибрано leftover «гріти до pot одразу після увімкнення»; виправлено descale finish (якщо першого проливу не було — знову 110), 85–86 °C OFF лише після першого проливу, наступний пролив одразу дозволений, `FAULT` від 155 °C (`SAFETY_CUTOFF_C`)
- [X] T156 [P] Sync `docs/main-brew-logic.md`: power-on / `ESPRESSO_HEAT` target = `ESPRESSO_WARMUP_TARGET_C` (110), not pot A1; `HE0` from 110 until first pour; first `COLD_FLUSH` holds 110 if enabled; steam-exit does not cancel 110. Panel `011` unchanged for this delta — **synced 2026-12-30**: `docs/main-brew-logic.md` звірено з робочою `015` (power-on / `ESPRESSO_HEAT` `T_tar=110`, `HE0` від 110 до першого проливу, pot A1 / `espressoOff` лише після нього, перший `COLD_FLUSH` тримає 110 якщо flush увімкнено, steam-exit / descale finish 110 не скасовують). Панель `011` без змін.
- [X] T157 [P] Sync `docs/feedforward-pid.md`: `T_tar` is the active espresso target — 110 °C until first pour completes, then pot A1 85–105 °C. FF formula still uses `T_tar` — **synced 2026-12-30**: `docs/feedforward-pid.md` звірено з робочою `015` (`T_tar` = активна ціль еспресо: 110 °C до кінця першого проливу, далі pot A1 85–105 °C; формула FF лишається з `T_tar`; приклад першого проливу 110 °C додано)
- [X] T158 [P] Update the cold-start 90 ml note in `readme.md`: first pour now runs at 110 °C to shorten group warmup; operator still stops on hot flow, not a fixed millilitre count — **updated 2026-12-30**: нотатку 17.12.2026 оновлено: 90 мл лишається історичним спостереженням (на нього лінкує user-guide); перший пролив тепер іде на 110 °C, щоб скоротити прогрів групи; зупинка — за гарячим потоком, не за фіксованими мілілітрами
- [X] T159 [P] If `scripts/013_main_brew_logic.cpp` is still assembled: port the same warmup constant, flag, helper, `HE0`/`LT0`, first-flush heater, and first-pour completion. Skip with a note if `013` is unused. Do not retune `013` PI — **skipped 2026-12-30**: `013` unused/historical and not assembled as the working main firmware; working pair is `011`+`015` (plan.md, research.md §13/§15, quickstart, user-guide-015, feedforward-pid, main-brew-logic, FR-038). Flash targets are `011`+`015`; `013` remains an archived 001 base with compile notes, not the machine flash target. `013` file left unchanged; no `ESPRESSO_WARMUP_TARGET_C` / `firstEspressoPourDone` / `espressoHoldTargetC()` / `HE0`/`LT0` / first-flush heater / first-pour completion port and no PI retune
- [X] T160 [P] Confirm `scripts/012_main_panel_link.cpp` has no espresso temperature target logic; skip with a note unless comments still claim `HE0` is from pot. No panel UART frame change — **skipped 2026-12-30**: `012` is a USB↔UART panel stub with no espresso temperature target logic (tasks.md stand helper «без логіки температури»; header: «Реальної логіки термоблока/помпи немає»). No pot A1 / `espressoTargetC` / `ESPRESSO_WARMUP_TARGET_C` / thermocouple / PID. `HE0` appears only as a known panel-frame the operator can type on USB and forward; auto-reply on `B1`/`B2`/`B3` sends `P11`/`P21`/`HS*`, never computes `HE0`. Comments do **not** claim `HE0` is from pot. `012` file left unchanged; UART frames unchanged (length ≤3 + `\n` as before)
- [X] T161 [P] Confirm `scripts/011_button_panel_ui.cpp` is untouched for Phase 17. Re-read `specs/001-main-brew-logic/contracts/tunable-constants.md` against `015` Tunables: add/keep `ESPRESSO_WARMUP_TARGET_C` default **110.0**; if stand later changes the number, sync the contract — **confirmed 2026-12-30**: `011` blob `4e88501bc63d83117a8fa462476cb4ec3a2f427e` = `HEAD`; git diff/status порожні; у `011` немає warmup/`ESPRESSO_WARMUP_TARGET_C`/літерала розігріву 110; UART лишився Phase 16 (`B1`/`D1`/`L1` для «1», миттєвий `B2`, без `D2`/`L2`). Контракт Tunables уже містить `ESPRESSO_WARMUP_TARGET_C` **110.0** (FR-001 / SC-025); `015` Tunables: `const float ESPRESSO_WARMUP_TARGET_C = 110.0f` (вище `TARGET_MAX_C` 105.0, нижче пару). Стенд число не змінював — синхронізація не потрібна. `011` не змінювався.
- [X] T162 [P] Run tunable compliance `rg` on `scripts/015_feedforward_pid.cpp`: business literal `110` only at `ESPRESSO_WARMUP_TARGET_C`; `firstEspressoPourDone` is RAM-only (no EEPROM write); `HE0`/`LT0`/`refreshActiveTarget`/`espressoOff` use `espressoHoldTargetC()`; later `COLD_FLUSH` still forces heater OFF; first flush (when enabled) does not. `011` still emits immediate `B2` and classified `B1` (regression of Phase 16) — **compliance 2026-12-30: PASS**. `rg '\b110\b'` on `015`: warmup літерал лише L65 `ESPRESSO_WARMUP_TARGET_C = 110.0f`; L97 `STEAM_PULSE_ON_MS = 110` — окремий Tunable імпульсу пари (мс), не ціль розігріву. Три FSM-коментарі з «110 °C» (startColdFlush / COLD_FLUSH tick / після LT0) замінено на `ESPRESSO_WARMUP_TARGET_C`. `firstEspressoPourDone` — статичний RAM `bool`; `EEPROM.put` пише лише `DecalcEepromLayout` (magic / uptime / `dcLatched`). `HE0`/`LT0`/`refreshActiveTarget` беруть `espressoHoldTargetC()`. `espressoOff` не кличе хелпер: gated `firstEspressoPourDone` і порівнює pot `espressoTargetC` з `TARGET_MIN_C + TARGET_OFF_BAND_C` лише після першого проливу (допустимо). Пізніший `COLD_FLUSH` (`firstEspressoPourDone`) — forced heater OFF у `startColdFlush` / `updateHeaterControl`; перший flush heater не гасить. `011` blob `4e88501bc63d83117a8fa462476cb4ec3a2f427e` = `HEAD`: «2» → миттєвий `B2` на confirmed press; «1» → класифікований `B1`. T163 не виконувався.
- [ ] T163 Desk-check then stand-validate `specs/001-main-brew-logic/quickstart.md` G1–G6 and S1–S8 on **paired** `011`+`015` after T140–T162. Pass: SC-001 (initial `HE0` from 110) + SC-002/010 (first flush heater if enabled) + SC-011 (cool to 110 before first pour) + SC-025 + Phase 16 G1–G6 / SC-018…SC-024 regression. Mixed firmware pairs remain out of acceptance for gestures (FR-038); warmup itself is main-only. Supersedes T139. Physical stand still open until dual-Nano S1–S8 pass

**Checkpoint**: Phase 17 firmware+docs done when T140–T162 land; physical acceptance = T163 (and remaining T040 on the same stand)

---

## Dependencies & Execution Order

### Phase Dependencies

- **Setup (Phase 1)**: Done
- **Foundational (Phase 2)**: Done
- **User Stories (Phase 3–7)**: Done (baseline; US2 brew-1 semantics **superseded** by Phase 12)
- **Phase 9–13**: Done (code/desk-check); T040/T063 physical stand still open
- **Phase 14 Delta (HE1/HE0 OLED + labels)**: DONE (T089–T096; physical → T040)
- **Phase 15 Delta (espresso gestures)**: DONE code/docs (T097–T116, T118); T117 superseded by T139
- **Phase 16 Delta (immediate `B2`; gestures only on «1»)**: DONE code/docs (T119–T138); T139 superseded by T163
- **Phase 17 Delta (espresso warmup 110 °C until first pour)**: CURRENT (T140–T163); physical → T163 + T040 on paired `011`+`015`
- **Polish (Phase 8)**: T037/T038/T039/T041/T087 desk-check done; T040 physical dual-Nano still open (after Phase 17 use paired firmwares + S8 / SC-025)

### User Story Dependencies (Phase 17)

- **Setup**: T140 → T141 (same file `015`; comments after the new constant exists)
- **Foundational**: T142 → T143 → T144 → T145 (same file `015`, sequential; after T140)
- **US1**: T146 → T147 after T145
- **US2**: T148 → T149 after T145 (can follow US1; same file)
- **US3**: T150 → T151 after T145 (flag completion; same file)
- **US4**: T152 → T153 after T144 (`LT0` needs the helper)
- **US5**: T154 after T151 (needs first-pour completion path)
- **Docs/validate**: T155 // T156 // T157 // T158 // T159 // T160 // T161 // T162 after firmware; T163 last

### User Story Dependencies (Phase 16)

- **Setup**: T119 → T120 (same file `011`)
- **Foundational panel**: T121 → T122 → T123 (same file `011`, sequential; after T119–T120)
- **Main consumer**: T124 → T125 (same file `015`; can start in parallel with T121–T123)
- **US1**: T126 after T122+T125
- **US2**: T127 after T123+T125
- **US3**: T128 after T122+T125
- **US4**: T129 after T122+T125 (`B3`/`R3` must stay untouched in T122)
- **US5**: T130 after T125
- **Docs/validate**: T131 // T132 // T133 // T134 // T135 // T136 // T137 // T138 after firmware; T139 last

### User Story Dependencies (Phase 15, historical)

- **Foundational**: T097 → T098 → T099 → T100 → T101 → T102 (same file `011`, sequential)
- **Main consumer**: T103 → T104 → T105 (same file `015`; can start in parallel with T099–T102)
- **US1**: T106 after T103+T105
- **US2**: T107 after T102+T105
- **US3**: T108 after T102+T105
- **US4**: T109 after T102+T105 (steam `B3`/`R3` must stay untouched in T101)
- **US5**: T110 after T103+T105
- **Docs/validate**: T111 // T112 // T113 // T114 // T115 // T116 // T118 after firmware; T117 last

### Within Phase 17

1. T140–T141 Tunable + comments on `015`
2. T142–T145 flag, helper, `refreshActiveTarget`, `espressoOff` gate
3. T146–T147 US1 `HE0` / OLED / heat ignore
4. T148–T151 US2/US3 first-pour heater and completion
5. T152–T154 US4 steam-exit / US5 descale regression
6. T155–T162 docs + `013`/`012`/`011` check + `rg`
7. T163 stand

### Within Phase 16

1. T119–T120 header + tunable comments on `011`
2. T121–T123 remove «2» classifier; immediate `B2`; keep «1» classifier
3. T124–T125 SLA comments + parser checks on `015` (parallel with `011`)
4. T126–T130 story matrix checks
5. T131–T138 docs + `012`/`013` + `rg`
6. T139 stand (paired flash)

### Within Phase 15 (historical)

1. T097–T098 tunables + header on `011`
2. T099–T102 classifier on `011`
3. T103–T105 parser/ignore/SLA comments on `015` (parallel with `011` after T097 names exist)
4. T106–T110 story matrix checks
5. T111–T116 docs + `012`/`013`
6. T118 literal sweep → T117 stand (paired flash)

### Parallel Opportunities (Phase 17)

- After T145: US1–US4 implementation is the same file `015` — sequential preferred
- After firmware: T155 `user-guide` // T156 `main-brew-logic` // T157 `feedforward-pid` // T158 `readme` // T159 `013` // T160 `012` // T161 `011`+contract // T162 `rg`
- T146–T154 are same-file `015` checks/edits — sequential preferred

### Parallel Opportunities (Phase 16)

- After T120: work on `011` (T121–T123) // `015` comments/parser (T124–T125) — different files
- After firmware: T131 `012` // T132 `013` // T133–T137 docs // T138 `rg`
- T126–T130 are same-file `015` checks — sequential preferred

### Parallel Opportunities (Phase 15, historical)

- After T097: work on `011` (T099–T102) // `015` parser (T103–T105) — different files
- After firmware: T111 `012` // T112 `013` // T113–T116 docs // T118 `rg`
- T106–T110 are same-file `015` checks — sequential preferred

---

## Parallel Example: Phase 17

```bash
# After T145 foundational helpers on 015:
Task: "T146–T147 US1 HE0 from 110 °C in scripts/015_feedforward_pid.cpp"
# Then remaining 015 story tasks sequentially (T148–T154).
# After firmware:
Task: "T155 docs/user-guide-015.md"
Task: "T156 docs/main-brew-logic.md"
Task: "T157 docs/feedforward-pid.md"
Task: "T158 readme.md"
Task: "T162 rg 110 / EEPROM / hold-target compliance"
Task: "T163 paired stand G1–G6 + S1–S8"
```

## Parallel Example: Phase 16

```bash
# After T119–T120 comments on 011:
Task: "T121–T123 immediate B2 + classifier only for «1» in scripts/011_button_panel_ui.cpp"
Task: "T124–T125 SLA comments and D2/L2 ignore in scripts/015_feedforward_pid.cpp"
# Then:
Task: "T131 scripts/012_main_panel_link.cpp"
Task: "T133 docs/button-panel-protocol.md"
Task: "T134 docs/button-panel-ui.md"
Task: "T135 docs/user-guide-015.md"
Task: "T136 docs/main-brew-logic.md + docs/feedforward-pid.md"
Task: "T138 rg D2/L2 and 600/2000 compliance"
Task: "T139 paired stand G1–G6 + S1–S7"
```

## Parallel Example: Phase 15 (historical)

```bash
# After T097 tunables named:
Task: "T099–T102 classifier in scripts/011_button_panel_ui.cpp"
Task: "T103–T105 D*/L* ignore parser in scripts/015_feedforward_pid.cpp"
# Then:
Task: "T111 scripts/012_main_panel_link.cpp"
Task: "T113 docs/button-panel-ui.md"
Task: "T114 docs/user-guide-015.md"
Task: "T115 docs/main-brew-logic.md + docs/feedforward-pid.md"
Task: "T118 rg 600/2000 compliance"
Task: "T117 paired stand G1–G6 + S1–S7"
```

## Parallel Example: Polish (after Phase 16)

```bash
Task: "T040 / T163 physical dual-Nano S1–S8 + G1–G6 / SC-001…SC-025"
```

---

## Implementation Strategy

### Current focus

1. **Phase 17** T140→T163 (розігрів 110 °C на `015` до першого проливу; панель `011` без змін)
2. **Finish physical stand**: T163 + remaining T040 on paired updated firmwares, including S8 / SC-025
3. T063 absorbed into T040 (hold scenarios); G5 covers gesture vs descale regression
4. Do **not** execute superseded T117 or T139 against the warmup quickstart

### MVP for Phase 17

1. T140–T145: константа 110, прапорець, `espressoHoldTargetC()`, ціль і `espressoOff`
2. T146–T147: `HE0` від 110 °C; OLED `T_tar=110`; pot не вимикає нагрів до першого проливу
3. T150–T151: перший `B2` на 110 °C; після `P20` ціль = pot; наступний пролив одразу
4. Stop and validate S1 + S3 on flashed `015` before docs polish

### MVP for Phase 16 (historical)

1. T121–T123: «2» шле `B2` одразу; класифікатор лише на «1»
2. T124–T125: `015` як і раніше варить на `B2`; SLA `B2` = 300 мс
3. T128 + G1/S3: клік «2» одразу стартує/зупиняє пролив
4. Stop and validate on paired flash before docs polish

### Prior delivery (historical)

1. Setup + Foundational → US1…US5 baseline already landed
2. Phase 9–11 = steam / PI / option C patches
3. Phase 12 = session 4 UX/FSM rewrite (cold flush + steam exit + cool + heat-up)
4. Phase 13 = 2026-11-15 dual steam targets + OLED/pot deltas
5. Phase 14 = HE1/HE0 telemetry + shared OLED labels

### Parallel Team Strategy (Phase 17)

1. Dev A: T140–T154 warmup FSM/heater on `015` (same file, sequential)
2. After firmware: Dev B can take T155–T161 docs / historical sketches in parallel
3. Together: T162 `rg` then T163 stand

### Parallel Team Strategy (Phase 16, historical)

1. Dev A: T119–T123 immediate `B2` + classifier «1» in `011`
2. Dev B: T124–T125 SLA/parser notes in `015`
3. Together: T126–T130 matrix checks, T131–T139 docs/stand

---

## Notes

- [P] tasks = different files or truly independent sections; same-file [P] means no logical dependency only
- Phase 17: panel `scripts/011_button_panel_ui.cpp` is **out of scope**; only main `015` changes espresso target
- Phase 16: panel `scripts/011_button_panel_ui.cpp` **was in scope** (immediate `B2`; classifier only on «1»)
- `LT1` stays LED3 double-blink; Phase 16 does not change LED GPIO/mux
- `BTN_DOUBLE_CLICK_MS` / `BTN_LONG_PRESS_MS` live only at the start of `011` and apply only to «1»; changing them requires reflashing the panel only
- Actions for `D1`/`L1` are **out of scope** until a later spec; this feature only recognizes and ignores them. `D2`/`L2` MUST NOT be sent
- Mixed old/new panel+main pairs are **out of acceptance** (FR-038); a Phase-15 panel that still classifies `B2` is also out of acceptance
- Full decalc UI on panel is **out of scope**; only main→panel `DC1`/`DC0` + USB service `DC0`; steam hold 1 s / 10 s stays on main
- Protocol example `B3`→`SS1` in ready-steam does **not** apply — `SS1` from handle only (or immediately after `HS0` if handle already open)
- `coolOrReady()` лише **`B1` після класифікації** або **миттєвий `B2`** steam-exit — **не** з `D1`/`L1`, **не** з `SS0`, **не** з idle, **не** з `B3`, **не** з падіння Tt у `STEAM_FLOW`
- `STEAM_IDLE_EXIT_MS=0` — idle-автовихід вимкнено (session 4); T049 path obsolete
- `B3` у `HS*`/`SS*` ignore; `B3`@`STEAM_COOL` → `enterSteam()` лишається
- **Phase 4 / US2 (T017–T022)**: historical `BREW_1` + preinfusion wording — **superseded** by Phase 12 `COLD_FLUSH` (T065–T068); Phase 4 header/checkpoint stay as baseline archive
- `P11`/`P10` = cold flush (не еспресо); sole espresso = `B2`/`P21`/`P20`
- Phase 5 «same brew profile as US2» = historical (shared preinfusion machine); current sole espresso brew = US3/`BREW_2` only
- Four PI profiles: heat-up > base; brew-flow / steam-flow = **стенд у прошивці**; forced OFF in later `COLD_FLUSH`/`STEAM_COOL`; first `COLD_FLUSH` after power-on holds 110 °C on base PI; **Phase 13/14/15/16/17 MUST NOT retune Kp/Ki/FF**
- T048 obsolete (Phase 10 T056); T028/T029 cancel-via-B3 superseded by T070
- Commit after each delta task or logical group
- **Phase 11 (option C)**: historical table multipliers superseded by stand Tunables; do not revert in Phase 13/14/15/16
- **T041**: DONE historically; if Tunables drift → re-sync `tunable-constants.md` (gesture tunables belong in the panel section)
- **T052/T059/T063**: historical; T087 desk-check done; remaining physical validation → **T040** + **T163** (T117 and T139 superseded)
- **Phase 13**: dual steam `STEAM_READY_TARGET_C=120` / `STEAM_FLOW_TARGET_C=128` on historical `013`; working `015` Tunables are source of truth for current steam/cutoff/flush flags
- **Phase 14**: FR-034 heat/ready (`Pump_current` + `Pump_target`); shared labels `T_current`/`T_target`/`Heat_power`/`Pump_*` / `Valve open|close`; short aliases if width tight; no `Pump_target` on `BREW_2`
- **Phase 15** (historical): classified `B1`/`B2`; `D1`/`D2`/`L1`/`L2`; superseded for «2» by Phase 16
- **Phase 16**: immediate `B2`; classifier/`D1`/`L1` only on «1»; `B2` SLA = `BUTTON_REACT_MAX_MS`; `B1` SLA = `ESPRESSO_BUTTON_REACT_MAX_MS`
- **Phase 17**: `ESPRESSO_WARMUP_TARGET_C=110` until first pour; RAM `firstEspressoPourDone`; `HE0`/`LT0` from `espressoHoldTargetC()`; pot off-band only after first pour; steam-exit does not cancel 110; panel unchanged
- Cold flush OLED EN string `Cold flush N s` (ASCII SSD1306); UA only if Cyrillic font added later
- On working `015`, `B1_COLD_FLUSH_ENABLED` may be `false`; T107/T149 still require `B1` classification even if flush is disabled; first-flush heater hold applies only when flush actually runs as the first pour
- Phase 8 **T040** after Phase 14 T094 (include SC-017); after Phase 17 run on paired `011`+`015` with S1–S8 and SC-025
- Literal `110` in `015` FSM body is forbidden; only `ESPRESSO_WARMUP_TARGET_C`
- Do **not** raise `TARGET_MAX_C` to 110; pot remains 85…105 after the first pour
