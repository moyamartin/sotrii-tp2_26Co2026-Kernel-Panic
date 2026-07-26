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
#include "task_led_attribute.h"

/********************** macros and definitions *******************************/
#define G_TASK_LED_CNT_INI	0ul

#define DEL_LED_MIN			(pdMS_TO_TICKS(50ul))
#define DEL_LED_BLINK		(pdMS_TO_TICKS(500ul))

#define TASK_LED_DEL_ZERO	(pdMS_TO_TICKS(0ul))
#define TASK_LED_DEL_MAX	DEL_LED_MIN

#define LED_AO_QUEUE_LEN	1ul

/********************** internal data declaration ****************************/
static led_t led[LED_QTY] = {{LED_A, LED_A_PORT, LED_A_PIN, LED_A_ON},
			     	  {LED_B, LED_B_PORT, LED_B_PIN, LED_B_ON},
					  {LED_C, LED_C_PORT, LED_C_PIN, LED_C_OFF}};

static led_sc_t led_sc[LED_QTY] = {{ST_LED_ON, EV_LED_NONE, ZERO},
							{ST_LED_ON, EV_LED_NONE, ZERO},
							{ST_LED_OFF, EV_LED_NONE, ZERO}};

static led_ao_t led_ao[LED_QTY] = {};

static h_led_t h_led[LED_QTY] = {{&led[LED_A], &led_sc[LED_A], &led_ao[LED_A]},
				    	  {&led[LED_B], &led_sc[LED_B], &led_ao[LED_B]},
						  {&led[LED_C], &led_sc[LED_C],  &led_ao[LED_C]}};

/********************** internal functions declaration ***********************/
void task_led(void *parameters);
void task_led_statechart(h_led_t *h_led_);

/********************** internal data definition *****************************/

/********************** external data declaration ****************************/
uint32_t g_task_led_cnt;

/********************** external functions definition ************************/
BaseType_t open_led_ao(led_id_t id)
{
	char buff[64];
	if(LED_QTY <= id || true == h_led[id].ao->initialized)
	{
		return pdFAIL;
	}

	h_led[id].ao->blink_period = DEL_LED_BLINK;
	h_led[id].ao->queue = xQueueCreate(LED_AO_QUEUE_LEN, sizeof(led_ev_t));
	configASSERT(NULL != h_led[id].ao->queue);
	snprintf(buff, sizeof(buff), "Queue LED %d AO", (uint8_t)id);
	vQueueAddToRegistry(h_led[id].ao->queue, buff);
	snprintf(buff, sizeof(buff), "Task LED %d AO", (uint8_t)id);
	BaseType_t ret = xTaskCreate(task_led, buff, (configMINIMAL_STACK_SIZE),
					(void *)&h_led[id], (tskIDLE_PRIORITY + 1ul), &h_led[id].ao->task);
	HAL_GPIO_WritePin(h_led[id].led->gpio_port, h_led[id].led->pin, h_led[id].led->pin_state);
	configASSERT(pdPASS == ret);
	h_led[id].ao->initialized = true;
	return pdPASS;
}

BaseType_t release_led_ao(led_id_t id)
{
	if(LED_QTY <= id || false == h_led[id].ao->initialized)
	{
		return pdFAIL;
	}
	vTaskDelete(h_led[id].ao->task);
	vQueueUnregisterQueue(h_led[id].ao->queue);
	vQueueDelete(h_led[id].ao->queue);
	h_led[id].ao->initialized = false;
	return pdPASS;
}

BaseType_t send_led_ao(led_id_t id, led_ev_t evt)
{
	if(LED_QTY <= id || false == h_led[id].ao->initialized)
	{
		return pdFAIL;
	}
	return xQueueSend(h_led[id].ao->queue, (void *)&evt, portMAX_DELAY);
}

BaseType_t ioctl_led_ao(led_id_t id, led_ao_ioctl_cmd_t cmd, void *p_arg)
{
	if(LED_QTY <= id || NULL == p_arg)
	{
		return pdFAIL;
	}
	switch(cmd)
	{
		case LED_AO_IOCTL_GET_STATE:
		{
			led_ao_state_t *p_out = (led_ao_state_t *)p_arg;

			p_out->state = h_led[id].led_sc->state;
			p_out->pin_state = h_led[id].led->pin_state;
			p_out->tick = h_led[id].led_sc->tick;

			return pdPASS;
		}
		case LED_AO_IOCTL_SET_BLINK_PERIOD:
			h_led[id].ao->blink_period = *(TickType_t *)p_arg;
			return pdPASS;
		default:
			return pdFAIL;
	}
}

