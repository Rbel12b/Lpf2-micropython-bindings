#pragma once

extern "C" {
#include "py/runtime.h"
}

#include "Lpf2/Port.hpp"

class PortTrampoline : public Lpf2::Port
{
public:
    /**
     * The Python object, or MP_OBJ_NULL once it has been finalised: C++
     * holders (ports, HubEmulation, ...) share ownership and may keep this
     * object alive longer; every override then no-ops.
     */
    mp_obj_t self;

    PortTrampoline(mp_obj_t self_in) : self(self_in) {}

    void _update() override
    {
        if (self == MP_OBJ_NULL) return; // Python object finalised
        mp_obj_t method = mp_load_attr(self, MP_QSTR_update);
        mp_call_function_0(method);
    }

    int writeData(uint8_t modeNum, const std::vector<uint8_t> &data) override
    {
        if (self == MP_OBJ_NULL) return 1; // Python object finalised
        mp_obj_t method = mp_load_attr(self, MP_QSTR_writeData);

        mp_obj_t args[2] = {
            mp_obj_new_int(modeNum),
            mp_obj_new_bytes(data.data(), data.size())};

        mp_obj_t ret = mp_call_function_n_kw(method, 2, 0, args);
        return mp_obj_get_int(ret);
    }

    void startPower(int8_t pw) override
    {
        if (self == MP_OBJ_NULL) return; // Python object finalised
        mp_obj_t method = mp_load_attr(self, MP_QSTR_startPower);
        mp_call_function_1(method, mp_obj_new_int(pw));
    }

    void setAccTime(uint16_t accTime, Lpf2::AccelerationProfile accProfile = 1) override
    {
        if (self == MP_OBJ_NULL) return; // Python object finalised
        mp_obj_t method = mp_load_attr(self, MP_QSTR_setAccTime);
        mp_obj_t args[2] = {
            mp_obj_new_int(accTime),
            mp_obj_new_int(accProfile)};
        mp_call_function_n_kw(method, 2, 0, args);
    }

    void setDecTime(uint16_t decTime, Lpf2::AccelerationProfile decProfile = 1) override
    {
        if (self == MP_OBJ_NULL) return; // Python object finalised
        mp_obj_t method = mp_load_attr(self, MP_QSTR_setDecTime);
        mp_obj_t args[2] = {
            mp_obj_new_int(decTime),
            mp_obj_new_int(decProfile)};
        mp_call_function_n_kw(method, 2, 0, args);
    }

    void startSpeed(int8_t speed, uint8_t maxPower, uint8_t useProfile = 0) override
    {
        if (self == MP_OBJ_NULL) return; // Python object finalised
        mp_obj_t method = mp_load_attr(self, MP_QSTR_startSpeed);
        mp_obj_t args[3] = {
            mp_obj_new_int(speed),
            mp_obj_new_int(maxPower),
            mp_obj_new_int(useProfile)};
        mp_call_function_n_kw(method, 3, 0, args);
    }

    void startSpeedForTime(uint16_t time, int8_t speed, uint8_t maxPower, Lpf2::BrakingStyle endState, uint8_t useProfile = 0) override
    {
        if (self == MP_OBJ_NULL) return; // Python object finalised
        mp_obj_t method = mp_load_attr(self, MP_QSTR_startSpeedForTime);
        mp_obj_t args[5] = {
            mp_obj_new_int(time),
            mp_obj_new_int(speed),
            mp_obj_new_int(maxPower),
            mp_obj_new_int((uint8_t)endState),
            mp_obj_new_int(useProfile)};
        mp_call_function_n_kw(method, 5, 0, args);
    }

    void startSpeedForDegrees(uint32_t degrees, int8_t speed, uint8_t maxPower, Lpf2::BrakingStyle endState, uint8_t useProfile = 0) override
    {
        if (self == MP_OBJ_NULL) return; // Python object finalised
        mp_obj_t method = mp_load_attr(self, MP_QSTR_startSpeedForDegrees);
        mp_obj_t args[5] = {
            mp_obj_new_int_from_uint(degrees),
            mp_obj_new_int(speed),
            mp_obj_new_int(maxPower),
            mp_obj_new_int((uint8_t)endState),
            mp_obj_new_int(useProfile)};
        mp_call_function_n_kw(method, 5, 0, args);
    }

    void gotoAbsPosition(int32_t absPos, uint8_t speed, uint8_t maxPower, Lpf2::BrakingStyle endState, uint8_t useProfile = 0) override
    {
        if (self == MP_OBJ_NULL) return; // Python object finalised
        mp_obj_t method = mp_load_attr(self, MP_QSTR_gotoAbsPosition);
        mp_obj_t args[5] = {
            mp_obj_new_int(absPos),
            mp_obj_new_int(speed),
            mp_obj_new_int(maxPower),
            mp_obj_new_int((uint8_t)endState),
            mp_obj_new_int(useProfile)};
        mp_call_function_n_kw(method, 5, 0, args);
    }
        
    void presetEncoder(int32_t pos) override
    {
        if (self == MP_OBJ_NULL) return; // Python object finalised
        mp_obj_t method = mp_load_attr(self, MP_QSTR_presetEncoder);
        mp_call_function_1(method, mp_obj_new_int(pos));
    }

    int setMode(uint8_t mode, float delta = 1.0f) override
    {
        if (self == MP_OBJ_NULL) return 1; // Python object finalised
        mp_obj_t method = mp_load_attr(self, MP_QSTR_setMode);
        mp_obj_t ret = mp_call_function_2(method, mp_obj_new_int(mode), mp_obj_new_float(delta));
        const int r = mp_obj_get_int(ret);
        if (r == 0)
            noteActiveMode(mode);
        return r;
    }

    int setModeCombo(uint8_t idx, const std::vector<float>& deltas = {}) override
    {
        if (self == MP_OBJ_NULL) return 1; // Python object finalised
        mp_obj_t method = mp_load_attr(self, MP_QSTR_setModeCombo);
        mp_obj_t tup = mp_obj_new_tuple(deltas.size(), nullptr);
        mp_obj_tuple_t *t = (mp_obj_tuple_t*)MP_OBJ_TO_PTR(tup);
        for (size_t i = 0; i < deltas.size(); ++i) {
            t->items[i] = mp_obj_new_float(deltas[i]);
        }
        mp_obj_t ret = mp_call_function_2(method, mp_obj_new_int(idx), tup);
        const int r = mp_obj_get_int(ret);
        if (r == 0)
            noteActiveCombo(idx);
        return r;
    }

    bool isDeviceConnected() override
    {
        if (self == MP_OBJ_NULL) return false; // Python object finalised
        mp_obj_t method = mp_load_attr(self, MP_QSTR_deviceConnected);
        mp_obj_t ret = mp_call_function_0(method);
        return mp_obj_is_true(ret);
    }

    /**
     * The Python subclass's optional `activeModes()` (a different name than
     * `getActiveModes`, like `deviceConnected` for isDeviceConnected, so the
     * inherited binding can't call back into here); without it, the modes
     * recorded by successful setMode() / setModeCombo() calls.
     */
    uint16_t getActiveModes() const override
    {
        if (self == MP_OBJ_NULL) return 0; // Python object finalised
        mp_obj_t dest[2];
        mp_load_method_maybe(self, MP_QSTR_activeModes, dest);
        if (dest[0] == MP_OBJ_NULL)
            return Lpf2::Port::getActiveModes();
        return (uint16_t)mp_obj_get_int(mp_call_method_n_kw(0, 0, dest));
    }
};