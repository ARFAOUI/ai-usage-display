#pragma once
/* Wrap every LVGL call from another task in take/give. */
void lv_port_init(void);
void lv_port_sem_take(void);
void lv_port_sem_give(void);
