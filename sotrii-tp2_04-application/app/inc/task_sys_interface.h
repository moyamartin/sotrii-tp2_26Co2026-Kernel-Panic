/*
 * task_sys_interface.h
 *
 *  Created on: Jul 22, 2026
 *      Author: mmoya
 */

#ifndef INC_TASK_SYS_INTERFACE_H_
#define INC_TASK_SYS_INTERFACE_H_

#include "task_sys_attribute.h"

extern BaseType_t open_sys_ao(void);
extern BaseType_t release_sys_ao(void);
extern BaseType_t send_sys_ao(btn_id_t id, sys_ev_t ev, TickType_t tick);
extern BaseType_t ioctl_sys_ao(sys_ao_ioctl_cmd_t cmd, void *p_arg);

#endif /* INC_TASK_SYS_INTERFACE_H_ */
