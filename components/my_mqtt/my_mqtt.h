#ifndef MY_MQTT_H
#define MY_MQTT_H

#include "esp_event.h"

void mqtt_start(void);
void mqtt_start_com_handler(esp_event_handler_t handler);
int mqtt_publish(const char *topic, const char *msg);
int mqtt_subscribe(const char *topic);

#endif
