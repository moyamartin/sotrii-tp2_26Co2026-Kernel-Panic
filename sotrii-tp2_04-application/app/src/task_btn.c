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
#include "task_sys_interface.h"

/********************** macros and definitions *******************************/
#define G_TASK_BTN_CNT_INI	0ul

#define DEL_BTN_MIN			(pdMS_TO_TICKS(50ul))

#define TASK_BTN_DEL_ZERO	(pdMS_TO_TICKS(0ul))
#define TASK_BTN_DEL_MAX	DEL_BTN_MIN

#define BTN_AO_QUEUE_LEN	4ul

/********************** internal data declaration ****************************/
btn_t btn[BTN_QTY] = {{BTN_A, BTN_A_PORT, BTN_A_PIN, BTN_A_HOVER},
					  {BTN_B, BTN_B_PORT, BTN_B_PIN, BTN_B_HOVER}};

btn_sc_t btn_sc[BTN_QTY] = {{ST_BTN_UP, EV_BTN_UP, ZERO, EV_BTN_UP, ZERO},
							{ST_BTN_UP, EV_BTN_UP, ZERO, EV_BTN_UP, ZERO}};

btn_ao_t btn_ao[BTN_QTY] = {};

/********************** internal functions declaration ***********************/
void task_btn(void* parameters);
void task_btn_statechart(h_btn_t *h_btn_);

/********************** internal data definition *****************************/

/********************** external data declaration ****************************/
uint32_t g_task_btn_cnt;

h_btn_t	h_btn[BTN_QTY] = {{&btn[BTN_A], &btn_sc[BTN_A], &btn_ao[BTN_A]},
						  {&btn[BTN_B], &btn_sc[BTN_B], &btn_ao[BTN_B]}};

/********************** external functions definition ************************/
BaseType_t open_btn_ao(btn_id_t id)
{
	char buff[64];
	if (BTN_QTY <= id || true == h_btn[id].btn_ao->initialized)
	{
		return pdFAIL;
	}
	h_btn[id].btn_ao->queue = xQueueCreate(BTN_AO_QUEUE_LEN, sizeof(btn_ao_evt_t));
	configASSERT(NULL != h_btn[id].btn_ao->queue);
	snprintf(buff, sizeof(buff), "Queue BTN %d AO", (uint8_t)id);
	vQueueAddToRegistry(h_btn[id].btn_ao->queue, buff);
	snprintf(buff, sizeof(buff), "Task BTN %d AO", (uint8_t )id);
	BaseType_t ret = xTaskCreate(task_btn, buff, (configMINIMAL_STACK_SIZE),
								(void *)&h_btn[id], (tskIDLE_PRIORITY + 1ul), &h_btn[id].btn_ao->task);
	configASSERT(pdPASS == ret);
	h_btn[id].btn_ao->initialized = true;
	return pdPASS;
}

BaseType_t release_btn_ao(btn_id_t id)
{
	if(BTN_QTY <= id || false == h_btn[id].btn_ao->initialized)
	{
		return pdFAIL;
	}
	vTaskDelete(h_btn[id].btn_ao->task);
	vQueueUnregisterQueue(h_btn[id].btn_ao->queue);
	vQueueDelete(h_btn[id].btn_ao->queue);
	h_btn[id].btn_ao->initialized = false;
	return pdPASS;
}

BaseType_t send_btn_ao(btn_id_t id, btn_ev_t ev, TickType_t tick)
{
	if(BTN_QTY <= id || false == h_btn[id].btn_ao->initialized)
	{
		return pdFAIL;
	}
	btn_ao_evt_t evt = {.event_type = ev, .tick = tick};
	return xQueueSend(h_btn[id].btn_ao->queue, (void*)&evt, portMAX_DELAY);
}

/* Task thread */
void task_btn(void *parameters)
{
	/*  Declare & Initialize Task Function variables */
	g_task_btn_cnt = G_TASK_BTN_CNT_INI;
	h_btn_t *p_h_btn = (h_btn_t *)parameters;

	/* Print out: Task Initialized */
	LOGGER_INFO(" ");
	LOGGER_INFO("  %s is running - Tick [mS] = %lu", pcTaskGetName(NULL), xTaskGetTickCount());

	/* As per most tasks, this task is implemented in an infinite loop. */
	for (;;)
    {
		/* Update Task Counter */
		g_task_btn_cnt++;

		/* Get Events to excite Statechart */
		p_h_btn->btn->pin_state = HAL_GPIO_ReadPin(p_h_btn->btn->gpio_port, p_h_btn->btn->pin);
		if (BTN_PRESSED == p_h_btn->btn->pin_state)
		{
			p_h_btn->btn_sc->ev_in = EV_BTN_DOWN;
		}
		else
		{
			p_h_btn->btn_sc->ev_in = EV_BTN_UP;
		}

		/* Run Statechart */
    	task_btn_statechart(p_h_btn);

    	/* We want this task to execute every 50 milliseconds. */
		vTaskDelay(TASK_BTN_DEL_MAX);
    }
}

void task_btn_statechart(h_btn_t *h_btn_)
{
	/* Run to Completion Statechart */
	switch (h_btn_->btn_sc->state)
	{
		case ST_BTN_UP:

			if (EV_BTN_DOWN == h_btn_->btn_sc->ev_in)
			{
				h_btn_->btn_sc->state = ST_BTN_DOWN;
				h_btn_->btn_sc->ev_out = EV_BTN_DOWN;
				h_btn_->btn_sc->tick_out = h_btn_->btn_sc->tick;
				h_btn_->btn_sc->tick = ZERO;

				send_sys_ao(h_btn_->btn->id, h_btn_->btn_sc->ev_out, h_btn_->btn_sc->tick_out);
			}
			else
			{
				h_btn_->btn_sc->tick += DEL_BTN_MIN;
			}

			break;

		case ST_BTN_DOWN:

			if (EV_BTN_UP == h_btn_->btn_sc->ev_in)
			{
				h_btn_->btn_sc->state = ST_BTN_UP;
				h_btn_->btn_sc->ev_out = EV_BTN_UP;
				h_btn_->btn_sc->tick_out = h_btn_->btn_sc->tick;
				h_btn_->btn_sc->tick = ZERO;

				send_sys_ao(h_btn_->btn->id, h_btn_->btn_sc->ev_out, h_btn_->btn_sc->tick_out);
			}
			else
			{
				h_btn_->btn_sc->tick += DEL_BTN_MIN;
			}

			break;
	}
}

/********************** end of file ******************************************/
