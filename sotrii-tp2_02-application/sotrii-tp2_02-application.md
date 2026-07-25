# Análisis del código fuente — sotrii-tp2_02-application

Aplicación FreeRTOS de tipo ETS (Event-Triggered System): tres tareas encadenadas, `task_btn`,
`task_sys` y `task_led`, que se comunican mediante colas y cada una implementa su propia
máquina de estados (statechart) ejecutada en modo run-to-completion.

El botón físico se lee por polling en `task_btn`, que manda eventos a `task_sys`, y esta a su
vez le manda órdenes a `task_led` para prender, apagar o hacer parpadear el LED. Las tres
tareas corren cada 50 ms.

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

1. Crea las colas de comunicación entre tareas (`app.c:122-128`): `h_sys_task_q`, cola BTN a
   SYS de 5 elementos del tamaño de `sys_ev_t`; y `h_led_task_q`, cola SYS a LED de un solo
   elemento del tamaño de `led_ev_t`. Ambas se validan con `configASSERT` y se registran con
   `vQueueAddToRegistry` para que sean visibles en el visor de colas de FreeRTOS (debug con
   Percepio/Tracealyzer, etc).

2. Crea las tareas con `xTaskCreate` (`app.c:138-190`): además de dos tareas de ejemplo
   `task_a`/`task_b` (prioridad `tskIDLE_PRIORITY+2`), crea `task_led`, `task_sys` y `task_btn`,
   todas con prioridad `tskIDLE_PRIORITY+1`. A cada una le pasa como parámetro la dirección de
   su handle de datos: `&h_led`, `&h_sys`, `&h_btn` respectivamente, definidos en cada
   `task_*.c` como variables/arreglos globales.

3. Inicializa interrupciones de la aplicación (`app_it_init()`) y el contador de ciclos
   (`cycle_counter_init()`), y loguea heap libre y mensajes de arranque.

Un detalle importante: a `task_btn` y `task_led` se les pasa `&h_btn` y `&h_led`, que son
arreglos (`h_btn_t h_btn[BTN_QTY]`, `h_led_t h_led[LED_QTY]`). Al castear la dirección del
arreglo a `void*`, lo que en realidad reciben las tareas es un puntero al primer elemento del
arreglo (`BTN_A` / `LED_A`). Se profundiza en la sección 7.

---

## 2. Cadena de tipos compartidos (los `*_attribute.h`)

Los tres headers de atributos siguen el mismo patrón: definen los enums de eventos/estados y
las estructuras de cada módulo (entidad física, statechart, y "handle" de tarea que agrupa
ambas). Se incluyen en cadena: `task_led_attribute.h` incluye `task_sys_attribute.h`, que a su
vez incluye `task_btn_attribute.h`.

### `task_btn_attribute.h`
- `btn_id_t`: `BTN_A`, `BTN_B`, `BTN_QTY`, soporta hasta 2 botones.
- `btn_ev_t`: `EV_BTN_UP = 0`, `EV_BTN_DOWN = 1`.
- `btn_st_t`: `ST_BTN_UP`, `ST_BTN_DOWN`.
- `btn_t`: describe el botón físico (puerto/pin GPIO y último estado leído).
- `btn_sc_t`: estado del statechart (`state`, `ev_in`, `tick`, y además `ev_out`/`tick_out`
  para comunicar el resultado de la transición hacia afuera).
- `h_btn_t`: agrupa un `btn_t*` y un `btn_sc_t*`, es lo que recibe la tarea como parámetro.

### `task_sys_attribute.h`
- `sys_ev_t` encadena sus valores con los de botón: `EV_SYS_OFF = EV_BTN_UP` (0),
  `EV_SYS_ON = EV_BTN_DOWN` (1), luego `EV_SYS_BLINK` (2), `EV_SYS_NONE` (3).
