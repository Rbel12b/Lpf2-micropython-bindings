extern "C" {
#include "py/runtime.h"
}

#include "mod_types.h"
#include "Port_tampoline.h"

#define SELF_TYPE mp_obj_lpf2_port_t

// Calls a port method that a Python subclass may override. On a port made in
// Python this is the inherited method, see PyBridge::inherited().
template <typename F>
static auto lpf2_port_call(void *self, qstr name, F &&f)
{
    auto *p = (SELF_TYPE *)self;
    if (p->is_trampoline && p->cpp_obj)
        return static_cast<PortTrampoline *>(p->cpp_obj)->inherited(name, f);
    return f();
}

// Build a typed device wrapper for the current device on `port`.
// Returns mp_const_none if no device is attached. Allocates a heap
// shared_ptr<Device> in the wrapper's `device` field, freed by __del__.
template <typename Wrapper>
static mp_obj_t lpf2_make_device_wrapper(mp_obj_t port_obj_in,
                                         const mp_obj_type_t *type,
                                         const std::shared_ptr<Lpf2::Device> &dev)
{
    auto *o = (Wrapper *)m_malloc_with_finaliser(sizeof(Wrapper));
    o->base.type = type;
    o->device = new std::shared_ptr<Lpf2::Device>(dev);
    o->port_ref = port_obj_in;
    o->follow = false;
    return MP_OBJ_FROM_PTR(o);
}

// Typed handle for port.device(cls): always a `cls` object, whatever is
// plugged in. Holds the port's device when it is of kind Cpp, else nothing;
// it picks up the right kind of device whenever one is plugged in later
// and quietly does nothing (readings 0) until then.
template <typename Wrapper, typename Cpp>
static mp_obj_t lpf2_make_typed_handle(mp_obj_t port_obj_in,
                                       Lpf2::Port *port,
                                       const mp_obj_type_t *type)
{
    std::shared_ptr<Lpf2::Device> dev = port->device();
    if (dev && !dev->hasCapability(Cpp::CAP))
        dev = nullptr;
    auto *o = (Wrapper *)m_malloc_with_finaliser(sizeof(Wrapper));
    o->base.type = type;
    o->device = new std::shared_ptr<Lpf2::Device>(dev);
    o->port_ref = port_obj_in;
    o->follow = true;
    return MP_OBJ_FROM_PTR(o);
}

static mp_obj_t lpf2_port_make_typed_device_obj(mp_obj_t port_obj_in, Lpf2::Port *port, mp_obj_t cls)
{
    if (cls == MP_OBJ_FROM_PTR(&lpf2_encoder_motor_type))
        return lpf2_make_typed_handle<mp_obj_lpf2_encoder_motor_t, Lpf2::Devices::EncoderMotor>(
            port_obj_in, port, &lpf2_encoder_motor_type);
    if (cls == MP_OBJ_FROM_PTR(&lpf2_basic_motor_type))
        return lpf2_make_typed_handle<mp_obj_lpf2_basic_motor_t, Lpf2::Devices::BasicMotor>(
            port_obj_in, port, &lpf2_basic_motor_type);
    if (cls == MP_OBJ_FROM_PTR(&lpf2_color_distance_sensor_type))
        return lpf2_make_typed_handle<mp_obj_lpf2_color_distance_sensor_t, Lpf2::Devices::ColorDistanceSensor>(
            port_obj_in, port, &lpf2_color_distance_sensor_type);
    if (cls == MP_OBJ_FROM_PTR(&lpf2_color_sensor_type))
        return lpf2_make_typed_handle<mp_obj_lpf2_color_sensor_t, Lpf2::Devices::TechnicColorSensor>(
            port_obj_in, port, &lpf2_color_sensor_type);
    if (cls == MP_OBJ_FROM_PTR(&lpf2_distance_sensor_type))
        return lpf2_make_typed_handle<mp_obj_lpf2_distance_sensor_t, Lpf2::Devices::TechnicDistanceSensor>(
            port_obj_in, port, &lpf2_distance_sensor_type);
    if (cls == MP_OBJ_FROM_PTR(&lpf2_hub_led_type))
        return lpf2_make_typed_handle<mp_obj_lpf2_hub_led_t, Lpf2::Devices::HubLED>(
            port_obj_in, port, &lpf2_hub_led_type);
    if (cls == MP_OBJ_FROM_PTR(&lpf2_accelerometer_type))
        return lpf2_make_typed_handle<mp_obj_lpf2_accelerometer_t, Lpf2::Devices::HubAccelerometer>(
            port_obj_in, port, &lpf2_accelerometer_type);
    if (cls == MP_OBJ_FROM_PTR(&lpf2_gyroscope_type))
        return lpf2_make_typed_handle<mp_obj_lpf2_gyroscope_t, Lpf2::Devices::HubGyroscope>(
            port_obj_in, port, &lpf2_gyroscope_type);
#if LPF2_HAS_PORT_EXPANDER
    if (cls == MP_OBJ_FROM_PTR(&lpf2_port_expander_type))
        return lpf2_make_typed_handle<mp_obj_lpf2_port_expander_dev_t, Lpf2::Devices::PortExpander>(
            port_obj_in, port, &lpf2_port_expander_type);
#endif
    mp_raise_TypeError(MP_ERROR_TEXT("device(): expected a class from lpf2.devices"));
}

