# SOTR II - TP 2 - Ejercicio 04

Este proyecto parte del estado final de `sotrii-tp2_03-application`, donde ya existen los
Active Objects de BTN, SYS y LED. El objetivo de este ejercicio es cambiar el comportamiento de
`task_sys` para que ambos botones (`BTN_A` y `BTN_B`) queden activos y controlen, cada uno con
su propia lógica, un LED que titila y un tercer LED (`LED_C`) que comparten.

Este documento describe el diseño acordado.
conversación; la implementación queda a cargo del usuario.

## Enunciado

Estado estable: `LED_A` y `LED_B` encendidos, `LED_C` apagado.

Al oprimir brevemente `BTN_A`: `LED_A` titila y `LED_C` se enciende por un tiempo de operación
`T_A = 5` segundos. Al oprimir prolongadamente `BTN_A`: se redefine `T_A` con el tiempo que
estuvo presionado.

Lo mismo para `BTN_B`, con `LED_B` en lugar de `LED_A` y `T_B = 10` segundos por defecto.

## Decisiones tomadas

El umbral entre pulsación breve y prolongada es 2 segundos (`SYS_LONG_PRESS_THRESHOLD =
pdMS_TO_TICKS(2000ul)`).

La clasificación breve/prolongada, y la acción que dispara, se decide al soltar el botón
(`EV_BTN_UP`, que numéricamente es `EV_SYS_OFF`), porque recién ahí se conoce cuánto estuvo
presionado. El evento de presión (`EV_BTN_DOWN` / `EV_SYS_ON`) no dispara nada.

`LED_C` es compartido: si ya hay una operación corriendo y llega una pulsación breve nueva (del
mismo botón o del otro), la cuenta regresiva se reinicia con el `T` de esa pulsación, descartando
el tiempo que quedaba de la operación anterior. Si la pulsación nueva viene del botón contrario,
la operación "cambia de dueño": el LED que estaba titilando vuelve a quedar fijo encendido y
empieza a titilar el del nuevo dueño.

Una pulsación prolongada nunca enciende ni apaga LEDs ni toca una operación en curso: solo
redefine el `T_A`/`T_B` guardado, que se va a usar recién la próxima vez que ese botón dispare
una pulsación breve.

## Por qué dos estados alcanzan (no tres)

En el ejercicio anterior, cada pulsación hacía avanzar un ciclo de tres pasos (apagado,
encendido fijo, titilando), y por eso hacían falta dos estados "activos" para saber en qué paso
del ciclo se estaba. Acá el comportamiento no es un ciclo de pasos: solo hay dos situaciones
posibles, no hay ninguna operación corriendo, o hay una operación corriendo. Se sale de la
segunda por timeout (se cumple `T`), no porque llegue otra pulsación. Una pulsación breve
mientras ya hay una operación corriendo no agrega un tercer estado: sigue siendo "hay una
operación corriendo", solo cambia el cronómetro y, eventualmente, el dueño.

## Contrato de mensajes

`send_sys_ao` ahora necesita indicar qué botón disparó el evento, porque el comportamiento es
completamente distinto según sea `BTN_A` o `BTN_B`:

```c
extern BaseType_t send_sys_ao(btn_id_t id, sys_ev_t ev, TickType_t tick);
```

`sys_ao_evt_t` suma el campo `id`, y `sys_sc_t` cambia de forma: en vez de `ev_out`/`tick_out`
(que ya no se usan, porque `task_sys` llama `send_led_ao` directo en vez de reenviar un evento
genérico), guarda `id_in` (quién mandó el último evento), `active_id` (qué botón es dueño de la
operación en curso) y `t_op[BTN_QTY]` (los dos tiempos configurables).

```c
typedef struct
{
	btn_id_t   id;
	sys_ev_t   event_type;
	TickType_t tick;
} sys_ao_evt_t;

typedef enum sys_st {ST_SYS_IDLE,
					 ST_SYS_ACTIVE} sys_st_t;

typedef struct
{
	sys_st_t		state;
	sys_ev_t		ev_in;
	btn_id_t		id_in;
	TickType_t		tick_in;
	TickType_t		tick;
	btn_id_t		active_id;
	TickType_t		t_op[BTN_QTY];
} sys_sc_t;
```