- `sys_st_t`: `ST_SYS_IDLE`, `ST_SYS_ACTIVE_0`, `ST_SYS_ACTIVE_1`.
- `sys_sc_t` / `h_sys_t`: mismo patrón que en botón, pero sin entidad física propia, el
  "sistema" es puramente lógico.

### `task_led_attribute.h`
- `led_id_t`: `LED_A`, `LED_B`, `LED_C`, `LED_QTY`, soporta hasta 3 LEDs.
- `led_ev_t` encadena con los de sistema: `EV_LED_OFF = EV_SYS_OFF` (0), `EV_LED_ON = EV_SYS_ON`
  (1), `EV_LED_BLINK = EV_SYS_BLINK` (2), `EV_LED_NONE` (3).
- `led_st_t`: `ST_LED_OFF`, `ST_LED_ON`, `ST_LED_BLINK`.
- `led_t`, `led_sc_t`, `h_led_t`: mismo patrón.

Por qué importa este encadenado de valores: el evento que `task_btn` deposita en la cola es de
tipo `btn_ev_t`, pero `task_sys` lo interpreta como `sys_ev_t`; y el evento que `task_sys`
deposita en su cola de salida es `sys_ev_t`, pero `task_led` lo interpreta como `led_ev_t`. Esto
funciona sin conversión explícita solo porque los tres enums fueron definidos con los mismos
valores numéricos subyacentes (0, 1, 2, 3) y el compilador les da a todos el mismo tamaño
(normalmente `int`). Es un acoplamiento implícito entre módulos: si algún día se reordena un
enum, se rompe silenciosamente la comunicación entre tareas.

---

## 3. `task_btn.c` — lectura y antirrebote del botón

`task_btn(void *parameters)` (`task_btn.c:79`) es un bucle infinito que cada 50 ms
(`vTaskDelay(TASK_BTN_DEL_MAX)`) hace lo siguiente:

1. Lee el pin físico con `HAL_GPIO_ReadPin` y lo traduce a un evento de entrada: `EV_BTN_DOWN`
   si está presionado, `EV_BTN_UP` si no.
2. Ejecuta `task_btn_statechart()`, una máquina de 2 estados (`ST_BTN_UP` / `ST_BTN_DOWN`).
   Mientras el evento de entrada coincide con el estado actual, solo acumula tiempo
   (`tick += DEL_BTN_MIN`), es decir cuenta cuánto tiempo lleva el botón estable en ese estado;
   esto es en sí mismo el antirrebote, ya que solo se actúa en el flanco. Cuando detecta el
   evento contrario (flanco), cambia de estado, guarda cuánto duró el estado anterior en
   `tick_out`, resetea `tick`, arma `ev_out` y lo envía a `h_sys_task_q` con
   `xQueueSend(..., ZERO)` (no bloqueante).

Por cada flanco de botón (presión o liberación) se publica exactamente un evento `EV_BTN_DOWN`
o `EV_BTN_UP` hacia `task_sys`.

---

## 4. `task_sys.c` — secuenciador del sistema

`task_sys(void *parameters)` (`task_sys.c:75`) también corre cada 50 ms:

1. Intenta leer de `h_sys_task_q` sin bloquear (`xQueueReceive(..., ZERO)`). Si no hay dato
   nuevo, fuerza `ev_in = EV_SYS_NONE`.
2. Ejecuta `task_sys_statechart()`, un ciclo de 3 estados que solo avanza con `EV_SYS_ON` (que
   numéricamente es el mismo valor que `EV_BTN_DOWN`, es decir "botón presionado"):

   | Transición | Dispara con | Orden enviada a `h_led_task_q` |
   |---|---|---|
   | de IDLE a ACTIVE_0 | EV_SYS_ON | EV_SYS_ON (encender fijo) |
   | de ACTIVE_0 a ACTIVE_1 | EV_SYS_ON | EV_SYS_BLINK (parpadear) |
   | de ACTIVE_1 a IDLE | EV_SYS_ON | EV_SYS_OFF (apagar) |

   Cada vez que se detecta una pulsación del botón, `task_sys` rota entre estos tres estados y
   en cada transición publica en `h_led_task_q` la orden correspondiente. Cualquier evento
   distinto de `EV_SYS_ON` (incluido `EV_SYS_NONE` o `EV_SYS_OFF`) solo acumula `tick` sin
   cambiar de estado ni publicar nada.

