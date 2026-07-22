# Análisis del código fuente — sotrii-tp2_01-application

Este documento analiza el funcionamiento de una aplicación basada en **FreeRTOS** que implementa un sistema de **eventos y máquinas de estado (statecharts)** para gestionar un botón, la lógica de sistema y tres LEDs. El patrón se conoce como **ETS (Event-Triggered Systems)**, tal como indica el propio log de arranque en `app.c`.

Archivos analizados:
- `app/src/app.c`
- `app/src/task_btn.c`
- `app/src/task_sys.c`
- `app/src/task_led.c`
- `app/inc/task_btn_attribute.h`
- `app/inc/task_sys_attribute.h`
- `app/inc/task_led_attribute.h`

> Nota: no existe un archivo `task_btn_attribute.c` en el repositorio, solo su header `task_btn_attribute.h`. El análisis de "task_btn_attribute" se hace, por lo tanto, sobre el `.h`.

---

## 1. Arquitectura general

La aplicación está organizada en **3 tareas de FreeRTOS** que se comunican entre sí mediante **colas (queues)**, formando una cadena de procesamiento de eventos:

```
 [Botón físico]
      |
      v
 task_btn  --(cola h_sys_task_q)-->  task_sys  --(cola h_led_task_q)-->  task_led
 (lee GPIO)                         (lógica de                        (controla
                                      encendido/parpadeo)               3 LEDs)
```

Cada tarea implementa internamente una **máquina de estados de tipo "Run to Completion" (RTC)**: en cada ciclo de ejecución (cada 50 ms) lee un evento de entrada, actualiza su estado, y opcionalmente genera un evento de salida que envía a la siguiente tarea mediante una cola. Este es el patrón clásico de **statechart** usado en sistemas de tiempo real reactivos.

Además existen dos tareas adicionales, `task_a` y `task_b` (no incluidas en los archivos a analizar), que se crean con prioridad más alta pero no participan de esta cadena de eventos.

---

## 2. `app.c` — Inicialización de la aplicación

Es el punto de entrada de la lógica de aplicación, invocado típicamente desde `main()`. La función `app_init()` hace lo siguiente:

1. **Inicializa contadores globales de diagnóstico**: `g_app_tick_cnt`, `g_task_idle_cnt`, `g_app_stack_overflow_cnt`.
2. **Loguea información de arranque** (nombre de la app, tick actual, etc.) usando `LOGGER_INFO`.
3. **Crea las colas (queues) de comunicación entre tareas**:
   - `h_sys_task_q`: cola **Botón -> Sistema**, de longitud 5, con elementos de tipo `sys_ev_t` (eventos del sistema).
   - `h_led_task_q`: cola **Sistema -> LED**, de longitud 1, con elementos de tipo `led_ev_t` (eventos de LED).
   
   Ambas colas se registran con `vQueueAddToRegistry` (útil para inspeccionarlas desde herramientas de debug de FreeRTOS) y se verifican con `configASSERT` para asegurar que la creación fue exitosa.
4. **Crea las 5 tareas** con `xTaskCreate`:
   - `task_a` y `task_b`: prioridad `tskIDLE_PRIORITY + 2` (más alta).
   - `task_led`, `task_sys`, `task_btn`: prioridad `tskIDLE_PRIORITY + 1` (más baja), y reciben como parámetro un puntero a su estructura de handle (`h_led`, `h_sys`, `h_btn` respectivamente).
   
   Todas usan `configMINIMAL_STACK_SIZE` como tamaño de stack, y se verifica el éxito de la creación con `configASSERT(pdPASS == ret)`.
5. Consulta el heap libre (`xPortGetFreeHeapSize`) — solo a fines informativos/diagnóstico, no se usa el valor.
6. Inicializa las interrupciones de la aplicación (`app_it_init()`) y el contador de ciclos (`cycle_counter_init()`), usado para medición de tiempos (DWT).

