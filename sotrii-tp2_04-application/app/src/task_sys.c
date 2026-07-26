	/*
 * Copyright (c) 2026 Sebastian Bedin <sebabedin@gmail.com> &
 * 					  Juan Manuel Cruz <jcruz@fi.uba.ar> <jcruz@frba.utn.edu.ar>.
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are met:
 *
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 *
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * 3. Neither the name of the copyright holder nor the names of its
 *    contributors may be used to endorse or promote products derived from
 *    this software without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
 * "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
 * LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS
 * FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE
 * COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT,
 * INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
 * (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
 * SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT,
 * STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING
 * IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 *
 * @author : Sebastian Bedin <sebabedin@gmail.com> &
 * 			 Juan Manuel Cruz <jcruz@fi.uba.ar> <jcruz@frba.utn.edu.ar>
 */

/********************** inclusions *******************************************/
/* Project includes */
#include "main.h"
#include "cmsis_os.h"

/* Demo includes */
#include "logger.h"
#include "dwt.h"

/* Application & Tasks includes */
#include "board.h"
#include "app.h"
#include "task_btn_attribute.h"
#include "task_sys_attribute.h"
#include "task_sys_interface.h"
#include "task_led_interface.h"
#include "task_led.h"

/********************** macros and definitions *******************************/
#define G_TASK_SYS_CNT_INI	0ul

#define DEL_SYS_MIN			(pdMS_TO_TICKS(50ul))
#define DEL_SYS_BLINK		(pdMS_TO_TICKS(500ul))

#define TASK_SYS_DEL_ZERO	(pdMS_TO_TICKS(0ul))
#define TASK_SYS_DEL_MAX	DEL_SYS_MIN

#define SYS_AO_QUEUE_LEN	4ul

#define SYS_LONG_PRESS_TH	(pdMS_TO_TICKS(2000ul))
#define T_OP_A_INI			(pdMS_TO_TICKS(5000ul))
#define T_OP_B_INI			(pdMS_TO_TICKS(10000ul))

/********************** internal data declaration ****************************/
sys_sc_t sys_sc = {ST_SYS_IDLE, EV_SYS_NONE, BTN_A, ZERO, ZERO, BTN_A, {T_OP_A_INI, T_OP_B_INI}};

/********************** internal functions declaration ***********************/
void task_sys_statechart(h_sys_t *h_sys_);
void task_sys(void *parameters);

/********************** internal data definition *****************************/

/********************** external data declaration ****************************/
uint32_t g_task_sys_cnt;

sys_ao_t sys_ao = {0};

h_sys_t h_sys = {&sys_sc, &sys_ao};

static led_id_t led_for_btn[BTN_QTY] = {LED_A, LED_B};

/********************** external functions definition ************************/
BaseType_t open_sys_ao(void)
{
	if(true == h_sys.sys_ao->initialized)
	{
		return pdFAIL;
	}
	h_sys.sys_ao->ao_queue = xQueueCreate(SYS_AO_QUEUE_LEN, sizeof(sys_ao_evt_t));
	configASSERT(NULL != h_sys.sys_ao->ao_queue);
	vQueueAddToRegistry(h_sys.sys_ao->ao_queue, "Queue Sys");
	BaseType_t ret = xTaskCreate(task_sys, "Task Sys AO", (configMINIMAL_STACK_SIZE),
					(void *)&h_sys, (tskIDLE_PRIORITY + 1ul), &h_sys.sys_ao->ao_task);
	configASSERT(pdPASS == ret);
	h_sys.sys_ao->initialized = true;
	return pdPASS;
}

BaseType_t release_sys_ao(void)
{
	if(false == h_sys.sys_ao->initialized)
	{
		return pdFAIL;
	}
	vTaskDelete(h_sys.sys_ao->ao_task);
	vQueueUnregisterQueue(h_sys.sys_ao->ao_queue);
	vQueueDelete(h_sys.sys_ao->ao_queue);
	h_sys.sys_ao->initialized = false;
	return pdPASS;
}

BaseType_t send_sys_ao(btn_id_t id, sys_ev_t ev, TickType_t tick)
{
	if(false == h_sys.sys_ao->initialized)
	{
		return pdFAIL;
	}
	sys_ao_evt_t evt = {id, ev, tick};
	return xQueueSend(h_sys.sys_ao->ao_queue, (void *)&evt, portMAX_DELAY);
}


