/*
 * task_led_interface.h
 *
 *  Created on: Jul 22, 2026
 *      Author: mmoya
 */

#ifndef INC_TASK_LED_INTERFACE_H_
#define INC_TASK_LED_INTERFACE_H_

#include "task_led_attribute.h"

extern BaseType_t open_led_ao(led_id_t id);
extern BaseType_t release_led_ao(led_id_t id);
extern BaseType_t send_led_ao(led_id_t id, led_ev_t ev);
extern BaseType_t ioctl_led_ao(led_id_t id, led_ao_ioctl_cmd_t cmd, void *p_arg);

#endif /* INC_TASK_LED_INTERFACE_H_ */