/* Task thread */
void task_led(void *parameters)
{
	/*  Declare & Initialize Task Function variables */
	g_task_led_cnt = G_TASK_LED_CNT_INI;
	h_led_t *h_led_ = (h_led_t *)parameters;

	/* Print out: Task Initialized */
	LOGGER_INFO(" ");
	LOGGER_INFO("  %s is running - Tick [mS] = %lu", pcTaskGetName(NULL), xTaskGetTickCount());

	/* As per most tasks, this task is implemented in an infinite loop. */
	for (;;)
    {
		/* Update Task Counter */
		g_task_led_cnt++;

		/* Get Events to excite Statechart */
		if (pdFAIL == xQueueReceive(h_led_->ao->queue, (void *)&h_led_->led_sc->ev_in, (TickType_t)ZERO))
		{
			h_led_->led_sc->ev_in = EV_LED_NONE;
		}

		/* Run Statechart */
    	task_led_statechart(h_led_);

    	/* We want this task to execute every 50 milliseconds. */
		vTaskDelay(TASK_LED_DEL_MAX);
	}
}

void task_led_statechart(h_led_t *h_led_)
{
	switch (h_led_->led_sc->state)
	{
		case ST_LED_OFF:
		case ST_LED_ON:

			switch (h_led_->led_sc->ev_in)
			{
				case EV_LED_OFF:

					h_led_->led_sc->state = ST_LED_OFF;
					h_led_->led->pin_state = LED_OFF;
					h_led_->led_sc->tick = ZERO;

					HAL_GPIO_WritePin(h_led_->led->gpio_port, h_led_->led->pin, h_led_->led->pin_state);

					break;

				case EV_LED_ON:

					h_led_->led_sc->state = ST_LED_ON;
					h_led_->led->pin_state = LED_ON;
					h_led_->led_sc->tick = ZERO;

					HAL_GPIO_WritePin(h_led_->led->gpio_port, h_led_->led->pin, h_led_->led->pin_state);

					break;

				case EV_LED_BLINK:

					h_led_->led_sc->state = ST_LED_BLINK;
					h_led_->led->pin_state = HAL_GPIO_ReadPin(h_led_->led->gpio_port, h_led_->led->pin);
					h_led_->led_sc->tick = DEL_LED_BLINK;

					HAL_GPIO_TogglePin(h_led_->led->gpio_port, h_led_->led->pin);

					break;

				case EV_LED_NONE:

					break;
			}

			break;

		case ST_LED_BLINK:

			switch (h_led_->led_sc->ev_in)
			{
				case EV_LED_OFF:

					h_led_->led_sc->state = ST_LED_OFF;
					h_led_->led->pin_state = LED_OFF;
					h_led_->led_sc->tick = ZERO;

					HAL_GPIO_WritePin(h_led_->led->gpio_port, h_led_->led->pin, h_led_->led->pin_state);

					break;

				case EV_LED_ON:

					h_led_->led_sc->state = ST_LED_ON;
					h_led_->led->pin_state = LED_ON;
					h_led_->led_sc->tick = ZERO;

					HAL_GPIO_WritePin(h_led_->led->gpio_port, h_led_->led->pin, h_led_->led->pin_state);

					break;

				case EV_LED_BLINK:
				case EV_LED_NONE:

					h_led_->led_sc->state = ST_LED_BLINK;
					h_led_->led_sc->tick -= DEL_LED_MIN;

					if (ZERO == h_led_->led_sc->tick)
					{
						h_led_->led->pin_state = HAL_GPIO_ReadPin(h_led_->led->gpio_port, h_led_->led->pin);
						h_led_->led_sc->tick = DEL_LED_BLINK;

						HAL_GPIO_TogglePin(h_led_->led->gpio_port, h_led_->led->pin);
					}

					break;
			}

			break;
	}
}

/********************** end of file ******************************************/