**Detalle importante**: las tareas de mayor prioridad (`task_a`, `task_b`) no forman parte del pipeline de botón->sistema->led, mientras que las tres tareas del pipeline comparten la misma prioridad (1), por lo que FreeRTOS las intercala mediante *round-robin* al tener el mismo período de ejecución (50 ms).

---

## 3. `task_btn_attribute.h` — Definiciones del botón

Define los tipos usados por `task_btn.c`:

- **`btn_id_t`**: enumera los botones existentes, `BTN_A`, `BTN_B`, y `BTN_QTY` (usado como "cantidad total", truco típico en enums de C para contar elementos).
- **`btn_ev_t`**: eventos posibles de la máquina de estados del botón: `EV_BTN_UP` (soltado) y `EV_BTN_DOWN` (presionado).
- **`btn_st_t`**: estados posibles: `ST_BTN_UP` y `ST_BTN_DOWN`.
- **`btn_t`**: estructura que representa el hardware de un botón (id, puerto y pin GPIO, y su estado actual leído).
- **`btn_sc_t`** ("statechart"): estructura que representa el estado interno de la máquina de estados: estado actual (`state`), evento entrante (`ev_in`), contador de ticks (`tick`), evento saliente (`ev_out`) y su contador de ticks asociado (`tick_out`).
- **`h_btn_t`**: estructura "handle" que agrupa un puntero al hardware (`btn`) y un puntero a su statechart (`btn_sc`) — es lo que se pasa como parámetro a la tarea.

Este patrón (separar datos de "hardware" de datos de "estado de la máquina de estados") se repite en `task_led_attribute.h` y, de forma más simple, en `task_sys_attribute.h`.

---

## 4. `task_btn.c` — Tarea del botón

### Datos internos
- `btn[BTN_QTY]`: array con la configuración física de los 2 botones (puerto/pin GPIO, tomados de constantes como `BTN_A_PORT`, `BTN_A_PIN`, definidas presumiblemente en `board.h`).
- `btn_sc[BTN_QTY]`: array con el estado inicial de cada statechart, arrancando en `ST_BTN_UP`.
- `h_btn[BTN_QTY]`: combina ambos arrays anteriores en las estructuras "handle" que se pasan a la tarea (aunque en `app.c` solo se pasa `&h_btn` — es decir, actualmente **solo se instancia y usa un botón**, el `BTN_A`, ya que `task_btn` se crea una sola vez).

### Función `task_btn(void *parameters)`
Es el cuerpo de la tarea de FreeRTOS. Bucle infinito que cada **50 ms** (`vTaskDelay(TASK_BTN_DEL_MAX)`):

1. Incrementa el contador de diagnóstico `g_task_btn_cnt`.
2. Lee el estado físico del pin del botón con `HAL_GPIO_ReadPin`.
3. Traduce la lectura del pin a un **evento de entrada** para la statechart: si el pin indica "presionado" (`BTN_PRESSED`), genera `EV_BTN_DOWN`; si no, `EV_BTN_UP`. Esto es un muestreo periódico (polling) que actúa además como un filtro/debounce simple, dado que la statechart requiere confirmar el evento en cada ciclo.
4. Ejecuta la máquina de estados (`task_btn_statechart`).

### Función `task_btn_statechart(h_btn_t *h_btn_)`
Máquina de estados de 2 estados:

- **`ST_BTN_UP`**: si llega `EV_BTN_DOWN` (el botón pasó a estar presionado), transiciona a `ST_BTN_DOWN`, guarda cuánto tiempo estuvo en el estado anterior (`tick_out = tick`), resetea el contador de tiempo (`tick = 0`), y **envía el evento `EV_BTN_DOWN` a la cola `h_sys_task_q`** para notificar a `task_sys`. Si no cambia el estado, simplemente acumula tiempo (`tick += 50 ms`), es decir, mide cuánto tiempo lleva el botón en ese estado.
- **`ST_BTN_DOWN`**: simétrico — si llega `EV_BTN_UP`, transiciona a `ST_BTN_UP` y envía `EV_BTN_UP` por la cola. Si no, sigue acumulando tiempo.

