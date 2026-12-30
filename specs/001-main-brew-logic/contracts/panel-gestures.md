# Contract: Espresso button gestures (panel)

Дельта до [`docs/button-panel-protocol.md`](../../../docs/button-panel-protocol.md) і [`panel-uart.md`](./panel-uart.md).

Оновлено після clarify/plan 2026-12-30: класифікатор лише для «1 еспресо». «2 еспресо» дає `B2` на confirmed press. Основна плата **не** міряє вікно подвійного натискання чи поріг довгого утримання.

## Button «2» — immediate `B2`

Класифікатора немає.

| Event | Code | When |
| --- | --- | --- |
| Confirmed press «2» (після debounce) | `B2` | Одразу, без очікування 600 мс чи 2 с |
| Confirmed release «2» | — | Кадр не шлеться |
| Друге confirmed press «2» у будь-якому інтервалі | ще один `B2` | Одразу |
| Утримання «2» ≥ 2 с | — | `L2` не шлеться; уже надісланий `B2` не скасовується |

Панель MUST NOT надсилати `D2` і `L2`.

## Tunables (панель `011`, лише кнопка «1»)

Обидві тривалості MUST бути іменованими константами на початку `scripts/011_button_panel_ui.cpp`. У тілі класифікатора «1» заборонені літерали `600` / `2000`. Ці константи MUST NOT застосовуватись до «2».

| Constant | Default | Meaning |
| --- | --- | --- |
| `BTN_DOUBLE_CLICK_MS` | 600 | Вікно подвійного натискання «1»: від початку першого підтвердженого press до початку другого press «1» |
| `BTN_LONG_PRESS_MS` | 2000 | Поріг довгого утримання «1» |

Зміна жестів «1» на стенді = правка лише цих двох констант (+ перепрошивка панелі).

## Per-button state («1» only)

Натискання «2» **не** скасовує і **не** завершує жест «1».

```
IDLE
  └─ confirmed press «1» → WAIT_SECOND (t0 = now)

WAIT_SECOND
  ├─ still held and (now − t0) ≥ BTN_LONG_PRESS_MS → emit L1 ; → LONG_LATCH
  ├─ confirmed release before LONG, and (now − t0) < BTN_DOUBLE_CLICK_MS → WAIT_GAP
  ├─ confirmed release before LONG, and (now − t0) ≥ BTN_DOUBLE_CLICK_MS → emit B1 ; → IDLE
  └─ still held, LONG not reached → stay

WAIT_GAP
  ├─ second confirmed press «1» and (now − t0) ≤ BTN_DOUBLE_CLICK_MS
  │     → emit D1 immediately (do not wait for release) ; → DOUBLE_LATCH
  └─ (now − t0) > BTN_DOUBLE_CLICK_MS without second press → emit B1 ; → IDLE

LONG_LATCH
  └─ confirmed release → IDLE (no B1, no second L1)

DOUBLE_LATCH
  └─ confirmed release of second press → IDLE (no B1, no L1 even if held ≥ LONG)
```

`B3`/`R3` для «пар» лишаються press+release без цієї машини. Панель як і раніше **не** міряє 1 с / 10 с утримання «пар».

## Emit rules

| Gesture | Code | When emitted | MUST NOT also emit |
| --- | --- | --- | --- |
| Single «1» | `B1` | Коли жест «1» уже не може стати double або long | — |
| Press «2» | `B2` | Confirmed press «2» | `D2` / `L2` |
| Double «1» | `D1` | На початку другого confirmed press «1» у вікні | `B1` |
| Long «1» | `L1` | У момент досягнення `BTN_LONG_PRESS_MS`, кнопка ще може бути утримана | `B1` |

Кадр ≤ 3 символи + `\n`.

## Research defaults

1. **Натискання «2»** під час незавершеного жесту «1»: класифікатор «1» не скидається; `B2` шлеться незалежно.
2. **Потрійне / наступне натискання «1»** після `D1` або `L1`: після повернення в `IDLE` починається новий жест.
3. **Друге натискання double «1», утримане ≥ `BTN_LONG_PRESS_MS`**: лишається лише `D1`; додатковий `L1` **не** шлеться.
4. **Подвійний клік «2»**: два кадри `B2`. Якщо перший стартував `BREW_2`, другий зупиняє пролив.

## Main consumer

- `B1` — чинна матриця FSM `001` після класифікації (+ descale ignore у `002`/`015`).
- `B2` — чинна матриця FSM `001` одразу після confirmed press «2».
- `D1`/`L1` — у цій фічі **ignore** (лог у USB дозволений).
- `D2`/`L2` — панель не шле; якщо кадр усе ж прийде, ignore, не трактувати як `B2`.
- Невідомі коди — ignore.

## Pairing

Приймання лише на парі оновлених `011` + основна (`015` як поточна робоча; `013` якщо ще збирається). Змішані пари поза scope. Панель, що ще класифікує «2» і шле `D2`/`L2`, для цієї дельти не приймається.
