# CoconutVibe — Bluetooth LE HID-клавиатура на STM32WB55

Беспроводная HID-клавиатура с тремя кнопками и энергоэффективным режимом работы на базе платы **WeAct Studio STM32WB55 Core Board**.

Сборка и запуск — под управлением **Zephyr RTOS**.

---

## Возможности

- **Bluetooth LE HID** — устройство определяется хостом (ПК/телефон/планшет) как стандартная беспроводная клавиатура.
- **Три механические кнопки**:

  | Кнопка | Пин  | HID-команда  |
  |--------|------|--------------|
  | `sw0`  | PH3  | `Enter`      |
  | `sw1`  | PB6  | `Cmd+C` (Copy) |
  | `sw2`  | PB7  | `Cmd+V` (Paste) |

- **Светодиодная индикация** — `led0` (PE4) загорается при нажатии любой кнопки.
- **Энергосбережение** в трёх уровнях:
  1. **CPU1 (M4) → STOP2** при idle (`CONFIG_PM` + `CONFIG_TICKLESS_KERNEL`).
  2. **BLE connection parameters** — радио CPU2 просыпается раз в ~4 секунды.
  3. **Программный сон** — через 10 секунд без нажатий реклама останавливается полностью; любое нажатие будит устройство.

---

## Железо

### Плата

- **WeAct Studio STM32WB55 Core Board**
- **Чип**: STM32WB55CGU6 (Cortex-M4 + Cortex-M0+, 1 MB Flash, 256 KB RAM)
- **Радио**: 2.4 GHz BLE (встроенная антенна)

### Распиновка

| Компонент           | Порт | Примечание                              |
|---------------------|------|-----------------------------------------|
| Кнопка `sw0` (BOOT) | PH3  | базовый DTS платы (`boot_button`)       |
| Кнопка `sw1` (Copy) | PB6  | добавлен в `app.overlay` (EXTI6)        |
| Кнопка `sw2` (Paste)| PB7  | добавлен в `app.overlay` (EXTI7)        |
| Светодиод `led0`    | PE4  | синий User LED (базовый DTS)            |

> **Почему PB6/PB7?** EXTI0/EXTI1 заняты ADC/wkup-pin и вызывают `-EBUSY`. EXTI6/7 гарантированно свободны. В `app.overlay` ADC1 и конфликтующие wkup-pins отключаются.

---

## Архитектура Bluetooth на STM32WB55

STM32WB55 — двухъядерный:

- **CPU1 (Cortex-M4)** — здесь работает Zephyr (приложение, HID, кнопки).
- **CPU2 (Cortex-M0+)** — радиомодуль (BLE-стек).
- Связь CPU1 ↔ CPU2 — через **IPCC** (Inter-Processor Communication Controller).

### Дерево зависимостей

```
CONFIG_BT=y  (в prj.conf)
    └──> активируется CONFIG_BT_STM32_IPM (автоматически)
            └──> зависит от DT_HAS_ST_STM32WB_RF_ENABLED
                    └──> узел ble_rf (compatible = "st,stm32wb-rf")
                         уже включён в stm32wb.dtsi (без status="disabled")
                         и выбран: zephyr,bt-hci = &ble_rf
```

**Важно**: узел `ble_rf` и `chosen` уже определены в SoC dtsi. **НЕ нужно** добавлять их в `app.overlay` — только сломает сборку.

---

## Энергосбережение

### Уровень 1: CPU1 → STOP2

| Настройка | Эффект |
|-----------|--------|
| `CONFIG_PM=y` | Power Management: idle → STOP2 |
| `CONFIG_PM_DEVICE=y` | Сон периферии при PM |
| `CONFIG_TICKLESS_KERNEL=y` | Нет системного тика → STOP2 достижим |
| `k_sleep(K_FOREVER)` в `main()` | Main-поток не будит CPU |
| `CONFIG_LOG_DEFAULT_LEVEL=1` | Только ERR — меньше пробуждений от логов |
| `i2c1/usart1/spi* disabled` | Меньше тактируемой периферии |

**Пробуждение CPU1 из STOP2**:
- IPCC-прерывание (`IPCC_C1_RX_IRQn`) — прямое NVIC, без EXTI.
- EXTI от кнопок (PB6/PB7).

### Уровень 2: BLE connection parameters

Минимизация активности радио CPU2 через параметры соединения:

```
interval = 400 мс (MIN=MAX=320 × 1.25 мс)
latency  = 9      → пропуск 9 events → радио спит ~4 сек
timeout  = 10 сек (1000 × 10 мс)
```

Формула BLE: `timeout > (1 + latency) × interval × 2`
→ `10 > (1+9) × 0.4 × 2 = 8` ✓

### Уровень 3: программный сон BLE

Через 10 секунд (`SLEEP_TIMEOUT_SEC`) без нажатий:
- останавливается реклама (радио CPU2 полностью выключается);
- активное подключение разрывается.

Любое нажатие кнопки будит устройство и перезапускает рекламу.

### Ожидаемое потребление