En resumen: **esta tarea detecta flancos** (transiciones de presionado<->soltado) del botón y **solo en el momento del cambio de estado** publica un evento hacia `task_sys`. El envío a la cola usa `xQueueSend(..., (TickType_t)ZERO)` — sin bloquear, ya que como la cola tiene longitud 5 y solo se envía en flancos, no debería llenarse en operación normal.

---

## 5. `task_sys_attribute.h` — Definiciones del sistema

- **`sys_ev_t`**: eventos del sistema, notablemente definidos como **alias de los eventos del botón**:
  ```c
  EV_SYS_OFF = EV_BTN_UP,
  EV_SYS_ON  = EV_BTN_DOWN,
  EV_SYS_BLINK,
  EV_SYS_NONE
  ```
  Esto es clave: como los valores numéricos de `EV_BTN_UP`/`EV_BTN_DOWN` coinciden con `EV_SYS_OFF`/`EV_SYS_ON`, **el evento que llega desde `task_btn` por la cola puede interpretarse directamente como un evento de sistema** sin necesidad de traducción — es un "acoplamiento por valor de enum" entre las dos capas.
- **`sys_st_t`**: estados: `ST_SYS_IDLE`, `ST_SYS_ACTIVE_0`, `ST_SYS_ACTIVE_1`.
- **`sys_sc_t`**: misma estructura de statechart que la del botón (estado, evento entrante, tick, evento saliente, tick de salida).
- **`h_sys_t`**: handle que solo contiene el puntero a la statechart (no hay "hardware" propio del sistema).

---

## 6. `task_sys.c` — Tarea del sistema

### Datos internos
- `sys_sc`: única instancia de la statechart del sistema, inicializada en `ST_SYS_IDLE`.
- `h_sys`: handle único que agrupa el puntero a `sys_sc` (pasado como parámetro a la tarea en `app.c`).

### Función `task_sys(void *parameters)`
Igual estructura que `task_btn`: bucle cada 50 ms que:
1. Incrementa `g_task_sys_cnt`.
2. Intenta leer un evento de la cola `h_sys_task_q` (llenada por `task_btn`) con `xQueueReceive(..., (TickType_t)ZERO)` (no bloqueante). Si no hay mensaje disponible (`pdFAIL`), asume `EV_SYS_NONE`.
3. Ejecuta la statechart.

### Función `task_sys_statechart` — lógica de negocio principal
Implementa un **contador de 3 estados que avanza con cada pulsación del botón** (evento `EV_SYS_ON`, es decir, cada vez que el botón pasa a presionado):

- **`ST_SYS_IDLE`** -> con `EV_SYS_ON`: pasa a `ST_SYS_ACTIVE_0` y envía `EV_SYS_ON` a `task_led` (por `h_led_task_q`).
- **`ST_SYS_ACTIVE_0`** -> con `EV_SYS_ON`: pasa a `ST_SYS_ACTIVE_1` y envía `EV_SYS_BLINK` a `task_led`.
- **`ST_SYS_ACTIVE_1`** -> con `EV_SYS_ON`: vuelve a `ST_SYS_IDLE` y envía `EV_SYS_OFF` a `task_led`.

En cualquier otro caso (evento distinto a `EV_SYS_ON`, incluido `EV_SYS_OFF` o `EV_SYS_NONE`), simplemente acumula tiempo en el estado actual (`tick += 50ms`), sin cambiar de estado.

Es decir: **cada vez que se presiona el botón, el sistema rota cíclicamente entre 3 modos** (encendido fijo -> parpadeo -> apagado -> encendido fijo -> ...), y cada transición dispara un evento hacia la tarea de LEDs.

---

## 7. `task_led_attribute.h` — Definiciones de LEDs