static mp_obj_t lpf2_port_make_device_obj(mp_obj_t port_obj_in, Lpf2::Port *port)
{
    std::shared_ptr<Lpf2::Device> dev = port->device();
    if (!dev)
        return mp_const_none;

    if (dev->hasCapability(Lpf2::Devices::EncoderMotor::CAP))
        return lpf2_make_device_wrapper<mp_obj_lpf2_encoder_motor_t>(
            port_obj_in, &lpf2_encoder_motor_type, dev);
    if (dev->hasCapability(Lpf2::Devices::BasicMotor::CAP))
        return lpf2_make_device_wrapper<mp_obj_lpf2_basic_motor_t>(
            port_obj_in, &lpf2_basic_motor_type, dev);
    if (dev->hasCapability(Lpf2::Devices::ColorDistanceSensor::CAP))
        return lpf2_make_device_wrapper<mp_obj_lpf2_color_distance_sensor_t>(
            port_obj_in, &lpf2_color_distance_sensor_type, dev);
    if (dev->hasCapability(Lpf2::Devices::TechnicColorSensor::CAP))
        return lpf2_make_device_wrapper<mp_obj_lpf2_color_sensor_t>(
            port_obj_in, &lpf2_color_sensor_type, dev);
    if (dev->hasCapability(Lpf2::Devices::TechnicDistanceSensor::CAP))
        return lpf2_make_device_wrapper<mp_obj_lpf2_distance_sensor_t>(
            port_obj_in, &lpf2_distance_sensor_type, dev);
    if (dev->hasCapability(Lpf2::Devices::HubLED::CAP))
        return lpf2_make_device_wrapper<mp_obj_lpf2_hub_led_t>(
            port_obj_in, &lpf2_hub_led_type, dev);
    if (dev->hasCapability(Lpf2::Devices::HubAccelerometer::CAP))
        return lpf2_make_device_wrapper<mp_obj_lpf2_accelerometer_t>(
            port_obj_in, &lpf2_accelerometer_type, dev);
    if (dev->hasCapability(Lpf2::Devices::HubGyroscope::CAP))
        return lpf2_make_device_wrapper<mp_obj_lpf2_gyroscope_t>(
            port_obj_in, &lpf2_gyroscope_type, dev);
#if LPF2_HAS_PORT_EXPANDER
    if (dev->hasCapability(Lpf2::Devices::PortExpander::CAP))
        return lpf2_make_device_wrapper<mp_obj_lpf2_port_expander_dev_t>(
            port_obj_in, &lpf2_port_expander_type, dev);
#endif
    return mp_const_none;
}

void lpf2_port_bind(mp_obj_t port)
{
    mp_obj_t native = lpf2_cast_to_native_base(port, &lpf2_port_type);
    if (native == MP_OBJ_NULL || native == port)
        return;
    auto *self = (SELF_TYPE *)MP_OBJ_TO_PTR(native);
    if (!self->is_trampoline || !self->cpp_obj)
        return;
    self->parent_ref = port;
    static_cast<PortTrampoline *>(self->cpp_obj)->bind(port);
}

