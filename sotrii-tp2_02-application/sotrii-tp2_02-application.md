# Análisis del código fuente — sotrii-tp2_02-application

Aplicación FreeRTOS de tipo **ETS (Event-Triggered System)**: tres tareas encadenadas
(`task_btn` → `task_sys` → `task_led`) que se comunican mediante colas y cada una
implementa su propia máquina de estados ("statechart") ejecutada en modo *run-to-completion*.

```
Botón físico          Cola                     Cola
   (GPIO)   ──poll──▶ task_btn ──h_sys_task_q─▶ task_sys ──h_led_task_q─▶ task_led ──▶ LED (GPIO)
             cada 50ms  (debounce)   cada 50ms   (secuenciador)  cada 50ms  (driver de LED)
```

Archivos analizados:

| Archivo | Rol |
|---|---|
| `app/src/app.c` | Inicializa la app: crea colas y tareas FreeRTOS |
| `app/src/task_btn.c` | Tarea que lee el botón y antirrebota su estado |
| `app/src/task_sys.c` | Tarea "secuenciadora" del sistema (cuenta pulsaciones) |
| `app/src/task_led.c` | Tarea que maneja el LED físico |
| `app/inc/task_btn_attribute.h` | Tipos/enums/estructuras del módulo botón |
| `app/inc/task_sys_attribute.h` | Tipos/enums/estructuras del módulo sistema |
| `app/inc/task_led_attribute.h` | Tipos/enums/estructuras del módulo LED |

---

## 1. `app.c` — inicialización de la aplicación

`app_init()` (`app.c:100`) es el punto de entrada de la capa de aplicación, llamado antes de
arrancar el scheduler. Hace tres cosas:

1. **Crea las colas de comunicación entre tareas** (`app.c:122-128`):
   - `h_sys_task_q`: cola BTN → SYS, de 5 elementos, cada uno del tamaño de `sys_ev_t`.
   - `h_led_task_q`: cola SYS → LED, de **1 solo elemento**, del tamaño de `led_ev_t`.
   Ambas se validan con `configASSERT` y se registran (`vQueueAddToRegistry`) para que sean
   visibles en el visor de colas de FreeRTOS (debug con Percepio/Tracealyzer, etc.).

2. **Crea las tareas** con `xTaskCreate` (`app.c:138-190`): además de dos tareas de ejemplo
   `task_a`/`task_b` (prioridad `tskIDLE_PRIORITY+2`), crea `task_led`, `task_sys` y `task_btn`,
   todas con prioridad `tskIDLE_PRIORITY+1`. A cada una le pasa como parámetro la dirección de
   su handle de datos: `&h_led`, `&h_sys`, `&h_btn` respectivamente (definidos en cada `task_*.c`
   como variables/arreglos globales).

3. Inicializa interrupciones de la aplicación (`app_it_init()`) y el contador de ciclos
   (`cycle_counter_init()`), y loguea heap libre y mensajes de arranque.

**Detalle importante**: a `task_btn` y `task_led` se les pasa `&h_btn` y `&h_led`, que son
**arreglos** (`h_btn_t h_btn[BTN_QTY]`, `h_led_t h_led[LED_QTY]`). Al castear la dirección del
arreglo a `void*`, lo que en realidad reciben las tareas es un puntero al **primer elemento**
del arreglo (`BTN_A` / `LED_A`). Se profundiza en la sección 7.

---

## 2. Cadena de tipos compartidos (los `*_attribute.h`)

Los tres headers de atributos siguen el mismo patrón: definen los *enums* de eventos/estados
y las estructuras de cada módulo (entidad física, statechart, y "handle" de tarea que agrupa
ambas). Se incluyen en cadena: `task_led_attribute.h` incluye `task_sys_attribute.h`, que a su
vez incluye `task_btn_attribute.h`.