- **`led_id_t`**: 3 LEDs, `LED_A`, `LED_B`, `LED_C` (+ `LED_QTY`).
- **`led_ev_t`**: eventos, nuevamente **alias de los eventos del sistema**:
  ```c
  EV_LED_OFF   = EV_SYS_OFF,
  EV_LED_ON    = EV_SYS_ON,
  EV_LED_BLINK = EV_SYS_BLINK,
  EV_LED_NONE
  ```
  Mismo mecanismo de acoplamiento por valor: el evento recibido de `task_sys` se interpreta directamente como evento de LED.
- **`led_st_t`**: estados `ST_LED_OFF`, `ST_LED_ON`, `ST_LED_BLINK`.
- **`led_t`**: estructura de hardware del LED (id, puerto/pin GPIO, estado del pin).
- **`led_sc_t`**: statechart del LED — más simple que las anteriores, solo tiene `state`, `ev_in` y `tick` (no genera eventos de salida, porque es el final de la cadena).
- **`h_led_t`**: handle que agrupa el LED físico y su statechart.

---

## 8. `task_led.c` — Tarea de LEDs

### Datos internos
- `led[LED_QTY]`: configuración física de los 3 LEDs.
- `led_sc[LED_QTY]`: estado inicial de cada statechart (`ST_LED_OFF`).
- `h_led[LED_QTY]`: handles combinados. Igual que con los botones, en `app.c` solo se crea una tarea `task_led` a la que se le pasa `&h_led` (el array completo, pero interpretado como puntero al primer elemento).

### Función `task_led(void *parameters)`
Misma estructura que las tareas anteriores: cada 50 ms lee un evento no bloqueante de la cola `h_led_task_q` (o `EV_LED_NONE` si no hay nada) y ejecuta la statechart.

### Función `task_led_statechart` — control físico del LED
Tiene 3 estados agrupados en 2 bloques de manejo (`ST_LED_OFF`/`ST_LED_ON` comparten lógica, y `ST_LED_BLINK` tiene lógica propia):

- **En `ST_LED_OFF` o `ST_LED_ON`**:
  - `EV_LED_OFF` -> apaga el pin (`LED_OFF`), pasa a `ST_LED_OFF`.
  - `EV_LED_ON` -> enciende el pin (`LED_ON`), pasa a `ST_LED_ON`.
  - `EV_LED_BLINK` -> pasa a `ST_LED_BLINK`, arranca el contador en `DEL_LED_BLINK` (500 ms) y alterna el pin una vez (`HAL_GPIO_TogglePin`).
  - `EV_LED_NONE` -> no hace nada.
- **En `ST_LED_BLINK`**:
  - `EV_LED_OFF`/`EV_LED_ON` -> igual que arriba, sale del modo blink.
  - `EV_LED_BLINK` o `EV_LED_NONE` (es decir, mientras sigue en blink y no hay evento nuevo) -> decrementa el contador `tick` en 50 ms; cuando llega a 0, alterna el LED (`HAL_GPIO_TogglePin`) y reinicia el contador a 500 ms.

Esto implementa un **parpadeo con período de 500 ms**, controlado por decremento del contador `tick` en cada ciclo de 50 ms de la tarea (10 iteraciones = 500 ms).

### Observación importante — posible bug
Dentro de `task_led_statechart`, todas las operaciones sobre el LED usan la variable **global** `h_led` (el array completo, referenciado como `h_led->led->...`) en lugar del parámetro recibido **`h_led_`** (con guion bajo al final), que es el que realmente identifica *cuál* LED debe modificarse:

```c
case EV_LED_OFF:
    h_led_->led_sc->state = ST_LED_OFF;   // OK: usa el parámetro
    h_led->led->pin_state = LED_OFF;      // ← usa el global "h_led", no "h_led_"
    ...
    HAL_GPIO_WritePin(h_led->led->gpio_port, h_led->led->pin, h_led->led->pin_state);
```