---

## 5. `task_led.c` — driver del LED

`task_led(void *parameters)` (`task_led.c:83`), también con período de 50 ms:

1. Lee `h_led_task_q` sin bloquear; si está vacía, usa `EV_LED_NONE`.
2. Ejecuta `task_led_statechart()`, con 3 estados (`ST_LED_OFF`, `ST_LED_ON`, `ST_LED_BLINK`).
   Desde `OFF` u `ON`: ante `EV_LED_OFF`/`EV_LED_ON` escribe el pin fijo con
   `HAL_GPIO_WritePin`; ante `EV_LED_BLINK` pasa a modo parpadeo, arrancando el contador de
   tiempo en `DEL_LED_BLINK` (500 ms) y alternando el pin una vez con `HAL_GPIO_TogglePin`.
   Desde `BLINK`: si llega `EV_LED_OFF`/`EV_LED_ON` sale del parpadeo hacia un estado fijo; si
   llega `EV_LED_BLINK` o `EV_LED_NONE` (es decir, mientras sigue en modo blink o no hay evento
   nuevo), descuenta `tick -= DEL_LED_MIN` (50 ms) en cada pasada y, al llegar a cero, alterna
   el pin y reinicia el contador a 500 ms.

Este último mecanismo es, en esencia, un timer de software implementado por polling: en vez de
usar un `xTimer` de FreeRTOS o bloquear la tarea 500 ms, se sigue muestreando la cola cada 50 ms
y se lleva la cuenta manualmente, de forma que un cambio de evento (por ejemplo, apagar el LED)
se atiende con una latencia máxima de 50 ms en vez de hasta 500 ms.

---

## 6. Flujo completo de un caso de uso

1. El usuario presiona el botón físico (pin `B1` del Nucleo, ver `board.h:69-72`).
2. `task_btn` detecta el flanco en 50 ms o menos, cambia a `ST_BTN_DOWN` y envía `EV_BTN_DOWN`
   a `h_sys_task_q`.
3. `task_sys` lo recibe en 50 ms o menos, avanza de `ST_SYS_IDLE` a `ST_SYS_ACTIVE_0` y envía
   `EV_SYS_ON` a `h_led_task_q`.
4. `task_led` lo recibe en 50 ms o menos y enciende el LED en forma fija (`ST_LED_ON`).
5. Si el usuario vuelve a presionar el botón, `task_sys` pasa a `ST_SYS_ACTIVE_1` y ordena
   `EV_SYS_BLINK`: el LED empieza a parpadear cada 500 ms.
6. Una tercera pulsación hace que `task_sys` vuelva a `ST_SYS_IDLE` y ordene `EV_SYS_OFF`: el
   LED se apaga y el ciclo puede repetirse indefinidamente.

Las liberaciones del botón (`EV_BTN_UP`) también se propagan, pero como no son `EV_SYS_ON`,
`task_sys` solo las descarta acumulando `tick`, el sistema reacciona exclusivamente al flanco
de "botón presionado".

---

## 7. Observaciones de diseño (particularidades y posibles limitaciones)

Solo se instancia una tarea por módulo, aunque los datos soportan varias. `task_btn_attribute.h`
define `BTN_QTY = 2` (`BTN_A`, `BTN_B`) y `task_led_attribute.h` define `LED_QTY = 3` (`LED_A`,
`LED_B`, `LED_C`), con arreglos globales `h_btn[]` y `h_led[]` para cada instancia. Sin embargo,
`app_init()` crea una sola `task_btn` y una sola `task_led`, pasándoles `&h_btn` y `&h_led`, que
al decaer el arreglo a puntero equivalen a `&h_btn[BTN_A]` y `&h_led[LED_A]`. En la práctica solo
se manejan el botón A y el LED A; las entradas `BTN_B`, `LED_B` y `LED_C` quedan definidas en
memoria pero ninguna tarea las procesa. Es un diseño preparado para escalar a múltiples
instancias (por ejemplo lanzando `task_led` tres veces, una por LED) pero que en esta versión
solo usa la primera de cada arreglo.

