# SOTR II - TP 2 - Ejercicio 03

Este proyecto parte del estado final de `sotrii-tp2_02-application`, donde `task_led` y
`task_sys` ya son Active Objects (ver `sotrii-tp2_02-application.md`, sección 8). El objetivo de
este ejercicio es aplicar el mismo patrón a `task_btn`, así los tres módulos (BTN, SYS, LED)
quedan encapsulados de la misma forma.

## Decisiones tomadas

BTN admite múltiples instancias, igual que LED. `task_btn_attribute.h` ya definía `BTN_QTY = 2`
(`BTN_A`, `BTN_B`) con pines reales para ambos en `board.h`, así que la interfaz de su AO recibe
`btn_id_t id`, igual que la de LED, y a diferencia de la de SYS (que es singleton y no recibe
id).

El mensaje que viaja por la cola del AO lleva evento y tiempo juntos, `{event_type, tick}`,
mismo criterio que se usó para `sys_ao_evt_t` en el ejercicio anterior.

`task_btn` sigue leyendo el pin físico por polling cada 50 ms, sin cambios en esa parte. La
conversión a AO es puramente para el encapsulamiento de las colas/tareas: pasa a tener su
propia cola y su propia tarea creadas por `open_btn_ao`, y su handle de datos deja de ser
visible fuera de `task_btn.c`. Por ahora nadie llama a `send_btn_ao`: la función queda
declarada en la interfaz, lista para un futuro productor externo (por ejemplo una interrupción de GPIO),
pero el bucle de `task_btn` no consume su propia cola todavía. Se decidió así explícitamente en vez de cablear ya una ISR,
para no ampliar el alcance del ejercicio.

## Tipos nuevos en `task_btn_attribute.h`

```c
typedef struct
{
	btn_ev_t	event_type;
	TickType_t	tick;
} btn_ao_evt_t;

typedef enum {
	BTN_AO_IOCTL_GET_STATE,
} btn_ao_ioctl_cmd_t;

typedef struct {
	btn_st_t		state;
	GPIO_PinState	pin_state;
	TickType_t		tick;
} btn_ao_state_t;

typedef struct {
	bool			initialized;
	TaskHandle_t	task;
	QueueHandle_t	queue;
} btn_ao_t;
```

`h_btn_t` suma un tercer campo, `btn_ao_t * ao`, además de `btn`/`btn_sc` que ya existían. Es el
mismo esqueleto que `led_ao_t`/`h_led_t` en `task_led_attribute.h`.

## Interfaz nueva: `task_btn_interface.h`

```c
extern BaseType_t open_btn_ao(btn_id_t id);
extern BaseType_t release_btn_ao(btn_id_t id);
extern BaseType_t send_btn_ao(btn_id_t id, btn_ev_t ev, TickType_t tick);
```

`open_btn_ao` y `release_btn_ao` siguen exactamente el mismo cuerpo que sus
equivalentes de LED (`open_led_ao`, `release_led_ao`, `ioctl_led_ao` en `task_led.c`), cambiando
`led`/`LED` por `btn`/`BTN`. `ioctl_btn_ao(BTN_AO_IOCTL_GET_STATE, ...)` devuelve
`btn_ao_state_t {state, pin_state, tick}`, la forma de consultar el estado de un botón desde
afuera una vez que `h_btn` deja de ser visible fuera de `task_btn.c`.

## Cambios en `task_btn.c`

Se agrega `btn_ao_t btn_ao[BTN_QTY]` y el tercer puntero en cada elemento de `h_btn`.
Las cuatro funciones de la interfaz se agregan siguiendo el patrón de `task_led.c`.
El cuerpo de `task_btn()` y de `task_btn_statechart()` no cambia: sigue leyendo `HAL_GPIO_ReadPin`,
corriendo el debounce, y llamando `send_sys_ao(ev_out, tick_out)` en cada flanco, exactamente como en `sotrii-tp2_02-application`.

## Cambios en `app.c` / `app.h`

`app_init()` reemplaza el `xTaskCreate(task_btn, ...)` manual por `open_btn_ao(BTN_B)`,
manteniendo el comportamiento actual: sigue corriendo una sola instancia, la misma que ya
estaba activa (`BTN_B`). `BTN_A` queda definido pero sin una tarea propia, igual que antes de
este ejercicio.