/* Task thread */
void task_sys(void *parameters)
{
	/*  Declare & Initialize Task Function variables */
	g_task_sys_cnt = G_TASK_SYS_CNT_INI;
	h_sys_t *p_h_sys = (h_sys_t *)parameters;

	/* Print out: Task Initialized */
	LOGGER_INFO(" ");
	LOGGER_INFO("  %s is running - Tick [mS] = %lu", pcTaskGetName(NULL), xTaskGetTickCount());

	/* As per most tasks, this task is implemented in an infinite loop. */
	for (;;)
    {
		/* Update Task Counter */
		g_task_sys_cnt++;
		/* Get Events to excite Statechart */
		if (pdFAIL == xQueueReceive(h_sys.sys_ao->ao_queue, (void *)&h_sys.sys_ao->ao_evt, (TickType_t)ZERO))
		{
			p_h_sys->sys_sc->ev_in = EV_SYS_NONE;
		}
		else
		{
			p_h_sys->sys_sc->ev_in = h_sys.sys_ao->ao_evt.event_type;
			p_h_sys->sys_sc->id_in = h_sys.sys_ao->ao_evt.id;
			p_h_sys->sys_sc->tick_in = h_sys.sys_ao->ao_evt.tick;
		}

		/* Run Statechart */
    	task_sys_statechart(p_h_sys);

    	/* We want this task to execute every 50 milliseconds. */
		vTaskDelay(TASK_SYS_DEL_MAX);
	}
}

void task_sys_statechart(h_sys_t *h_sys_)
{
	switch (h_sys_->sys_sc->state)
	{
		case ST_SYS_IDLE:

			if (EV_SYS_OFF == h_sys_->sys_sc->ev_in)
			{
				if(h_sys_->sys_sc->tick_in < SYS_LONG_PRESS_TH)
				{
					h_sys_->sys_sc->state = ST_SYS_ACTIVE;
					h_sys_->sys_sc->tick = h_sys_->sys_sc->t_op[h_sys_->sys_sc->id_in];
					h_sys_->sys_sc->active_id  = h_sys_->sys_sc->id_in;

					send_led_ao(led_for_btn[h_sys_->sys_sc->id_in], EV_LED_BLINK);
					send_led_ao(LED_C, EV_LED_ON);
				}
				else
				{
					/* actualizamos T_<BTN_ID> */
					h_sys_->sys_sc->t_op[h_sys_->sys_sc->id_in] = h_sys_->sys_sc->tick_in;
				}
			}


			break;

		case ST_SYS_ACTIVE:

			if (EV_SYS_OFF == h_sys_->sys_sc->ev_in)
			{
				if(h_sys_->sys_sc->tick_in < SYS_LONG_PRESS_TH)
				{
					if(h_sys_->sys_sc->id_in != h_sys_->sys_sc->active_id)
					{
						/* la operacion es del otro boton */
						send_led_ao(led_for_btn[h_sys_->sys_sc->active_id], EV_LED_ON);
						send_led_ao(led_for_btn[h_sys_->sys_sc->id_in], EV_LED_BLINK);
						h_sys_->sys_sc->active_id = h_sys_->sys_sc->id_in;
					}
					h_sys_->sys_sc->tick = h_sys_->sys_sc->t_op[h_sys_->sys_sc->id_in];
				}
				else
				{
					h_sys_->sys_sc->t_op[h_sys_->sys_sc->id_in] = h_sys_->sys_sc->tick_in;
				}
			}
			else
			{
				h_sys_->sys_sc->tick = (h_sys_->sys_sc->tick >= DEL_SYS_MIN) ? (h_sys_->sys_sc->tick - DEL_SYS_MIN) : ZERO;
				if(ZERO == h_sys_->sys_sc->tick)
				{
					send_led_ao(led_for_btn[h_sys_->sys_sc->active_id], EV_LED_ON);
					send_led_ao(LED_C, EV_LED_OFF);
					h_sys_->sys_sc->state = ST_SYS_IDLE;
				}
			}
			break;
	}
}

/********************** end of file ******************************************/