En `task_led_statechart()` se usa el arreglo global `h_led` en lugar del parámetro `h_led_`
(por ejemplo `task_led.c:125,128,135...`: `h_led->led->pin_state = ...` en vez de
`h_led_->led->pin_state = ...`). Como solo existe una tarea LED y siempre apunta a
`h_led[LED_A]`, el resultado numérico coincide con usar el parámetro correctamente y no se
manifiesta como bug hoy, pero es una inconsistencia de nombres (`h_led` vs `h_led_`) que
rompería el aislamiento si en el futuro se lanzaran varias tareas `task_led` (todas terminarían
escribiendo el pin de `LED_A`).

Hay un acoplamiento de eventos vía valores de enum compartidos. Como se explicó en la sección 2,
`btn_ev_t`, `sys_ev_t` y `led_ev_t` comparten valores numéricos a propósito para que el mismo
entero viaje sin traducción a través de las tres colas. Es eficiente pero frágil: no hay chequeo
de tipos entre el productor y el consumidor de cada cola (`xQueueSend`/`xQueueReceive` operan
sobre `void*`), así que cualquier reordenamiento de un enum rompe la cadena en silencio.

Los campos `ev_out`/`tick_out` de `btn_sc_t` y `sys_sc_t` se calculan pero `tick_out` no se
usaba aguas abajo en el diseño original (no se enviaba por la cola ni se logueaba). Estaba
pensado, aparentemente, para medir cuánto duró el estado anterior con fines de diagnóstico; la
sección 8 muestra cómo terminó usándose en la práctica.

Todas las tareas comparten el mismo período de sondeo (50 ms) y usan colas con timeout cero (no
bloqueante) tanto para enviar como para recibir. Esto simplifica el análisis temporal, todo es
determinístico y va en lockstep cada 50 ms, pero implica que el sistema es puramente por
polling: ninguna tarea se bloquea esperando datos en la cola, por lo que siempre consume su
slice de CPU aunque no haya eventos, y la latencia extremo a extremo de un evento (botón a LED)
puede ser de hasta unos 150 ms (3 tareas por 50 ms) en el peor caso.

La cola `h_led_task_q` tiene capacidad para un solo elemento (`QUEUE_LENGTH__ = 1` en
`app.c:67`), mientras que `h_sys_task_q` admite 5. Dado que `task_sys` envía a lo sumo un
evento por ciclo de 50 ms y `task_led` lo consume en el ciclo siguiente, un elemento alcanza en
este diseño, pero deja poco margen si `task_led` se demorara.

---

## 8. Active Objects (ejercicio 2): de colas globales a objetos activos

Las secciones 1 a 7 describen el diseño original del TP, donde `app_init()` creaba
explícitamente las colas `h_sys_task_q` y `h_led_task_q` y cada tarea las leía o escribía en
forma directa. A partir de acá se documenta la evolución hacia el patrón Active Object (AO):
primero se aplicó a `task_led`, y en esta sesión se replicó el mismo patrón para `task_sys`.
Con esto cada módulo pasa a poseer su propia tarea y su propia cola, ocultas detrás de una
interfaz pública; las colas globales originales quedan sin uso (ver 8.5).

### 8.1 Qué es un Active Object acá

Cada módulo (LED, SYS) encapsula su tarea FreeRTOS propia (antes creada centralizadamente en
`app_init()`, ahora la crea el propio módulo), su cola propia de eventos de entrada (antes una
cola global compartida, creada también en `app_init()`), y un control block (`led_ao_t` /
`sys_ao_t`) con el estado del AO: si está inicializado, el handle de la tarea, el handle de la
cola.

