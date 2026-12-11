#pragma once

#include "PyBridge.h"
#include "Lpf2/Virtual/Device.hpp"

/**
 * A device made in Python (`class MyMotor(lpf2.virtual.device)`). Each method goes
 * to the override of the Python class; without one, to GenericDevice, which logs
 * it or calls the writeData callback. See PyBridge for the tasks they run on.
 */
class VirtualDeviceTrampoline : public Lpf2::Virtual::GenericDevice, public PyBridge
{
public:
    VirtualDeviceTrampoline(mp_obj_t native, const Lpf2::DeviceDescriptor &desc)
        : Lpf2::Virtual::GenericDevice(desc), PyBridge(native) {}

    void startPower(int8_t pw) override
    {
        if (!inPython())
            return defer([=, this] { startPower(pw); });
        Call<1> call;
        if (!find(MP_QSTR_startPower, call))
            return GenericDevice::startPower(pw);
        call.args[0] = mp_obj_new_int(pw);
        run(call);
    }

    void setAccTime(uint16_t accTime, Lpf2::AccelerationProfile accProfile = 1) override
    {
        if (!inPython())
            return defer([=, this] { setAccTime(accTime, accProfile); });
        Call<2> call;
        if (!find(MP_QSTR_setAccTime, call))
            return GenericDevice::setAccTime(accTime, accProfile);
        call.args[0] = mp_obj_new_int(accTime);
        call.args[1] = mp_obj_new_int(accProfile);
        run(call);
    }

    void setDecTime(uint16_t decTime, Lpf2::AccelerationProfile decProfile = 1) override
    {
        if (!inPython())
            return defer([=, this] { setDecTime(decTime, decProfile); });
        Call<2> call;
        if (!find(MP_QSTR_setDecTime, call))
            return GenericDevice::setDecTime(decTime, decProfile);
        call.args[0] = mp_obj_new_int(decTime);
        call.args[1] = mp_obj_new_int(decProfile);
        run(call);
    }

    void startSpeed(int8_t speed, uint8_t maxPower, uint8_t useProfile = 0) override
    {
        if (!inPython())
            return defer([=, this] { startSpeed(speed, maxPower, useProfile); });
        Call<3> call;
        if (!find(MP_QSTR_startSpeed, call))
            return GenericDevice::startSpeed(speed, maxPower, useProfile);
        call.args[0] = mp_obj_new_int(speed);
        call.args[1] = mp_obj_new_int(maxPower);
        call.args[2] = mp_obj_new_int(useProfile);
        run(call);
    }

    void startSpeedForTime(uint16_t time, int8_t speed, uint8_t maxPower,
                           Lpf2::BrakingStyle endState, uint8_t useProfile = 0) override
    {
        if (!inPython())
            return defer([=, this] { startSpeedForTime(time, speed, maxPower, endState, useProfile); });
        Call<5> call;
        if (!find(MP_QSTR_startSpeedForTime, call))
            return GenericDevice::startSpeedForTime(time, speed, maxPower, endState, useProfile);
        call.args[0] = mp_obj_new_int(time);
        call.args[1] = mp_obj_new_int(speed);
        call.args[2] = mp_obj_new_int(maxPower);
        call.args[3] = mp_obj_new_int((uint8_t)endState);
        call.args[4] = mp_obj_new_int(useProfile);
        run(call);
    }

    void startSpeedForDegrees(uint32_t degrees, int8_t speed, uint8_t maxPower,
                              Lpf2::BrakingStyle endState, uint8_t useProfile = 0) override
    {
        if (!inPython())
            return defer([=, this] { startSpeedForDegrees(degrees, speed, maxPower, endState, useProfile); });
        Call<5> call;
        if (!find(MP_QSTR_startSpeedForDegrees, call))
            return GenericDevice::startSpeedForDegrees(degrees, speed, maxPower, endState, useProfile);
        call.args[0] = mp_obj_new_int_from_uint(degrees);
        call.args[1] = mp_obj_new_int(speed);
        call.args[2] = mp_obj_new_int(maxPower);
        call.args[3] = mp_obj_new_int((uint8_t)endState);
        call.args[4] = mp_obj_new_int(useProfile);
        run(call);
    }

    void gotoAbsPosition(int32_t absPos, uint8_t speed, uint8_t maxPower,
                         Lpf2::BrakingStyle endState, uint8_t useProfile = 0) override
    {
        if (!inPython())
            return defer([=, this] { gotoAbsPosition(absPos, speed, maxPower, endState, useProfile); });
        Call<5> call;
        if (!find(MP_QSTR_gotoAbsPosition, call))
            return GenericDevice::gotoAbsPosition(absPos, speed, maxPower, endState, useProfile);
        call.args[0] = mp_obj_new_int(absPos);
        call.args[1] = mp_obj_new_int(speed);
        call.args[2] = mp_obj_new_int(maxPower);
        call.args[3] = mp_obj_new_int((uint8_t)endState);
        call.args[4] = mp_obj_new_int(useProfile);
        run(call);
    }

    void presetEncoder(int32_t pos) override
    {
        if (!inPython())
            return defer([=, this] { presetEncoder(pos); });
        Call<1> call;
        if (!find(MP_QSTR_presetEncoder, call))
            return GenericDevice::presetEncoder(pos);
        call.args[0] = mp_obj_new_int(pos);
        run(call);
    }

    // Away from Python nobody can wait for the result: the data is taken.
    int writeData(uint8_t modeNum, const std::vector<uint8_t> &data) override
    {
        if (!inPython())
        {
            defer([=, this] { writeData(modeNum, data); });
            return 0;
        }
        Call<2> call;
        if (!find(MP_QSTR_writeData, call))
            return GenericDevice::writeData(modeNum, data);
        call.args[0] = mp_obj_new_int(modeNum);
        call.args[1] = mp_obj_new_bytes(data.data(), data.size());
        return toResult(run(call));
    }

    int setMode(uint8_t mode, float delta = 1.0f) override
    {
        if (!inPython())
        {
            defer([=, this] { setMode(mode, delta); });
            return 0;
        }
        Call<2> call;
        if (!find(MP_QSTR_setMode, call))
            return GenericDevice::setMode(mode, delta);
        call.args[0] = mp_obj_new_int(mode);
        call.args[1] = mp_obj_new_float(delta);
        const int ret = toResult(run(call));
        return ret;
    }

    int setModeCombo(uint8_t idx, const std::vector<float> &deltas = {}) override
    {
        if (!inPython())
        {
            defer([=, this] { setModeCombo(idx, deltas); });
            return 0;
        }
        Call<2> call;
        if (!find(MP_QSTR_setModeCombo, call))
            return GenericDevice::setModeCombo(idx, deltas);
        call.args[0] = mp_obj_new_int(idx);
        call.args[1] = mp_obj_new_tuple(deltas.size(), nullptr);
        auto *t = (mp_obj_tuple_t *)MP_OBJ_TO_PTR(call.args[1]);
        for (size_t i = 0; i < deltas.size(); ++i)
            t->items[i] = mp_obj_new_float(deltas[i]);
        const int ret = toResult(run(call));
        return ret;
    }
};
