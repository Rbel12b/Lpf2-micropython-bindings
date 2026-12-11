#pragma once

#include "PyBridge.h"
#include "Lpf2/Port.hpp"

/**
 * A port made in Python (`class MyPort(lpf2.port)`). Each method goes to the
 * override of the Python class; without one, commands are ignored and nothing is
 * plugged in. See PyBridge for the tasks they run on.
 */
class PortTrampoline : public Lpf2::Port, public PyBridge
{
public:
    explicit PortTrampoline(mp_obj_t native) : PyBridge(native) {}

    void _update() override
    {
        // A few milliseconds later than the polling task wanted it, and it does
        // not wait: it sees what the last poll() has found.
        if (inPython())
            poll();
        else
            requestPoll();
    }

    void startPower(int8_t pw) override
    {
        if (!inPython())
            return defer([=, this] { startPower(pw); });
        Call<1> call;
        if (!find(MP_QSTR_startPower, call))
            return;
        call.args[0] = mp_obj_new_int(pw);
        run(call);
    }

    void setAccTime(uint16_t accTime, Lpf2::AccelerationProfile accProfile = 1) override
    {
        if (!inPython())
            return defer([=, this] { setAccTime(accTime, accProfile); });
        Call<2> call;
        if (!find(MP_QSTR_setAccTime, call))
            return;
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
            return;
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
            return;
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
            return;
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
            return;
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
            return;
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
            return;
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
            return 1;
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
            return 1;
        call.args[0] = mp_obj_new_int(mode);
        call.args[1] = mp_obj_new_float(delta);
        const int ret = toResult(run(call));
        if (ret == 0)
            noteActiveMode(mode);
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
            return 1;
        call.args[0] = mp_obj_new_int(idx);
        call.args[1] = mp_obj_new_tuple(deltas.size(), nullptr);
        auto *t = (mp_obj_tuple_t *)MP_OBJ_TO_PTR(call.args[1]);
        for (size_t i = 0; i < deltas.size(); ++i)
            t->items[i] = mp_obj_new_float(deltas[i]);
        const int ret = toResult(run(call));
        if (ret == 0)
            noteActiveCombo(idx);
        return ret;
    }

    /** The Python class's `deviceConnected()`. */
    bool isDeviceConnected() override
    {
        if (!inPython())
            return m_connected;
        Call<0> call;
        if (!find(MP_QSTR_deviceConnected, call))
            return false;
        // Must not raise: the caller holds a lock.
        const mp_obj_t ret = tryRun(call);
        return ret != MP_OBJ_NULL && mp_obj_is_true(ret);
    }

    /**
     * The Python class's optional `activeModes()`; without it, the modes
     * recorded by successful setMode() / setModeCombo() calls.
     */
    uint16_t getActiveModes() const override
    {
        if (!inPython())
            return m_active;
        Call<0> call;
        if (!find(MP_QSTR_activeModes, call))
            return Lpf2::Port::getActiveModes();
        const mp_obj_t ret = tryRun(call);
        return ret != MP_OBJ_NULL && mp_obj_is_int(ret) ? (uint16_t)mp_obj_get_int_truncated(ret) : 0;
    }

protected:
    void poll() override
    {
        Call<0> call;
        if (find(MP_QSTR_update, call))
            tryRun(call);
        m_connected = isDeviceConnected();
        m_active = getActiveModes();
    }

private:
    // For tasks that cannot ask Python.
    std::atomic<bool> m_connected = false;
    std::atomic<uint16_t> m_active = 0;
};