### `task_btn_attribute.h`
- `btn_id_t`: `BTN_A`, `BTN_B`, `BTN_QTY` — soporta hasta 2 botones.
- `btn_ev_t`: `EV_BTN_UP = 0`, `EV_BTN_DOWN = 1`.
- `btn_st_t`: `ST_BTN_UP`, `ST_BTN_DOWN`.
- `btn_t`: describe el botón físico (puerto/pin GPIO y último estado leído).
- `btn_sc_t`: estado del statechart (`state`, `ev_in`, `tick`, y además `ev_out`/`tick_out`
  para comunicar el resultado de la transición hacia afuera).
- `h_btn_t`: agrupa un `btn_t*` y un `btn_sc_t*` — es lo que recibe la tarea como parámetro.

### `task_sys_attribute.h`
- `sys_ev_t`: **encadena sus valores con los de botón**:
  `EV_SYS_OFF = EV_BTN_UP` (0), `EV_SYS_ON = EV_BTN_DOWN` (1), luego `EV_SYS_BLINK` (2),
  `EV_SYS_NONE` (3).
- `sys_st_t`: `ST_SYS_IDLE`, `ST_SYS_ACTIVE_0`, `ST_SYS_ACTIVE_1`.
- `sys_sc_t` / `h_sys_t`: mismo patrón que en botón, pero sin entidad física propia (el
  "sistema" es puramente lógico).

### `task_led_attribute.h`
- `led_id_t`: `LED_A`, `LED_B`, `LED_C`, `LED_QTY` — soporta hasta 3 LEDs.
- `led_ev_t`: **encadena con los de sistema**: `EV_LED_OFF = EV_SYS_OFF` (0),
  `EV_LED_ON = EV_SYS_ON` (1), `EV_LED_BLINK = EV_SYS_BLINK` (2), `EV_LED_NONE` (3).
- `led_st_t`: `ST_LED_OFF`, `ST_LED_ON`, `ST_LED_BLINK`.
- `led_t`, `led_sc_t`, `h_led_t`: mismo patrón.

**Por qué importa el encadenado de valores**: el evento que `task_btn` deposita en la cola es
de tipo `btn_ev_t`, pero `task_sys` lo interpreta como `sys_ev_t`; y el evento que `task_sys`
deposita en su cola de salida es `sys_ev_t`, pero `task_led` lo interpreta como `led_ev_t`. Esto
**funciona sin conversión explícita** solo porque los tres enums fueron definidos con los mismos
valores numéricos subyacentes (0, 1, 2, 3) y el compilador les da a todos el mismo tamaño
(normalmente `int`). Es un acoplamiento implícito entre módulos: si algún día se reordena un
enum, se rompe silenciosamente la comunicación entre tareas.

---

## 3. `task_btn.c` — lectura y antirrebote del botón

`task_btn(void *parameters)` (`task_btn.c:79`) es un bucle infinito que cada **50 ms**
(`vTaskDelay(TASK_BTN_DEL_MAX)`):

1. Lee el pin físico con `HAL_GPIO_ReadPin` y lo traduce a un evento de entrada:
   `EV_BTN_DOWN` si está presionado, `EV_BTN_UP` si no.
2. Ejecuta `task_btn_statechart()`, una máquina de 2 estados (`ST_BTN_UP` / `ST_BTN_DOWN`):
   - Mientras el evento de entrada coincide con el estado actual, sólo acumula tiempo
     (`tick += DEL_BTN_MIN`), es decir, cuenta cuánto tiempo lleva el botón estable en ese
     estado — esto es en sí mismo el **antirrebote**, ya que sólo se actúa en el flanco.
   - Cuando detecta el evento contrario (flanco), cambia de estado, guarda cuánto duró el
     estado anterior en `tick_out`, resetea `tick`, arma `ev_out` y lo **envía a
     `h_sys_task_q`** con `xQueueSend(..., ZERO)` (no bloqueante).

En resumen: por cada flanco de botón (presión o liberación) se publica exactamente un evento
`EV_BTN_DOWN` o `EV_BTN_UP` hacia `task_sys`.

---

## 4. `task_sys.c` — secuenciador del sistema

`task_sys(void *parameters)` (`task_sys.c:75`) también corre cada 50 ms:

1. Intenta leer de `h_sys_task_q` sin bloquear (`xQueueReceive(..., ZERO)`). Si no hay dato
   nuevo, fuerza `ev_in = EV_SYS_NONE`.
2. Ejecuta `task_sys_statechart()`, un ciclo de 3 estados que sólo avanza con `EV_SYS_ON`
   (que numéricamente es el mismo valor que `EV_BTN_DOWN`, o sea "botón presionado"):

   ```
   ST_SYS_IDLE --EV_SYS_ON--> ST_SYS_ACTIVE_0 --EV_SYS_ON--> ST_SYS_ACTIVE_1 --EV_SYS_ON--> ST_SYS_IDLE
        │ envía EV_SYS_ON           │ envía EV_SYS_BLINK          │ envía EV_SYS_OFF
        ▼                           ▼                              ▼
    h_led_task_q                h_led_task_q                   h_led_task_q
   ```

   Es decir, cada vez que se detecta una pulsación del botón, `task_sys` rota entre tres
   estados y en cada transición publica en `h_led_task_q` la orden correspondiente para el LED:
   encender fijo, luego parpadear, luego apagar, y así cíclicamente. Cualquier evento distinto
   de `EV_SYS_ON` (incluido `EV_SYS_NONE` o `EV_SYS_OFF`) sólo acumula `tick` sin cambiar de
   estado ni publicar nada.

---

## 5. `task_led.c` — driver del LED

`task_led(void *parameters)` (`task_led.c:83`), también con período de 50 ms:

1. Lee `h_led_task_q` sin bloquear; si está vacía, usa `EV_LED_NONE`.
2. Ejecuta `task_led_statechart()`, con 3 estados (`ST_LED_OFF`, `ST_LED_ON`, `ST_LED_BLINK`):
   - Desde `OFF` u `ON`: ante `EV_LED_OFF`/`EV_LED_ON` escribe el pin fijo con
     `HAL_GPIO_WritePin`; ante `EV_LED_BLINK` pasa a modo parpadeo, arrancando el contador de
     tiempo en `DEL_LED_BLINK` (500 ms) y alternando el pin una vez con `HAL_GPIO_TogglePin`.
   - Desde `BLINK`: si llega `EV_LED_OFF`/`EV_LED_ON` sale del parpadeo hacia un estado fijo;
     si llega `EV_LED_BLINK` o `EV_LED_NONE` (es decir, mientras sigue en modo blink o no hay
     evento nuevo), descuenta `tick -= DEL_LED_MIN` (50 ms) en cada pasada y, al llegar a cero,
     alterna el pin y reinicia el contador a 500 ms.

   Este último mecanismo es, en esencia, un **timer de software implementado por polling**: en
   vez de usar un `xTimer` de FreeRTOS o bloquear la tarea 500 ms, se sigue muestreando la cola
   cada 50 ms y se lleva la cuenta manualmente, de forma que un cambio de evento (por ejemplo,
   apagar el LED) se atiende con una latencia máxima de 50 ms en vez de hasta 500 ms.

---

## 6. Flujo completo de un caso de uso

1. El usuario presiona el botón físico (pin `B1` del Nucleo, ver `board.h:69-72`).
2. `task_btn` detecta el flanco en ≤50 ms, cambia a `ST_BTN_DOWN` y envía `EV_BTN_DOWN` a
   `h_sys_task_q`.
3. `task_sys` lo recibe en ≤50 ms, avanza de `ST_SYS_IDLE` a `ST_SYS_ACTIVE_0` y envía
   `EV_SYS_ON` a `h_led_task_q`.
4. `task_led` lo recibe en ≤50 ms y enciende el LED en forma fija (`ST_LED_ON`).
5. Si el usuario vuelve a presionar el botón, `task_sys` pasa a `ST_SYS_ACTIVE_1` y ordena
   `EV_SYS_BLINK`: el LED empieza a parpadear cada 500 ms.
6. Una tercera pulsación hace que `task_sys` vuelva a `ST_SYS_IDLE` y ordene `EV_SYS_OFF`: el
   LED se apaga y el ciclo puede repetirse indefinidamente.