Como `h_led` (global) apunta siempre al primer elemento del array (`LED_A`), el efecto práctico es que **todas las escrituras físicas de GPIO afectan siempre a `LED_A`**, sin importar qué instancia de `h_led_t` se haya pasado a la statechart. Solo el campo `led_sc->state` (el estado interno) se actualiza correctamente para el LED correspondiente. Dado que actualmente `app.c` solo crea una tarea `task_led` (pasando `&h_led`, apuntando también a `LED_A`), el bug no se manifiesta en el uso actual, pero **impediría controlar `LED_B` o `LED_C` correctamente** si se instanciara más de una tarea LED o se extendiera el diseño a manejar los 3 LEDs de forma independiente.

---

## 9. Resumen del flujo de eventos end-to-end

1. El usuario presiona el botón físico (`BTN_A`).
2. `task_btn` detecta el flanco de bajada y envía `EV_BTN_DOWN` -> cola `h_sys_task_q`.
3. `task_sys` recibe el evento (interpretado como `EV_SYS_ON` por compartir valor de enum) y avanza su statechart interna un paso (IDLE -> ACTIVE_0 -> ACTIVE_1 -> IDLE -> ...), emitiendo el evento correspondiente (`EV_SYS_ON`, `EV_SYS_BLINK` o `EV_SYS_OFF`) -> cola `h_led_task_q`.
4. `task_led` recibe el evento (interpretado como `EV_LED_ON`/`EV_LED_BLINK`/`EV_LED_OFF`) y actualiza el LED físico: encendido fijo, parpadeo a 500 ms, o apagado.
5. Al soltar el botón, `task_btn` envía `EV_BTN_UP`, que en `task_sys` no dispara ninguna transición (solo `EV_SYS_ON` la dispara), por lo que el sistema solo avanza con cada *pulsación* del botón, no con la liberación.

Este diseño en cascada de 3 statecharts + 3 tareas + 2 colas es un ejemplo didáctico clásico de **arquitectura ETS (Event-Triggered Systems)** para sistemas embebidos de tiempo real, mostrando desacoplamiento entre capas (entrada física -> lógica -> salida física) mediante colas de FreeRTOS y reutilización de valores de enum entre capas para simplificar el mapeo de eventos.

---

## 10. Active Object del subsistema de LEDs (paso 6)

Como parte del TP, el subsistema de LEDs se refactorizó para exponerse como un Active Object (AO): la tarea y la cola que antes vivían como variables globales (`task_led` + `h_led_task_q`) quedan encapsuladas detrás de una API pública de 4 funciones que funcionan como Gatekeeper.

### Estructura de datos (`task_led_attribute.h`)

El Active Object quedó **oculto dentro de `h_led_t`**: en vez de que `led_ao_t` envuelva a `h_led_t` con un puntero (como en la primera versión), ahora es al revés — `led_ao_t` solo contiene el plumbing del AO (cola, tarea, flag de inicializado, período de blink) y se embebe como un campo más de `h_led_t`, junto al hardware y la statechart. Así, quien mira `h_led_t` desde afuera del módulo no distingue "hardware" de "AO": es un único handle por LED.

```c
typedef enum {
    LED_AO_IOCTL_GET_STATE,
    LED_AO_IOCTL_SET_BLINK_PERIOD,
} led_ao_ioctl_cmd_t;

typedef struct {
    led_st_t      state;
    GPIO_PinState pin_state;
    TickType_t    tick;
} led_ao_state_t;

/* Bloque de control del AO: ya no apunta a h_led_t, se embebe adentro */
typedef struct {
    bool            initialized;    /* guarda de doble open / uso post-release */
    TaskHandle_t    task;           /* tarea interna del AO */
    QueueHandle_t   queue;          /* cola propia del AO: mailbox / almacenamiento de datos */
    TickType_t      blink_period;   /* período de blink, configurable por ioctl */
} led_ao_t;

/* Hardware + statechart + AO, todo en un único handle por LED */
typedef struct {
    led_t *     led;
    led_sc_t *  led_sc;
    led_ao_t    ao;
} h_led_t;
```

