#pragma once

#include <cstdint>

// Model urządzenia z serii EP (wybór w oknie, parametr deviceModel). EP-40 i EP-133 mają tę samą mapę nut padów
// i ten sam protokół plików SysEx, różnią się bajtem produktu w ramkach (0x33 / 0x3c, kmorrill/ep-series-sysex).
// EP-1320 (decyzja użytkownika 2026-12-10): ta sama konfiguracja co EP-133 - zgodność niepotwierdzona.

namespace pm
{
    enum DeviceModel { modelEp133 = 0, modelEp40 = 1, modelEp1320 = 2, numDeviceModels = 3 };

    inline const char* modelName (int model) noexcept
    {
        switch (model)
        {
            case modelEp40:   return "ep-40";
            case modelEp1320: return "ep-1320";
            default:          return "ep-133";
        }
    }

    inline const char* modelLongName (int model) noexcept
    {
        switch (model)
        {
            case modelEp40:   return "EP-40 riddim";
            case modelEp1320: return "EP-1320 medieval";
            default:          return "EP-133 K.O. II";
        }
    }

    /** Bajt produktu w ramkach SysEx Teenage Engineering. */
    inline uint8_t modelSysexProduct (int model) noexcept   { return model == modelEp40 ? 0x3c : 0x33; }
}