Las liberaciones del botón (`EV_BTN_UP`) también se propagan, pero como no son `EV_SYS_ON`,
`task_sys` sólo las descarta acumulando `tick` — el sistema reacciona exclusivamente al flanco
de "botón presionado".

---

## 7. Observaciones de diseño (particularidades y posibles limitaciones)

- **Sólo se instancia una tarea por módulo, aunque los datos soportan varias.** `task_btn_attribute.h`
  define `BTN_QTY = 2` (`BTN_A`, `BTN_B`) y `task_led_attribute.h` define `LED_QTY = 3`
  (`LED_A`, `LED_B`, `LED_C`), con arreglos globales `h_btn[]` y `h_led[]` para cada instancia.
  Sin embargo, `app_init()` crea **una sola** `task_btn` y **una sola** `task_led`, pasándoles
  `&h_btn` y `&h_led` — que, al decaer el arreglo a puntero, equivalen a `&h_btn[BTN_A]` y
  `&h_led[LED_A]`. En la práctica sólo se manejan el botón A y el LED A; las entradas `BTN_B`,
  `LED_B` y `LED_C` quedan definidas en memoria pero ninguna tarea las procesa. Es un diseño
  preparado para escalar a múltiples instancias (por ejemplo lanzando `task_led` tres veces,
  una por LED) pero que hoy sólo usa la primera de cada arreglo.

- **En `task_led_statechart()` se usa el arreglo global `h_led` en lugar del parámetro `h_led_`**
  (por ejemplo `task_led.c:125,128,135...`: `h_led->led->pin_state = ...` en vez de
  `h_led_->led->pin_state = ...`). Como sólo existe una tarea LED y siempre apunta a
  `h_led[LED_A]`, el resultado numérico coincide con usar el parámetro correctamente y no se
  manifiesta como bug hoy — pero es una inconsistencia de nombres (`h_led` vs `h_led_`) que
  rompería el aislamiento si en el futuro se lanzaran varias tareas `task_led` (todas
  terminarían escribiendo el pin de `LED_A`).

- **Acoplamiento de eventos vía valores de enum compartidos.** Como se explicó en la sección 2,
  `btn_ev_t`, `sys_ev_t` y `led_ev_t` comparten valores numéricos a propósito para que el mismo
  entero viaje sin traducción a través de las tres colas. Es eficiente pero frágil: no hay
  chequeo de tipos entre el productor y el consumidor de cada cola (`xQueueSend`/`xQueueReceive`
  operan sobre `void*`), así que cualquier reordenamiento de un enum rompe la cadena en
  silencio.

- **Los campos `ev_out`/`tick_out` de `btn_sc_t` y `sys_sc_t`** se calculan pero `tick_out`
  nunca se usa aguas abajo (no se envía por la cola ni se loguea); posiblemente pensado para
  medir cuánto duró el estado anterior (tiempo de rebote o de pulsación) con fines de
  diagnóstico, pero no está conectado a ninguna otra parte del código analizado.

- **Todas las tareas comparten el mismo período de sondeo (50 ms)** y usan colas con timeout
  cero (no bloqueante) tanto para enviar como para recibir. Esto simplifica el análisis
  temporal (todo es determinístico y en "lockstep" cada 50 ms) pero implica que el sistema es
  puramente por *polling*: ninguna tarea se bloquea esperando datos en la cola, por lo que
  siempre consume su *slice* de CPU aunque no haya eventos, y la latencia extremo a extremo de
  un evento (botón → LED) puede ser de hasta ~150 ms (3 tareas × 50 ms) en el peor caso.

- **La cola `h_led_task_q` tiene capacidad para un solo elemento** (`QUEUE_LENGTH__ = 1` en
  `app.c:67`), mientras que `h_sys_task_q` admite 5. Dado que `task_sys` envía a lo sumo un
  evento por ciclo de 50 ms y `task_led` lo consume en el ciclo siguiente, un elemento alcanza
  en este diseño, pero deja poco margen si `task_led` se demorara.
