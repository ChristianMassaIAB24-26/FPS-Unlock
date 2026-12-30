// Aroma simulado para probar src/main.cpp en Cemu. No se usa al compilar el plugin.
#pragma once
#include <stdint.h>

#define WUPS_PLUGIN_NAME(x)
#define WUPS_PLUGIN_DESCRIPTION(x)
#define WUPS_PLUGIN_VERSION(x)
#define WUPS_PLUGIN_AUTHOR(x)
#define WUPS_PLUGIN_LICENSE(x)
#define WUPS_USE_WUT_DEVOPTAB()
#define WUPS_USE_STORAGE(x)

// Como en WUPS: real_X apunta a la funcion original y my_X es el gancho. La prueba llama a my_X
// como si fuera el juego.
#define DECL_FUNCTION(res, name, ...)           \
    res (*real_##name)(__VA_ARGS__) = name;     \
    res my_##name(__VA_ARGS__)
#define WUPS_MUST_REPLACE_FOR_PROCESS(...)

#define INITIALIZE_PLUGIN() void plugin_initialize()
#define ON_APPLICATION_START() void plugin_app_start()
#define ON_APPLICATION_REQUESTS_EXIT() void plugin_app_requests_exit()
#define ON_ACQUIRED_FOREGROUND() void plugin_acquired_foreground()
#define ON_APPLICATION_ENDS() void plugin_app_ends()

#include "wups/config_api.h"