Cada módulo expone una interfaz uniforme de 4 funciones en `task_*_interface.h`. `open_*_ao`
crea la cola y la tarea, equivalente a lo que antes hacía `app_init()` con
`xQueueCreate`/`xTaskCreate`. `release_*_ao` destruye la tarea y la cola. `send_*_ao` encola un
evento para que el AO lo procese, en reemplazo del `xQueueSend` directo que antes hacía
cualquier tarea sobre la cola global. Y `ioctl_*_ao` consulta o configura el AO desde afuera sin
tocar sus datos internos directamente, por ejemplo para leer el estado actual.

El resto de la aplicación deja de conocer que existen colas o tareas: solo llama a estas 4
funciones. `task_led.h`/`task_sys.h` ya no exponen ni la cola, ni el handle de tarea, ni la
estructura de datos (`h_led`/`h_sys` pasan a ser internos de cada `.c`), solo declaran la
función `task_led`/`task_sys` (la que corre el bucle infinito), de uso interno: la necesita
`open_*_ao` para el `xTaskCreate`.

### 8.2 AO de LED (`task_led_attribute.h` / `task_led_interface.h` / `task_led.c`)

Soporta múltiples instancias: `led_ao_t led_ao[LED_QTY]`, hay un AO con su propia cola y tarea
por cada LED (`LED_A`, `LED_B`, `LED_C`). Por eso su interfaz sí recibe `led_id_t id` en las 4
funciones. `led_ao_t` incluye `initialized`, `task`, `queue`, y además `blink_period`, el
período de parpadeo, ahora configurable en caliente vía
`ioctl_led_ao(LED_AO_IOCTL_SET_BLINK_PERIOD, ...)` (antes era la constante fija
`DEL_LED_BLINK`). `h_led_t` suma un tercer campo, `led_ao_t * ao`, además de `led`/`led_sc` que
ya existían.

`app_init()` (`app.c:154-159`) reemplaza la vieja creación manual de la tarea LED por tres
llamadas: `open_led_ao(LED_A)`, `open_led_ao(LED_B)`, `open_led_ao(LED_C)`.

`ioctl_led_ao(LED_AO_IOCTL_GET_STATE, ...)` devuelve `led_ao_state_t {state, pin_state, tick}`,
la única forma de inspeccionar el estado de un LED desde afuera hoy, ya que `h_led` dejó de ser
visible fuera de `task_led.c`.

### 8.3 AO de SYS (`task_sys_attribute.h` / `task_sys_interface.h` / `task_sys.c`)

A diferencia de LED, SYS es un singleton (no hay múltiples "sistemas"), así que su interfaz no
recibe id:

```c
extern BaseType_t open_sys_ao(void);
extern BaseType_t release_sys_ao(void);
extern BaseType_t send_sys_ao(sys_ev_t ev, TickType_t tick);
```

`sys_ao_t` es el control block del AO, referenciado por puntero desde `h_sys_t`:

```c
typedef struct {
	bool 			initialized;
	TaskHandle_t 	ao_task;
	QueueHandle_t	ao_queue;
	sys_ao_evt_t	ao_evt;   // buffer del último mensaje recibido
} sys_ao_t;
```

A diferencia del mensaje de LED (un `led_ev_t` "pelado"), el mensaje que viaja por la cola de
SYS es un struct compuesto, `sys_ao_evt_t`:

```c
typedef struct {
	sys_ev_t   event_type;
	TickType_t tick;
} sys_ao_evt_t;
```

Esto es porque el enunciado pide explícitamente que el AO reciba evento y tiempo juntos. Ese
tiempo es la duración (en ticks) que el botón estuvo en su estado anterior antes de generar el
evento, el valor que `task_btn_statechart()` ya calculaba en `tick_out` (`task_btn.c:126,144`)
pero que en el diseño original nunca se enviaba a ningún lado. Ahora se usa así:

```c
// task_btn.c:129,147
send_sys_ao(h_btn_->btn_sc->ev_out, h_btn_->btn_sc->tick_out);
```

`open_sys_ao()` crea la cola (`SYS_AO_QUEUE_LEN` mensajes de `sys_ao_evt_t`) y la tarea
`task_sys`, mismo patrón que `open_led_ao` pero sin loop de instancias, ya que solo hay una.
`app_init()` (`app.c:163-165`) llama `open_sys_ao()` en el lugar donde antes había un
`xTaskCreate(task_sys, ...)` manual.

Dentro de `task_sys()`, la recepción de la cola llena el buffer `ao_evt` y separa sus dos
campos hacia la statechart:

```c
if (pdFAIL == xQueueReceive(h_sys.sys_ao->ao_queue, (void *)&h_sys.sys_ao->ao_evt, (TickType_t)ZERO))
{
	p_h_sys->sys_sc->ev_in = EV_SYS_NONE;
}
else
{
	p_h_sys->sys_sc->ev_in   = h_sys.sys_ao->ao_evt.event_type;
	p_h_sys->sys_sc->tick_in = h_sys.sys_ao->ao_evt.tick;
}
```

`sys_sc_t` suma un campo nuevo, `tick_in`, dedicado exclusivamente a este propósito. Se optó
por un campo nuevo en vez de reutilizar el ya existente `tick_out` (que conserva su significado
original, duración del estado de SYS recién abandonado, sin uso hoy igual que antes de este
ejercicio) para no mezclar dos significados distintos bajo un mismo nombre.

`tick_in` solo se consume dentro de la rama que efectivamente dispara una transición
(`EV_SYS_ON`), no ante cualquier evento recibido:

```c
case ST_SYS_IDLE:
	if (EV_SYS_ON == h_sys_->sys_sc->ev_in)
	{
		h_sys_->sys_sc->state = ST_SYS_ACTIVE_0;
		h_sys_->sys_sc->tick = h_sys_->sys_sc->tick_in;   // antes: tick = ZERO
		h_sys_->sys_sc->ev_out = EV_SYS_ON;
		send_led_ao(LED_B, h_sys_->sys_sc->ev_out);
	}
	else
	{
		h_sys_->sys_sc->tick += DEL_SYS_MIN;   // sin cambios: sigue acumulando mientras espera
	}
	break;
```

### 8.4 Flujo end-to-end con Active Objects

El camino sigue siendo el mismo que en la sección 6, solo que ahora cada tramo usa la cola
propia de un AO en vez de una cola global. `task_btn` detecta el flanco del botón y llama
`send_sys_ao(ev, tick_out)`, que encola el mensaje en la cola propia del AO de SYS. `task_sys`
la sondea cada 50 ms, corre su statechart y, si corresponde, llama `send_led_ao(LED_B, ev)`,
que encola en la cola propia del AO de ese LED. `task_led` la sondea cada 50 ms y actualiza el
pin físico.

Ya no queda ninguna cola global creada por `app_init()` que las tareas lean o escriban entre sí
de forma directa: `h_led_task_q` (LED) y `h_sys_task_q` (SYS) quedan reemplazadas por las colas
internas de cada AO.

### 8.5 Cabo suelto: `app.c` / `app.h` sin terminar de limpiar

`app.c` y `app.h` todavía declaran y crean `h_sys_task_q` (`app.c:83,119-121`) y los handles
`h_task_sys`/`h_task_led` (`app.c:93-94`), heredados del diseño anterior a los AO. Ya nadie los
lee ni los usa, ni `task_btn` ni `task_sys` los tocan desde que se movieron a `send_sys_ao`/
`open_sys_ao`, así que quedaron como código muerto. No rompen la compilación ni el
funcionamiento, pero podrían eliminarse en una limpieza posterior junto con
`#define QUEUE_LENGTH_`/`QUEUE_ITEM_SIZE_` (`app.c:64-65`), que tampoco se usan para nada más.
