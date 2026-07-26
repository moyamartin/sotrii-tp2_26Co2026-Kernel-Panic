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

#ifndef TASK_SYS_ATTRIBUTE_H_
#define TASK_SYS_ATTRIBUTE_H_

/********************** CPP guard ********************************************/
#ifdef __cplusplus
extern "C" {
#endif

/********************** inclusions *******************************************/
#include "task_btn_attribute.h"
#include <stdbool.h>

/********************** macros ***********************************************/
/* Events of Statechart */
typedef enum sys_ev {EV_SYS_OFF = EV_BTN_UP,
					 EV_SYS_ON = EV_BTN_DOWN,
					 EV_SYS_BLINK,
					 EV_SYS_NONE} sys_ev_t;

/* States of Statechart */
typedef enum sys_st {ST_SYS_IDLE,
					 ST_SYS_ACTIVE} sys_st_t;

/********************** typedef **********************************************/
typedef struct
{
	btn_id_t	id;
	sys_ev_t 	event_type;
	TickType_t 	tick;
} sys_ao_evt_t;

/** @brief List of commands supported by the AO */
typedef enum {
	SYS_AO_IOCTL_GET_STATE,		///< Command to get System state
} sys_ao_ioctl_cmd_t;

/** @brief Output payload for SYS_AO_IOCTL_GET_STATE */
typedef struct {
	sys_st_t	state;	///< state chart state
	TickType_t	tick;	///< Current ticks of System task
} sys_ao_state_t;

typedef struct
{
	bool 			initialized;	///< flag to check if AO has been properly initialized
	TaskHandle_t 	ao_task;		///< AO's task handler
	QueueHandle_t	ao_queue; 		///< AO's queue;
	sys_ao_evt_t	ao_evt;			///< Input event
} sys_ao_t;

/* Structure of Statechart */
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

/* Structure of Task */
typedef struct
{
	sys_sc_t *	sys_sc;
	sys_ao_t *  sys_ao;
} h_sys_t;

/********************** external data declaration ****************************/

/********************** external functions declaration ***********************/

/********************** End of CPP guard *************************************/
#ifdef __cplusplus
}
#endif

#endif /* TASK_SYS_ATTRIBUTE_H_ */

/********************** end of file ******************************************/
