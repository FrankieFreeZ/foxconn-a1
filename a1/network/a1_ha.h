#ifndef A1_HA_H
#define A1_HA_H

#include "MQTTClient.h"

void a1_ha_init(void);
int a1_ha_connect(Network *network, char *host, uint16_t port);
void a1_ha_login(MQTTPacket_connectData *data, char *user, char *password);
int a1_ha_subscribe(Client *client);
int a1_ha_online(Client *client);
void a1_ha_publish_state(Client *client, bool force);
void a1_ha_offline(Client *client);

#endif
