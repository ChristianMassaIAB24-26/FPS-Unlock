// Menu y almacenamiento simulados.
#pragma once
#include <map>
#include <stdint.h>
#include <string>
#include <vector>

inline std::map<std::string, int32_t> gStore;   // lo guardado en la SD
inline std::vector<std::string> gMenu;          // textos del ultimo menu abierto

namespace WUPSStorageAPI {
    template<class T>
    int Store(const char *key, const T &value) {
        gStore[key] = (int32_t) value;
        return 0;
    }
    template<class T>
    int GetOrStoreDefault(const char *key, T &out, const T &def) {
        auto it = gStore.find(key);
        if (it == gStore.end()) {
            gStore[key] = (int32_t) def;
            out         = def;
        } else {
            out = (T) it->second;
        }
        return 0;
    }
    inline int SaveStorage() {
        return 0;
    }
} // namespace WUPSStorageAPI

using WUPSConfigCategoryHandle = int;
enum WUPSConfigAPICallbackStatus { WUPSCONFIG_API_CALLBACK_RESULT_SUCCESS,
                                   WUPSCONFIG_API_CALLBACK_RESULT_ERROR };
struct WUPSConfigAPIOptionsV1 {
    const char *name;
};
template<class A, class B>
int WUPSConfigAPI_Init(WUPSConfigAPIOptionsV1, A, B) {
    return 0;
}

struct ConfigItemMultipleValues {
    const char *identifier;
};
struct ConfigItemBoolean {
    const char *identifier;
};
struct FakeItem {
    std::string text;
};
struct WUPSConfigCategory {
    explicit WUPSConfigCategory(WUPSConfigCategoryHandle) {}
    void add(const FakeItem &item) {
        gMenu.push_back(item.text);
    }
};
struct WUPSConfigItemStub {
    static FakeItem Create(const char *text) {
        return {text};
    }
};
struct WUPSConfigItemBoolean {
    template<class C>
    static FakeItem Create(const char *, const char *name, bool, bool current, C) {
        return {std::string(name) + (current ? ": si" : ": no")};
    }
};
struct WUPSConfigItemMultipleValues {
    struct ValuePair {
        uint32_t value;
        const char *name;
    };
    template<class V, class C>
    static FakeItem CreateFromValue(const char *, const char *name, int32_t, int32_t current, const V &values, C) {
        for (const auto &v : values) { // se busca por valor, como la libreria real
            if ((int32_t) v.value == current) return {std::string(name) + ": " + v.name};
        }
        return {std::string(name) + ": ?"};
    }
};