extern "C" {
static mp_obj_t lpf2_port_make_new(const mp_obj_type_t *type,
                                    size_t n_args,
                                    size_t n_kw,
                                    const mp_obj_t *args)
{

    SELF_TYPE *o = (SELF_TYPE*)m_malloc_with_finaliser(sizeof(SELF_TYPE));
    o->base.type = type;

    auto *trampoline = new PortTrampoline(MP_OBJ_FROM_PTR(o));
    o->cpp_obj = trampoline;
    o->shared = new std::shared_ptr<Lpf2::Port>(o->cpp_obj);
    o->is_trampoline = true;
    o->parent_ref = lpf2_instance_in_init(args);
    if (o->parent_ref != MP_OBJ_NULL)
        trampoline->bind(o->parent_ref);
    PyBridge::enlist(trampoline, *o->shared);
    lpf2_reg_add<Lpf2::Port>(o->cpp_obj);

    return MP_OBJ_FROM_PTR(o);
}

#define DEFINE_PORT_METHOD(name, method, fun_obj_def) LPF2_DEFINE_METHOD(port_##name, method, fun_obj_def)
#define DEFINE_PORT_METHOD_VAR_BETWEEN(name, method, min_args, max_args) LPF2_DEFINE_METHOD_VAR_BETWEEN(port_##name,  method, min_args, max_args)


DEFINE_PORT_METHOD(update, (mp_obj_t self_in)
{
    lpf2_port_call(MP_OBJ_TO_PTR(self_in), MP_QSTR_update, [&] { GET_SELF_CPP()->update(); });
    return mp_const_none;
},
MP_DEFINE_CONST_FUN_OBJ_1);

DEFINE_PORT_METHOD(init, (mp_obj_t self_in)
{
    GET_SELF_CPP()->init();
    return mp_const_none;
},
MP_DEFINE_CONST_FUN_OBJ_1);

// device() -> current device (or None); device(cls) -> typed handle.
DEFINE_PORT_METHOD_VAR_BETWEEN(device,
{
    mp_obj_t self_in = args[0];
    if (n_args < 2 || args[1] == mp_const_none)
        return lpf2_port_make_device_obj(self_in, GET_SELF_CPP());
    return lpf2_port_make_typed_device_obj(self_in, GET_SELF_CPP(), args[1]);
},
1, 2);

DEFINE_PORT_METHOD(write_data, (mp_obj_t self_in,
                                           mp_obj_t mode_in,
                                           mp_obj_t buf_in) {
    mp_buffer_info_t buf;
    mp_get_buffer_raise(buf_in, &buf, MP_BUFFER_READ);

    std::vector<uint8_t> data(
        (uint8_t*)buf.buf,
        (uint8_t*)buf.buf + buf.len
    );

    const uint8_t mode = mp_obj_get_int(mode_in);
    int ret = lpf2_port_call(MP_OBJ_TO_PTR(self_in), MP_QSTR_writeData, [&] { return GET_SELF_CPP()->writeData(mode, data); });

    return mp_obj_new_int(ret);
},
MP_DEFINE_CONST_FUN_OBJ_3);

DEFINE_PORT_METHOD(start_power, (mp_obj_t self_in, mp_obj_t pw)
{
    const int8_t power = mp_obj_get_int_truncated(pw);
    lpf2_port_call(MP_OBJ_TO_PTR(self_in), MP_QSTR_startPower, [&] { GET_SELF_CPP()->startPower(power); });
    return mp_const_none;
},
MP_DEFINE_CONST_FUN_OBJ_2);

DEFINE_PORT_METHOD(set_acc_time, (mp_obj_t self_in, mp_obj_t time, mp_obj_t profile)
{
    const uint16_t ms = mp_obj_get_uint(time);
    const auto prof = (Lpf2::AccelerationProfile)mp_obj_get_uint(profile);
    lpf2_port_call(MP_OBJ_TO_PTR(self_in), MP_QSTR_setAccTime, [&] { GET_SELF_CPP()->setAccTime(ms, prof); });
    return mp_const_none;
},
MP_DEFINE_CONST_FUN_OBJ_3);

DEFINE_PORT_METHOD(set_dec_time, (mp_obj_t self_in, mp_obj_t time, mp_obj_t profile)
{
    const uint16_t ms = mp_obj_get_uint(time);
    const auto prof = (Lpf2::AccelerationProfile)mp_obj_get_uint(profile);
    lpf2_port_call(MP_OBJ_TO_PTR(self_in), MP_QSTR_setDecTime, [&] { GET_SELF_CPP()->setDecTime(ms, prof); });
    return mp_const_none;
},
MP_DEFINE_CONST_FUN_OBJ_3);

DEFINE_PORT_METHOD_VAR_BETWEEN(start_speed,
{
    void *self_in = MP_OBJ_TO_PTR(args[0]);

    int8_t speed       = n_args > 1 ? (int8_t) mp_obj_get_int(args[1]) : 100;
    uint8_t maxPower   = n_args > 2 ? (uint8_t) mp_obj_get_uint(args[2]) : 100;
    uint8_t useProfile = n_args > 3 ? (uint8_t) mp_obj_get_uint(args[3]) : 0;
    lpf2_port_call(MP_OBJ_TO_PTR(self_in), MP_QSTR_startSpeed, [&] { GET_SELF_CPP()->startSpeed(speed, maxPower, useProfile); });
    return mp_const_none;
},
1, 4);

DEFINE_PORT_METHOD_VAR_BETWEEN(start_speed_for_time,
{
    void *self_in = MP_OBJ_TO_PTR(args[0]);

    uint16_t time      = (uint16_t) mp_obj_get_uint(args[1]);
    int8_t speed       = n_args > 2 ? (int8_t) mp_obj_get_int(args[2]) : 100;
    uint8_t maxPower   = n_args > 3 ? (uint8_t) mp_obj_get_uint(args[3]) : 100;
    Lpf2::BrakingStyle endState = n_args > 4 ? (Lpf2::BrakingStyle) mp_obj_get_uint(args[4]) : Lpf2::BrakingStyle::FLOAT;
    uint8_t useProfile = n_args > 5 ? (uint8_t) mp_obj_get_uint(args[5]) : 0;

    lpf2_port_call(MP_OBJ_TO_PTR(self_in), MP_QSTR_startSpeedForTime, [&] { GET_SELF_CPP()->startSpeedForTime(time, speed, maxPower, endState, useProfile); });
    return mp_const_none;
},
2, 6);

DEFINE_PORT_METHOD_VAR_BETWEEN(start_speed_for_degrees,
{
    void *self_in = MP_OBJ_TO_PTR(args[0]);

    uint32_t degrees   = (uint32_t) mp_obj_get_ll(args[1]);
    int8_t speed       = n_args > 2 ? (int8_t) mp_obj_get_int(args[2]) : 100;
    uint8_t maxPower   = n_args > 3 ? (uint8_t) mp_obj_get_uint(args[3]) : 100;
    Lpf2::BrakingStyle endState = n_args > 4 ? (Lpf2::BrakingStyle) mp_obj_get_uint(args[4]) : Lpf2::BrakingStyle::FLOAT;
    uint8_t useProfile = n_args > 5 ? (uint8_t) mp_obj_get_uint(args[5]) : 0;

    lpf2_port_call(MP_OBJ_TO_PTR(self_in), MP_QSTR_startSpeedForDegrees, [&] { GET_SELF_CPP()->startSpeedForDegrees(degrees, speed, maxPower, endState, useProfile); });
    return mp_const_none;
},
2, 6);

DEFINE_PORT_METHOD_VAR_BETWEEN(goto_abs_pos,
{
    void *self_in = MP_OBJ_TO_PTR(args[0]);

    int32_t absPos     = (int32_t)  mp_obj_get_ll(args[1]);
    uint8_t speed      = n_args > 2 ? (uint8_t) mp_obj_get_uint(args[2]) : 100;
    uint8_t maxPower   = n_args > 3 ? (uint8_t) mp_obj_get_uint(args[3]) : 100;
    Lpf2::BrakingStyle endState = n_args > 4 ? (Lpf2::BrakingStyle) mp_obj_get_uint(args[4]) : Lpf2::BrakingStyle::FLOAT;
    uint8_t useProfile = n_args > 5 ? (uint8_t) mp_obj_get_uint(args[5]) : 0;

    lpf2_port_call(MP_OBJ_TO_PTR(self_in), MP_QSTR_gotoAbsPosition, [&] { GET_SELF_CPP()->gotoAbsPosition(absPos, speed, maxPower, endState, useProfile); });
    return mp_const_none;
},
2, 6);

DEFINE_PORT_METHOD(preset_encoder, (mp_obj_t self_in, mp_obj_t pos)
{
    const int32_t position = mp_obj_get_ll(pos);
    lpf2_port_call(MP_OBJ_TO_PTR(self_in), MP_QSTR_presetEncoder, [&] { GET_SELF_CPP()->presetEncoder(position); });
    return mp_const_none;
},
MP_DEFINE_CONST_FUN_OBJ_2);

DEFINE_PORT_METHOD(set_rgb_color_idx, (mp_obj_t self_in, mp_obj_t idx)
{
    GET_SELF_CPP()->setRgbColorIdx((Lpf2::ColorIDX)mp_obj_get_uint(idx));
    return mp_const_none;
},
MP_DEFINE_CONST_FUN_OBJ_2);

DEFINE_PORT_METHOD_VAR_BETWEEN(set_rgb_color,
{
    void *self_in = MP_OBJ_TO_PTR(args[0]);

    uint8_t r = (uint8_t)mp_obj_get_uint(args[1]);
    uint8_t g = (uint8_t)mp_obj_get_uint(args[2]);
    uint8_t b = (uint8_t)mp_obj_get_uint(args[3]);
    GET_SELF_CPP()->setRgbColor(r, g, b);
    return mp_const_none;
},
4, 4);

DEFINE_PORT_METHOD_VAR_BETWEEN(set_mode,
{
    void *self_in = MP_OBJ_TO_PTR(args[0]);

    uint8_t mode = (uint8_t) mp_obj_get_uint(args[1]);
    float delta = n_args > 2 ? mp_obj_get_float(args[2]) : 1.0f;
    int ret = lpf2_port_call(MP_OBJ_TO_PTR(self_in), MP_QSTR_setMode, [&] { return GET_SELF_CPP()->setMode(mode, delta); });
    return mp_obj_new_int(ret);
},
2, 3);

DEFINE_PORT_METHOD_VAR_BETWEEN(set_mode_combo,
{
    void *self_in = MP_OBJ_TO_PTR(args[0]);

    uint8_t idx = (uint8_t) mp_obj_get_uint(args[1]);
    std::vector<float> deltas;
    if (n_args > 2) {
        mp_obj_t *items;
        size_t len;
        mp_obj_get_array(args[2], &len, &items);
        deltas.reserve(len);
        for (size_t i = 0; i < len; ++i) {
            deltas.push_back(mp_obj_get_float(items[i]));
        }
    }
    int ret = lpf2_port_call(MP_OBJ_TO_PTR(self_in), MP_QSTR_setModeCombo, [&] { return GET_SELF_CPP()->setModeCombo(idx, deltas); });
    return mp_obj_new_int(ret);
},
2, 3);

DEFINE_PORT_METHOD_VAR_BETWEEN(disable,
{
    void *self_in = MP_OBJ_TO_PTR(args[0]);
    bool d = n_args > 1 ? mp_obj_is_true(args[1]) : true;
    GET_SELF_CPP()->disable(d);
    return mp_const_none;
},
1, 2);

DEFINE_PORT_METHOD(enable, (mp_obj_t self_in)
{
    GET_SELF_CPP()->enable();
    return mp_const_none;
},
MP_DEFINE_CONST_FUN_OBJ_1);

DEFINE_PORT_METHOD(is_disabled, (mp_obj_t self_in)
{
    return mp_obj_new_bool(GET_SELF_CPP()->isDisabled());
},
MP_DEFINE_CONST_FUN_OBJ_1);

DEFINE_PORT_METHOD(is_device_connected, (mp_obj_t self_in)
{
    return mp_obj_new_bool(GET_SELF_CPP()->isDeviceConnected());
},
MP_DEFINE_CONST_FUN_OBJ_1);

DEFINE_PORT_METHOD(get_value, (mp_obj_t self_in, mp_obj_t mode, mp_obj_t dataSet)
{
    float ret = GET_SELF_CPP()->getValue((uint8_t)mp_obj_get_uint(mode), (uint8_t)mp_obj_get_uint(dataSet));
    return mp_obj_new_float(ret);
},
MP_DEFINE_CONST_FUN_OBJ_3);

DEFINE_PORT_METHOD(get_value_str, (mp_obj_t self_in, mp_obj_t mode)
{
    std::string s = GET_SELF_CPP()->getValueStr((uint8_t)mp_obj_get_uint(mode));
    return mp_obj_new_str(s.c_str(), s.length());
},
MP_DEFINE_CONST_FUN_OBJ_2);

DEFINE_PORT_METHOD(get_device_type, (mp_obj_t self_in)
{
    return mp_obj_new_int_from_uint((int)GET_SELF_CPP()->getDeviceType());
},
MP_DEFINE_CONST_FUN_OBJ_1);

DEFINE_PORT_METHOD(get_mode_count, (mp_obj_t self_in)
{
    return mp_obj_new_int_from_uint(GET_SELF_CPP()->getModeCount());
},
MP_DEFINE_CONST_FUN_OBJ_1);

DEFINE_PORT_METHOD(get_view_count, (mp_obj_t self_in)
{
    return mp_obj_new_int_from_uint(GET_SELF_CPP()->getViewCount());
},
MP_DEFINE_CONST_FUN_OBJ_1);

static mp_obj_t lpf2_port_get_mode(mp_obj_t self_in, mp_obj_t num)
{
    auto self = GET_SELF_CPP();
    auto& modes = self->getModes();
    uint8_t modeNum = mp_obj_get_uint(num);
    if (modeNum >= modes.size())
    {
        return mp_const_none;
    }
    mp_obj_lpf2_mode_t *mode = (mp_obj_lpf2_mode_t*)m_malloc_with_finaliser(sizeof(mp_obj_lpf2_mode_t));
    mode->base.type = &lpf2_mode_type;
    mode->cpp_obj = new Lpf2::Mode(modes[modeNum]);
    mode->owned = true; // owned by the mode
    return MP_OBJ_FROM_PTR(mode);
};
MP_DEFINE_CONST_FUN_OBJ_2(lpf2_port_get_mode_obj, lpf2_port_get_mode);

DEFINE_PORT_METHOD(get_active_modes, (mp_obj_t self_in)
{
    return mp_obj_new_int_from_uint(GET_SELF_CPP()->getActiveModes());
},
MP_DEFINE_CONST_FUN_OBJ_1);

DEFINE_PORT_METHOD(get_mode_combo_count, (mp_obj_t self_in)
{
    return mp_obj_new_int_from_uint(GET_SELF_CPP()->getModeComboCount());
},
MP_DEFINE_CONST_FUN_OBJ_1);

DEFINE_PORT_METHOD(get_mode_combo, (mp_obj_t self_in, mp_obj_t combo)
{
    return mp_obj_new_int_from_uint(GET_SELF_CPP()->getModeCombo((uint8_t)mp_obj_get_uint(combo)));
},
MP_DEFINE_CONST_FUN_OBJ_2);

DEFINE_PORT_METHOD(get_input_modes, (mp_obj_t self_in)
{
    return mp_obj_new_int_from_uint(GET_SELF_CPP()->getInputModes());
},
MP_DEFINE_CONST_FUN_OBJ_1);

DEFINE_PORT_METHOD(get_output_modes, (mp_obj_t self_in)
{
    return mp_obj_new_int_from_uint(GET_SELF_CPP()->getOutputModes());
},
MP_DEFINE_CONST_FUN_OBJ_1);

DEFINE_PORT_METHOD(get_capabilities, (mp_obj_t self_in)
{
    return mp_obj_new_int_from_uint(GET_SELF_CPP()->getCapabilities());
},
MP_DEFINE_CONST_FUN_OBJ_1);

DEFINE_PORT_METHOD(get_info_str, (mp_obj_t self_in)
{
    std::string s = GET_SELF_CPP()->getInfoStr();
    return mp_obj_new_str(s.c_str(), s.length());
},
MP_DEFINE_CONST_FUN_OBJ_1);

DEFINE_PORT_METHOD(speed_to_raw, (mp_obj_t self_in, mp_obj_t speed)
{
    return mp_obj_new_int_from_uint((int)Lpf2::Port::speedToRaw((int8_t)mp_obj_get_int(speed)));
},
MP_DEFINE_CONST_FUN_OBJ_2);

DEFINE_PORT_METHOD(raw_to_speed, (mp_obj_t self_in, mp_obj_t raw)
{
    return mp_obj_new_int((int)Lpf2::Port::rawToSpeed((uint8_t)mp_obj_get_uint(raw)));
},
MP_DEFINE_CONST_FUN_OBJ_2);

DEFINE_PORT_METHOD(del, (mp_obj_t self_in)
{
    auto self = GET_SELF();
    LPF2_LOG_V("Deleting Port, shared: %s", self->shared ? "true" : "false");
    lpf2_port_release(MP_OBJ_FROM_PTR(self));
    return mp_const_none;
},
MP_DEFINE_CONST_FUN_OBJ_1);

static const mp_rom_map_elem_t lpf2_port_locals_table[] = {
    {MP_ROM_QSTR(MP_QSTR___del__), MP_ROM_PTR(&LPF2_GET_PORT_METHOD_OBJ(del))},
    {MP_ROM_QSTR(MP_QSTR_init), MP_ROM_PTR(&LPF2_GET_PORT_METHOD_OBJ(init))},
    {MP_ROM_QSTR(MP_QSTR_device), MP_ROM_PTR(&LPF2_GET_PORT_METHOD_OBJ(device))},
    {MP_ROM_QSTR(MP_QSTR_update), MP_ROM_PTR(&LPF2_GET_PORT_METHOD_OBJ(update))},
    {MP_ROM_QSTR(MP_QSTR_writeData), MP_ROM_PTR(&LPF2_GET_PORT_METHOD_OBJ(write_data))},
    {MP_ROM_QSTR(MP_QSTR_startPower), MP_ROM_PTR(&LPF2_GET_PORT_METHOD_OBJ(start_power))},
    {MP_ROM_QSTR(MP_QSTR_setAccTime), MP_ROM_PTR(&LPF2_GET_PORT_METHOD_OBJ(set_acc_time))},
    {MP_ROM_QSTR(MP_QSTR_setDecTime), MP_ROM_PTR(&LPF2_GET_PORT_METHOD_OBJ(set_dec_time))},
    {MP_ROM_QSTR(MP_QSTR_startSpeed), MP_ROM_PTR(&LPF2_GET_PORT_METHOD_OBJ(start_speed))},
    {MP_ROM_QSTR(MP_QSTR_startSpeedForTime), MP_ROM_PTR(&LPF2_GET_PORT_METHOD_OBJ(start_speed_for_time))},
    {MP_ROM_QSTR(MP_QSTR_startSpeedForDegrees), MP_ROM_PTR(&LPF2_GET_PORT_METHOD_OBJ(start_speed_for_degrees))},
    {MP_ROM_QSTR(MP_QSTR_gotoAbsPosition), MP_ROM_PTR(&LPF2_GET_PORT_METHOD_OBJ(goto_abs_pos))},
    {MP_ROM_QSTR(MP_QSTR_presetEncoder), MP_ROM_PTR(&LPF2_GET_PORT_METHOD_OBJ(preset_encoder))},
    {MP_ROM_QSTR(MP_QSTR_setRgbColorIdx), MP_ROM_PTR(&LPF2_GET_PORT_METHOD_OBJ(set_rgb_color_idx))},
    {MP_ROM_QSTR(MP_QSTR_setRgbColor), MP_ROM_PTR(&LPF2_GET_PORT_METHOD_OBJ(set_rgb_color))},
    {MP_ROM_QSTR(MP_QSTR_setMode), MP_ROM_PTR(&LPF2_GET_PORT_METHOD_OBJ(set_mode))},
    {MP_ROM_QSTR(MP_QSTR_setModeCombo), MP_ROM_PTR(&LPF2_GET_PORT_METHOD_OBJ(set_mode_combo))},
    {MP_ROM_QSTR(MP_QSTR_disable), MP_ROM_PTR(&LPF2_GET_PORT_METHOD_OBJ(disable))},
    {MP_ROM_QSTR(MP_QSTR_enable), MP_ROM_PTR(&LPF2_GET_PORT_METHOD_OBJ(enable))},
    {MP_ROM_QSTR(MP_QSTR_isDisabled), MP_ROM_PTR(&LPF2_GET_PORT_METHOD_OBJ(is_disabled))},
    {MP_ROM_QSTR(MP_QSTR_isDeviceConnected), MP_ROM_PTR(&LPF2_GET_PORT_METHOD_OBJ(is_device_connected))},
    {MP_ROM_QSTR(MP_QSTR_getValue), MP_ROM_PTR(&LPF2_GET_PORT_METHOD_OBJ(get_value))},
    {MP_ROM_QSTR(MP_QSTR_getValueStr), MP_ROM_PTR(&LPF2_GET_PORT_METHOD_OBJ(get_value_str))},
    {MP_ROM_QSTR(MP_QSTR_getDeviceType), MP_ROM_PTR(&LPF2_GET_PORT_METHOD_OBJ(get_device_type))},
    {MP_ROM_QSTR(MP_QSTR_getModeCount), MP_ROM_PTR(&LPF2_GET_PORT_METHOD_OBJ(get_mode_count))},
    {MP_ROM_QSTR(MP_QSTR_getViewCount), MP_ROM_PTR(&LPF2_GET_PORT_METHOD_OBJ(get_view_count))},
    {MP_ROM_QSTR(MP_QSTR_getMode), MP_ROM_PTR(&LPF2_GET_PORT_METHOD_OBJ(get_mode))},
    {MP_ROM_QSTR(MP_QSTR_getModeComboCount), MP_ROM_PTR(&LPF2_GET_PORT_METHOD_OBJ(get_mode_combo_count))},
    {MP_ROM_QSTR(MP_QSTR_getModeCombo), MP_ROM_PTR(&LPF2_GET_PORT_METHOD_OBJ(get_mode_combo))},
    {MP_ROM_QSTR(MP_QSTR_getActiveModes), MP_ROM_PTR(&LPF2_GET_PORT_METHOD_OBJ(get_active_modes))},
    {MP_ROM_QSTR(MP_QSTR_getInputModes), MP_ROM_PTR(&LPF2_GET_PORT_METHOD_OBJ(get_input_modes))},
    {MP_ROM_QSTR(MP_QSTR_getOutputModes), MP_ROM_PTR(&LPF2_GET_PORT_METHOD_OBJ(get_output_modes))},
    {MP_ROM_QSTR(MP_QSTR_getCapabilities), MP_ROM_PTR(&LPF2_GET_PORT_METHOD_OBJ(get_capabilities))},
    {MP_ROM_QSTR(MP_QSTR_getInfoStr), MP_ROM_PTR(&LPF2_GET_PORT_METHOD_OBJ(get_info_str))},
    {MP_ROM_QSTR(MP_QSTR_speedToRaw), MP_ROM_PTR(&LPF2_GET_PORT_METHOD_OBJ(speed_to_raw))},
    {MP_ROM_QSTR(MP_QSTR_rawToSpeed), MP_ROM_PTR(&LPF2_GET_PORT_METHOD_OBJ(raw_to_speed))},
};

static MP_DEFINE_CONST_DICT(lpf2_port_locals_dict, lpf2_port_locals_table);

MP_DEFINE_CONST_OBJ_TYPE(
    lpf2_port_type,
    MP_QSTR_port,
    MP_TYPE_FLAG_NONE,
    make_new, (void*)lpf2_port_make_new,
    locals_dict, &lpf2_port_locals_dict
);

static mp_obj_t lpf2_local_port_force_device_type(mp_obj_t self_in, mp_obj_t type_in)
{
    auto *self = (SELF_TYPE *)MP_OBJ_TO_PTR(self_in);
    if (self->is_trampoline) {
        mp_raise_msg(&mp_type_TypeError,
                     MP_ERROR_TEXT("forceDeviceType is only valid on native Local::Port"));
    }
    auto *local = static_cast<Lpf2::Local::Port *>(self->cpp_obj);
    local->forceDeviceType((Lpf2::DeviceType)mp_obj_get_int(type_in));
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_2(lpf2_local_port_force_device_type_obj,
                                 lpf2_local_port_force_device_type);

static const mp_rom_map_elem_t lpf2_local_port_locals_table[] = {
    {MP_ROM_QSTR(MP_QSTR___del__), MP_ROM_PTR(&LPF2_GET_PORT_METHOD_OBJ(del))},
    {MP_ROM_QSTR(MP_QSTR_init), MP_ROM_PTR(&LPF2_GET_PORT_METHOD_OBJ(init))},
    {MP_ROM_QSTR(MP_QSTR_device), MP_ROM_PTR(&LPF2_GET_PORT_METHOD_OBJ(device))},
    {MP_ROM_QSTR(MP_QSTR_update), MP_ROM_PTR(&LPF2_GET_PORT_METHOD_OBJ(update))},
    {MP_ROM_QSTR(MP_QSTR_writeData), MP_ROM_PTR(&LPF2_GET_PORT_METHOD_OBJ(write_data))},
    {MP_ROM_QSTR(MP_QSTR_startPower), MP_ROM_PTR(&LPF2_GET_PORT_METHOD_OBJ(start_power))},
    {MP_ROM_QSTR(MP_QSTR_setAccTime), MP_ROM_PTR(&LPF2_GET_PORT_METHOD_OBJ(set_acc_time))},
    {MP_ROM_QSTR(MP_QSTR_setDecTime), MP_ROM_PTR(&LPF2_GET_PORT_METHOD_OBJ(set_dec_time))},
    {MP_ROM_QSTR(MP_QSTR_startSpeed), MP_ROM_PTR(&LPF2_GET_PORT_METHOD_OBJ(start_speed))},
    {MP_ROM_QSTR(MP_QSTR_startSpeedForTime), MP_ROM_PTR(&LPF2_GET_PORT_METHOD_OBJ(start_speed_for_time))},
    {MP_ROM_QSTR(MP_QSTR_startSpeedForDegrees), MP_ROM_PTR(&LPF2_GET_PORT_METHOD_OBJ(start_speed_for_degrees))},
    {MP_ROM_QSTR(MP_QSTR_gotoAbsPosition), MP_ROM_PTR(&LPF2_GET_PORT_METHOD_OBJ(goto_abs_pos))},
    {MP_ROM_QSTR(MP_QSTR_presetEncoder), MP_ROM_PTR(&LPF2_GET_PORT_METHOD_OBJ(preset_encoder))},
    {MP_ROM_QSTR(MP_QSTR_setRgbColorIdx), MP_ROM_PTR(&LPF2_GET_PORT_METHOD_OBJ(set_rgb_color_idx))},
    {MP_ROM_QSTR(MP_QSTR_setRgbColor), MP_ROM_PTR(&LPF2_GET_PORT_METHOD_OBJ(set_rgb_color))},
    {MP_ROM_QSTR(MP_QSTR_setMode), MP_ROM_PTR(&LPF2_GET_PORT_METHOD_OBJ(set_mode))},
    {MP_ROM_QSTR(MP_QSTR_setModeCombo), MP_ROM_PTR(&LPF2_GET_PORT_METHOD_OBJ(set_mode_combo))},
    {MP_ROM_QSTR(MP_QSTR_disable), MP_ROM_PTR(&LPF2_GET_PORT_METHOD_OBJ(disable))},
    {MP_ROM_QSTR(MP_QSTR_enable), MP_ROM_PTR(&LPF2_GET_PORT_METHOD_OBJ(enable))},
    {MP_ROM_QSTR(MP_QSTR_isDisabled), MP_ROM_PTR(&LPF2_GET_PORT_METHOD_OBJ(is_disabled))},
    {MP_ROM_QSTR(MP_QSTR_isDeviceConnected), MP_ROM_PTR(&LPF2_GET_PORT_METHOD_OBJ(is_device_connected))},
    {MP_ROM_QSTR(MP_QSTR_getValue), MP_ROM_PTR(&LPF2_GET_PORT_METHOD_OBJ(get_value))},
    {MP_ROM_QSTR(MP_QSTR_getValueStr), MP_ROM_PTR(&LPF2_GET_PORT_METHOD_OBJ(get_value_str))},
    {MP_ROM_QSTR(MP_QSTR_getDeviceType), MP_ROM_PTR(&LPF2_GET_PORT_METHOD_OBJ(get_device_type))},
    {MP_ROM_QSTR(MP_QSTR_getModeCount), MP_ROM_PTR(&LPF2_GET_PORT_METHOD_OBJ(get_mode_count))},
    {MP_ROM_QSTR(MP_QSTR_getViewCount), MP_ROM_PTR(&LPF2_GET_PORT_METHOD_OBJ(get_view_count))},
    {MP_ROM_QSTR(MP_QSTR_getMode), MP_ROM_PTR(&LPF2_GET_PORT_METHOD_OBJ(get_mode))},
    {MP_ROM_QSTR(MP_QSTR_getModeComboCount), MP_ROM_PTR(&LPF2_GET_PORT_METHOD_OBJ(get_mode_combo_count))},
    {MP_ROM_QSTR(MP_QSTR_getModeCombo), MP_ROM_PTR(&LPF2_GET_PORT_METHOD_OBJ(get_mode_combo))},
    {MP_ROM_QSTR(MP_QSTR_getActiveModes), MP_ROM_PTR(&LPF2_GET_PORT_METHOD_OBJ(get_active_modes))},
    {MP_ROM_QSTR(MP_QSTR_getInputModes), MP_ROM_PTR(&LPF2_GET_PORT_METHOD_OBJ(get_input_modes))},
    {MP_ROM_QSTR(MP_QSTR_getOutputModes), MP_ROM_PTR(&LPF2_GET_PORT_METHOD_OBJ(get_output_modes))},
    {MP_ROM_QSTR(MP_QSTR_getCapabilities), MP_ROM_PTR(&LPF2_GET_PORT_METHOD_OBJ(get_capabilities))},
    {MP_ROM_QSTR(MP_QSTR_getInfoStr), MP_ROM_PTR(&LPF2_GET_PORT_METHOD_OBJ(get_info_str))},
    {MP_ROM_QSTR(MP_QSTR_speedToRaw), MP_ROM_PTR(&LPF2_GET_PORT_METHOD_OBJ(speed_to_raw))},
    {MP_ROM_QSTR(MP_QSTR_rawToSpeed), MP_ROM_PTR(&LPF2_GET_PORT_METHOD_OBJ(raw_to_speed))},
    {MP_ROM_QSTR(MP_QSTR_forceDeviceType),
        MP_ROM_PTR(&lpf2_local_port_force_device_type_obj)},
};
static MP_DEFINE_CONST_DICT(lpf2_local_port_locals_dict, lpf2_local_port_locals_table);

MP_DEFINE_CONST_OBJ_TYPE(
    lpf2_local_port_type,
    MP_QSTR_local_port,
    MP_TYPE_FLAG_NONE,
    parent, &lpf2_port_type,
    locals_dict, &lpf2_local_port_locals_dict
);
} // extern "C"