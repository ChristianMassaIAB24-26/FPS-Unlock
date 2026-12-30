// Avisos en pantalla simulados: se guarda el ultimo texto.
#pragma once
#include <stdint.h>
#include <string>

using NotificationModuleHandle = uint32_t;
enum { NOTIFICATION_MODULE_RESULT_SUCCESS = 0 };
inline std::string gNotification; // vacio: no hay aviso en pantalla

inline int NotificationModule_InitLibrary() {
    return 0;
}
inline int NotificationModule_DeInitLibrary() {
    return 0;
}
inline int NotificationModule_AddDynamicNotification(const char *text, NotificationModuleHandle *handle) {
    gNotification = text;
    *handle       = 1;
    return 0;
}
inline int NotificationModule_UpdateDynamicNotificationText(NotificationModuleHandle, const char *text) {
    gNotification = text;
    return 0;
}
inline int NotificationModule_FinishDynamicNotification(NotificationModuleHandle, float) {
    gNotification.clear();
    return 0;
}
