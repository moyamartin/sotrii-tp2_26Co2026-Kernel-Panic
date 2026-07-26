/*
 * task_btn_interface.h
 *
 *  Created on: Jul 26, 2026
 *      Author: mmoya
 */

#ifndef INC_TASK_BTN_INTERFACE_H_
#define INC_TASK_BTN_INTERFACE_H_

#include "task_btn_attribute.h"

extern BaseType_t open_btn_ao(btn_id_t id);
extern BaseType_t release_btn_ao(btn_id_t id);
extern BaseType_t send_btn_ao(btn_id_t id, btn_ev_t ev, TickType_t tick);


#endif /* INC_TASK_BTN_INTERFACE_H_ */
