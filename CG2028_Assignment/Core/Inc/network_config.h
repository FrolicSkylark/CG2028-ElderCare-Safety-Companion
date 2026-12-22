#ifndef NETWORK_CONFIG_H
#define NETWORK_CONFIG_H

/* Copy network_config_local.example.h to network_config_local.h and fill in
 * your own settings before enabling Wi-Fi. The local header is ignored by Git.
 * This file is included only when a Wi-Fi output is enabled in app_config.h.
 */
#include "network_config_local.h"

#define THINGSBOARD_CONNECTION 1
#define PACKETSENDER_CONNECTION 2
#define DEST_PORT_PACKETSENDER 2028
#define SOURCE_PORT_PACKETSENDER 1234
#define THINGSBOARD_SERVER_NAME "thingsboard.cloud"
#define DEST_PORT_THINGSBOARD 80
#define SOURCE_PORT_THINGSBOARD 1235

#endif /* NETWORK_CONFIG_H */
