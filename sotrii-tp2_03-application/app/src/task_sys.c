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

/********************** internal data declaration ****************************/
sys_sc_t sys_sc = {ST_SYS_IDLE, EV_SYS_OFF, ZERO, ZERO, EV_SYS_NONE, ZERO};

/********************** internal functions declaration ***********************/
void task_sys_statechart(h_sys_t *h_sys_);
void task_sys(void *parameters);
/********************** internal data definition *****************************/

/********************** external data declaration ****************************/
uint32_t g_task_sys_cnt;

sys_ao_t sys_ao = {0};

h_sys_t h_sys = {&sys_sc, &sys_ao};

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

BaseType_t send_sys_ao(sys_ev_t ev, TickType_t tick)
{
	if(false == h_sys.sys_ao->initialized)
	{
		return pdFAIL;
	}
	sys_ao_evt_t evt = {ev, tick};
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

			if (EV_SYS_ON == h_sys_->sys_sc->ev_in)
			{
				h_sys_->sys_sc->state = ST_SYS_ACTIVE_0;
				h_sys_->sys_sc->tick = h_sys_->sys_sc->tick_in;
				h_sys_->sys_sc->ev_out = EV_SYS_ON;

				send_led_ao(LED_B, h_sys_->sys_sc->ev_out);
			}
			else
			{
				h_sys_->sys_sc->tick += DEL_SYS_MIN;
			}

			break;

		case ST_SYS_ACTIVE_0:

			if (EV_SYS_ON == h_sys_->sys_sc->ev_in)
			{
				h_sys_->sys_sc->state = ST_SYS_ACTIVE_1;
				h_sys_->sys_sc->tick = h_sys_->sys_sc->tick_in;
				h_sys_->sys_sc->ev_out = EV_SYS_BLINK;
				cycle_counter_reset();
				send_led_ao(LED_B, h_sys_->sys_sc->ev_out);
				uint32_t cycles = cycle_counter_get_time_us();
			}
			else
			{
				h_sys_->sys_sc->tick += DEL_SYS_MIN;
			}


			break;

		case ST_SYS_ACTIVE_1:

			if (EV_SYS_ON == h_sys_->sys_sc->ev_in)
			{
				h_sys_->sys_sc->state = ST_SYS_IDLE;
				h_sys_->sys_sc->tick = h_sys_->sys_sc->tick_in;
				h_sys_->sys_sc->ev_out = EV_SYS_OFF;

				send_led_ao(LED_B, h_sys_->sys_sc->ev_out);
			}
			else
			{
				h_sys_->sys_sc->tick += DEL_SYS_MIN;
			}


			break;
	}
}

/********************** end of file ******************************************/
