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

#ifndef TASK_BTN_ATTRIBUTE_H_
#define TASK_BTN_ATTRIBUTE_H_

/********************** CPP guard ********************************************/
#ifdef __cplusplus
extern "C" {
#endif

/********************** inclusions *******************************************/
#include <stdbool.h>
/********************** macros ***********************************************/
/* ID of Buttons */
typedef enum btn_id {BTN_A,
					 BTN_B,
					 BTN_QTY} btn_id_t;

/* Events of Statechart */
typedef enum btn_ev {EV_BTN_UP,
					 EV_BTN_DOWN} btn_ev_t;

/* States of Statechart */
typedef enum btn_st {ST_BTN_UP,
					 ST_BTN_DOWN} btn_st_t;

/********************** typedef **********************************************/
/* Structure of Button */
typedef struct
{
	btn_id_t		id;
	GPIO_TypeDef *	gpio_port;
	uint16_t		pin;
	GPIO_PinState 	pin_state;
} btn_t;

/* Structure of Statechart */
typedef struct
{
	btn_st_t		state;
	btn_ev_t		ev_in;
	TickType_t		tick;
	btn_ev_t 		ev_out;
	TickType_t	 	tick_out;
} btn_sc_t;

/**
 * @brief Message carried by the AO's queue
 */
typedef struct
{
	btn_ev_t event_type;	///< event type
	TickType_t tick;	 	///< how the button was in its previos state
} btn_ao_evt_t;

/**
 * @brief active object control block
 */
typedef struct
{
	bool			initialized;
	TaskHandle_t	task;
	QueueHandle_t	queue;
} btn_ao_t;


/* Structure of Task */
typedef struct
{
	btn_t *			btn;
	btn_sc_t *		btn_sc;
	btn_ao_t *		btn_ao;
} h_btn_t;

/********************** external data declaration ****************************/

/********************** external functions declaration ***********************/

/********************** End of CPP guard *************************************/
#ifdef __cplusplus
}
#endif

#endif /* TASK_BTN_ATTRIBUTE_H_ */

/********************** end of file ******************************************/
