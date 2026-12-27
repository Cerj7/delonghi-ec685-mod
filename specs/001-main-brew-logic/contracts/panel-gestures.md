# Contract: Espresso button gestures (panel classifier)

Дельта до [`docs/button-panel-protocol.md`](../../../docs/button-panel-protocol.md) і [`panel-uart.md`](./panel-uart.md).

Класифікацію жестів «1 еспресо» / «2 еспресо» виконує **лише** плата кнопок (`011`). Основна плата отримує готові коди й **не** міряє вікно подвійного натискання чи поріг довгого утримання.

## Tunables (панель `011`)

Обидві тривалості MUST бути іменованими константами на початку `scripts/011_button_panel_ui.cpp`. У тілі класифікатора заборонені літерали `600` / `2000`.

| Constant | Default | Meaning |
| --- | --- | --- |
| `BTN_DOUBLE_CLICK_MS` | 600 | Вікно подвійного натискання: від початку першого підтвердженого press до початку другого press тієї самої кнопки |
| `BTN_LONG_PRESS_MS` | 2000 | Поріг довгого утримання тієї самої кнопки |

Зміна жестів на стенді = правка лише цих двох констант (+ перепрошивка панелі).

## Per-button state (незалежно для «1» і «2»)

Кожна еспресо-кнопка має власний класифікатор. Натискання іншої кнопки **не** скасовує і **не** завершує жест першої.

Стани однієї кнопки:

```
IDLE
  └─ confirmed press → WAIT_SECOND (t0 = now)

WAIT_SECOND
  ├─ still held and (now − t0) ≥ BTN_LONG_PRESS_MS → emit L* ; → LONG_LATCH
  ├─ confirmed release before LONG, and (now − t0) < BTN_DOUBLE_CLICK_MS → WAIT_GAP
  ├─ confirmed release before LONG, and (now − t0) ≥ BTN_DOUBLE_CLICK_MS → emit B* ; → IDLE
  └─ still held, LONG not reached → stay

WAIT_GAP
  ├─ second confirmed press of SAME button and (now − t0) ≤ BTN_DOUBLE_CLICK_MS
  │     → emit D* immediately (do not wait for release) ; → DOUBLE_LATCH
  └─ (now − t0) > BTN_DOUBLE_CLICK_MS without second press → emit B* ; → IDLE

LONG_LATCH
  └─ confirmed release → IDLE (no B*, no second L*)

DOUBLE_LATCH
  └─ confirmed release of second press → IDLE (no B*, no L* even if held ≥ LONG)
```

`B3`/`R3` для «пар» лишаються press+release без цієї машини. Панель як і раніше **не** міряє 1 с / 10 с утримання «пар».

## Emit rules

| Gesture | Code | When emitted | MUST NOT also emit |
| --- | --- | --- | --- |
| Single | `B1` / `B2` | Коли жест уже не може стати double або long | — |
| Double | `D1` / `D2` | На початку другого confirmed press у вікні | `B*` |
| Long | `L1` / `L2` | У момент досягнення `BTN_LONG_PRESS_MS`, кнопка ще може бути утримана | `B*` |

Кадр ≤ 3 символи + `\n`.

## Research defaults (не були в clarify)

Ці правила фіксує plan/research 2026-12-27; spec їх не змінює:

1. **Інша кнопка** в тому ж вікні: класифікатори незалежні.
2. **Потрійне / наступне натискання** після `D*` або `L*`: після повернення в `IDLE` починається новий жест.
3. **Друге натискання double, утримане ≥ `BTN_LONG_PRESS_MS`**: лишається лише `D*`; додатковий `L*` **не** шлеться.

## Main consumer

- `B1`/`B2` — чинна матриця FSM `001` (+ descale ignore у `002`/`015`).
- `D1`/`D2`/`L1`/`L2` — у цій фічі **ignore** (лог у USB дозволений).
- Невідомі коди — ignore.

## Pairing

Приймання лише на парі оновлених `011` + основна (`015` як поточна робоча; `013` якщо ще збирається). Змішані пари поза scope.