## La statechart

```c
led_id_t led_for_btn(btn_id_t id)
{
	switch (id)
	{
		case BTN_A:	return LED_A;
		case BTN_B:	return LED_B;
		default:	return LED_A;
	}
}

void task_sys_statechart(h_sys_t *h_sys_)
{
	sys_sc_t *sc = h_sys_->sys_sc;

	switch (sc->state)
	{
		case ST_SYS_IDLE:

			if (EV_SYS_OFF == sc->ev_in)
			{
				if (sc->tick_in < SYS_LONG_PRESS_THRESHOLD)
				{
					/* pulsación breve: arranca la operación de ese botón */
					sc->active_id = sc->id_in;
					sc->tick = sc->t_op[sc->id_in];
					sc->state = ST_SYS_ACTIVE;

					send_led_ao(led_for_btn(sc->id_in), EV_LED_BLINK);
					send_led_ao(LED_C, EV_LED_ON);
				}
				else
				{
					/* pulsación prolongada: solo redefine T para la próxima vez */
					sc->t_op[sc->id_in] = sc->tick_in;
				}
			}

			break;

		case ST_SYS_ACTIVE:

			if (EV_SYS_OFF == sc->ev_in)
			{
				if (sc->tick_in < SYS_LONG_PRESS_THRESHOLD)
				{
					if (sc->id_in != sc->active_id)
					{
						/* la operación pasa a ser del otro botón */
						send_led_ao(led_for_btn(sc->active_id), EV_LED_ON);
						send_led_ao(led_for_btn(sc->id_in), EV_LED_BLINK);
						sc->active_id = sc->id_in;
					}
					/* reinicia la cuenta regresiva de LED_C con el T vigente */
					sc->tick = sc->t_op[sc->id_in];
				}
				else
				{
					sc->t_op[sc->id_in] = sc->tick_in;
				}
			}
			else
			{
				sc->tick = (sc->tick > DEL_SYS_MIN) ? (sc->tick - DEL_SYS_MIN) : ZERO;
				if (ZERO == sc->tick)
				{
					send_led_ao(led_for_btn(sc->active_id), EV_LED_ON);
					send_led_ao(LED_C, EV_LED_OFF);
					sc->state = ST_SYS_IDLE;
				}
			}

			break;
	}
}
```

`led_for_btn(sc->active_id)` con `EV_LED_ON` nunca apunta a `LED_C`, siempre a `LED_A` o
`LED_B` (la que estaba titilando). `LED_C` se maneja aparte, con sus propios
`send_led_ao(LED_C, ...)`: en el traspaso de dueño no se toca porque ya estaba encendida desde
la operación anterior, solo se apaga cuando el cronómetro llega a cero.

La resta `sc->tick -= DEL_SYS_MIN` se reemplazó por una resta saturada en cero. `TickType_t` es
un entero sin signo, así que si `tick` alguna vez quedara por debajo de `DEL_SYS_MIN`, la resta
directa "daría la vuelta" a un número enorme en vez de ir a negativo.

## Cambios en `task_btn.c`

Las dos llamadas a `send_sys_ao` pasan a incluir el id propio del botón:

```c
send_sys_ao(h_btn_->btn->id, h_btn_->btn_sc->ev_out, h_btn_->btn_sc->tick_out);
```

## Cambios en `app.c`

Se abren los dos AO de botón (`open_btn_ao(BTN_A)` y `open_btn_ao(BTN_B)`, ya no solo `BTN_B`
como en el ejercicio anterior). Después de abrir los tres LED, se establece el estado estable
inicial con `send_led_ao(LED_A, EV_LED_ON)` y `send_led_ao(LED_B, EV_LED_ON)` (`LED_C` ya
arranca apagado por defecto).