| Режим | Ток |
|-------|-----|
| STOP2 (CPU1+CPU2, реклама остановлена) | ~2–5 мкА |
| Реклама (ADV, интервал ~1 сек) | ~1–5 мА |
| Connected (400 мс, latency 9) | ~десятки мкА |

> Реальное потребление зависит от внешних подтяжек, состояния пинов и утечек на плате.

---

## Структура проекта

```
.
├── prj.conf           — конфигурация Zephyr (BLE, RTT, PM, логирование)
├── app.overlay        — devicetree overlay (кнопки sw1/sw2, отключение периферии)
├── CMakeLists.txt     — сборка проекта
└── src/
    ├── main.c         — точка входа: init кнопок + BLE, таймер сна
    ├── ble.c / ble.h  — Bluetooth LE HID (GATT-сервис, реклама, сон/пробуждение)
    └── button.c / .h  — кнопки (GPIO + антидребезг), светодиод
```

### Поток данных

```
Нажатие кнопки
    │
    ▼
GPIO IRQ (EXTI) ── будит CPU1 из STOP2
    │
    ▼
button_pressed() → k_work_reschedule(debounce, 20 мс)
    │
    ▼
button_debounce_handler()
    ├── led0 ON
    ├── hid_send_key(modifier, key)  ──► bt_gatt_notify() ──► хост
    └── activity_callback()          ──► сброс таймера сна
```

---

## Сборка и прошивка

### Требования

- **Docker-контейнер** `zephyrprojectrtos/zephyr-build`
- **Zephyr 4.3+** (соответствует STM32CubeWB 1.24.0)
- Внешний отладчик (ST-LINK/V2 или J-Link) на SWD-разъём (P3)

### Сборка

```bash
# В Docker-контейнере:
cd /workdir/MY_PRJ
west build -b weact_stm32wb55_core --pristine
```

### Прошивка

```bash
# CPU1 (приложение Zephyr):
west flash

# CPU2 (BLE-стек) — только через внешний SWD, НЕ через DFU:
# stm32wb5x_BLE_HCILayer_extended_fw.bin по адресу 0x080DB000
```

### Логирование

Консоль и логи выводятся через **SEGGER RTT**:
- **Channel 0** — `printf()` / консоль
- **Channel 1** — `LOG_INF` / `LOG_ERR` / ...

Для просмотра используйте J-Link RTT Viewer.

> В `prj.conf` конфиги RTT Shell и отладочного HCI-лога оставлены закомментированными для быстрого включения при необходимости.

---

## Конфигурация Bluetooth (prj.conf)

```kconfig
# Базовый стек
CONFIG_BT=y
CONFIG_BT_PERIPHERAL=y
CONFIG_BT_SMP=y          # HID требует шифрование

# Хранение ключей (bonding между перезагрузками)
CONFIG_BT_SETTINGS=y
CONFIG_SETTINGS=y
CONFIG_FLASH=y
CONFIG_FLASH_MAP=y
CONFIG_NVS=y

# Имя и внешний вид
CONFIG_BT_DEVICE_NAME="Badge"
CONFIG_BT_DEVICE_APPEARANCE=961   # HID Generic Keyboard

# Стек (settings/BT требуют больше места)
CONFIG_SYSTEM_WORKQUEUE_STACK_SIZE=2048
```

---

## Подводные камни

### 1. Прошивка CPU2

WeAct STM32WB55 Core поставляется с **Full Stack** прошивкой CPU2 (полный стек ST), которая **не совместима** с Zephyr. Её нужно заменить на **HCI Layer** прошивку:

- Файл: `stm32wb5x_BLE_HCILayer_extended_fw.bin`
- Адрес: `0x080DB000`
- Источник: `STM32CubeWB/Projects/STM32WB_Copro_Wireless_Binaries/STM32WB5x/`

**Симптомы «не той» прошивки**:
- `bt_enable()` виснет или логирует `-ETIMEDOUT` / `C2 unlocked` timeout;
- реклама не стартует;
- устройство не появляется в эфире;
- `Unknown HCI Command` (status `0x01` на `READ_LOCAL_FEATURES`).

### 2. Безопасность и спаривание

- HID **требует** шифрованный канал → `CONFIG_BT_SMP=y` обязательно.
- Уровень безопасности: `BT_SECURITY_L2` (Just Works, без PIN).
- Разрешения атрибутов: `READ_ENCRYPT` / `WRITE_ENCRYPT` (не `AUTHEN`).
- При `CONFIG_BT_SETTINGS=y` приложение **обязано** вызвать `settings_load()` после `bt_enable()` — иначе реклама падает с `-EAGAIN`.

### 3. Тактирование RF

Драйвер IPM требует:
- `clk_hsi48` (для RF) — в DTS платы уже включён.
- `clk_lse` — в DTS платы уже включён.
- **SRAM2** используется CPU2 для mailbox — не отключать.

### 4. EXTI-конфликты

EXTI0/EXTI1 (PA0/PA1) заняты ADC1 и wkup-pins:
- ADC1 отключается в `app.overlay`.
- `wkup-pin@1` и `wkup-pin@4` отключаются в `app.overlay`.

---

## Лицензия

SPDX-License-Identifier: Apache-2.0