En `task_led.c` se mantiene un pool `static h_led_t h_led[LED_QTY]` (uno por `LED_A`/`LED_B`/`LED_C`), sin allocación dinámica y sin exponerse fuera del archivo — nada fuera de `task_led.c` puede tocar `h_led[]` directamente, todo pasa por las 4 funciones de la API. Cada elemento se activa recién cuando se llama a `open_led_ao()` sobre ese id, seteando `h_led[id].ao.*`.

### API pública (`task_led.h` / `task_led.c`)

- **`open_led_ao(led_id_t id)`**: valida `id` y que no esté ya abierto (`initialized == false`), crea la cola (`xQueueCreate`, largo 1, ítem `led_ev_t`) y la tarea interna del AO (`xTaskCreate`, prioridad `tskIDLE_PRIORITY+1`), y marca la instancia como `initialized`.
- **`release_led_ao(led_id_t id)`**: borra la tarea (`vTaskDelete`) y la cola (`vQueueDelete`), y limpia el flag `initialized`.
- **`send_led_ao(led_id_t id, led_ev_t ev)`**: `xQueueSend(..., portMAX_DELAY)` — envío **bloqueante** (a diferencia del `xQueueSend(..., 0)` original), garantiza la entrega del evento en vez de descartarlo si la cola estuviera llena.
- **`ioctl_led_ao(led_id_t id, led_ao_ioctl_cmd_t cmd, void *p_arg)`**: control síncrono e inmediato, sin pasar por la cola — `GET_STATE` copia el estado/pin/tick actual a `*p_arg`; `SET_BLINK_PERIOD` cambia en runtime el período de parpadeo (por defecto 500 ms, macro `DEL_LED_BLINK`).

La tarea interna del AO (`task_led`, antes la única tarea `task_led` del sistema) sigue gestionando el periférico por polling: se despierta cada 50 ms, hace `xQueueReceive` con timeout 0 sobre su propia cola (si no hay nada, asume `EV_LED_NONE`) y corre la statechart, es decir, el mecanismo de gestión del GPIO no cambió, solo cambió cómo se llega a alimentar la cola desde afuera.

### Conexionado
- `app.c`: en vez de crear la cola `h_led_task_q` y la tarea `task_led` a mano, ahora llama `open_led_ao(LED_A)`.
- `task_sys.c`: las 3 transiciones de su statechart (`ST_SYS_IDLE`->`ACTIVE_0`, `ACTIVE_0`->`ACTIVE_1`, `ACTIVE_1`->`IDLE`) llaman a `send_led_ao(LED_A, ev_out)` en vez de `xQueueSend(h_led_task_q, ...)`.

### Comportamiento observado en la placa (NUCLEO-F446RE)

Con el botón azul de usuario (`B1`, `BTN_A`) y el LED verde (`LD2`, `LED_A`):

| Pulsación | Transición en `task_sys` | Evento enviado al AO | Efecto observado en LED_A |
|---|---|---|---|
| 1ª | `ST_SYS_IDLE` -> `ST_SYS_ACTIVE_0` | `EV_SYS_ON` -> `EV_LED_ON` | LED se enciende fijo |
| 2ª | `ST_SYS_ACTIVE_0` -> `ST_SYS_ACTIVE_1` | `EV_SYS_BLINK` -> `EV_LED_BLINK` | LED empieza a titilar (período 500 ms) |
| 3ª | `ST_SYS_ACTIVE_1` -> `ST_SYS_IDLE` | `EV_SYS_OFF` -> `EV_LED_OFF` | LED se apaga, listo para repetir el ciclo |

El comportamiento observado coincide exactamente con lo esperado según las 3 statecharts encadenadas (ver sección 9), confirmando que el refactor a Active Object no rompió la lógica funcional del sistema: `task_btn` -> `task_sys` -> `send_led_ao()` -> tarea interna del AO sigue produciendo la misma secuencia ON -> BLINK -> OFF que la implementación original basada en colas globales. Además, `task_led_statechart()` ya opera únicamente sobre el `h_led_` recibido por parámetro, por lo que abrir más de una instancia del AO (`LED_B`, `LED_C`) controlaría cada LED de forma independiente sin interferir entre sí.
