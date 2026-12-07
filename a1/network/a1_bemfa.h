#ifndef A1_BEMFA_H
#define A1_BEMFA_H

#include "mico.h"
#include "MQTTClient.h"

#define A1_BEMFA_HOST "bemfa.com"
#define A1_BEMFA_PORT 9503
#define A1_BEMFA_TLS_FAILURE (-2)
#define A1_BEMFA_TOPIC "a1fan003"
#define A1_BEMFA_TOPIC_UP A1_BEMFA_TOPIC "/up"
#define A1_BEMFA_STATE_SIZE 16

void a1_bemfa_prepare_ca(const char *configured_ca);
int a1_bemfa_connect(Network *network, int *tls_error);
void a1_bemfa_login(MQTTPacket_connectData *data, char *key);
int a1_bemfa_subscribe(Client *client);
int a1_bemfa_publish_state(Client *client);

#endif
