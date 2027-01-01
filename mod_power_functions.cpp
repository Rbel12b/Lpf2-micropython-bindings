#include "mod_types.h"

#include "Lpf2/PowerFunctions.hpp"

extern "C" {
#include "py/mphal.h"
}

#define DEFINE_PF_METHOD(name, method, fun_obj_def) LPF2_DEFINE_METHOD(power_functions_##name, method, fun_obj_def)
#define GET_PF_METHOD_OBJ(name) LPF2_GET_METHOD_OBJ(power_functions_##name)

// Other threads run between the messages. Not while one is sent: the GIL keeps
// them from taking the CPU, which would spoil the timing.
class PyPowerFunctions : public Lpf2::PowerFunctions
{
public:
    using PowerFunctions::PowerFunctions;

protected:
    void pause(uint32_t ms) override
    {
        MP_THREAD_GIL_EXIT();
        PowerFunctions::pause(ms);
        MP_THREAD_GIL_ENTER();
    }
};

extern "C" {

typedef struct _mp_obj_lpf2_power_functions_t
{
    mp_obj_base_t base;
    PyPowerFunctions *cpp_obj;
} mp_obj_lpf2_power_functions_t;

#define SELF_TYPE mp_obj_lpf2_power_functions_t

static Lpf2::PowerFunctions::Output get_output(mp_obj_t output_in)
{
    mp_int_t output = mp_obj_get_int(output_in);
    if (output != (int)Lpf2::PowerFunctions::Output::RED && output != (int)Lpf2::PowerFunctions::Output::BLUE) {
        mp_raise_ValueError(MP_ERROR_TEXT("output must be RED or BLUE"));
    }
    return (Lpf2::PowerFunctions::Output)output;
}

static int8_t get_speed(mp_obj_t speed_in)
{
    mp_int_t speed = mp_obj_get_int(speed_in);
    return speed == Lpf2::PowerFunctions::BRAKE ? speed : std::clamp<mp_int_t>(speed, -100, 100);
}

static mp_obj_t lpf2_power_functions_make_new(const mp_obj_type_t *type,
                                              size_t n_args, size_t n_kw,
                                              const mp_obj_t *args)
{
    mp_arg_check_num(n_args, n_kw, 1, 2, false);
    int pin = (int)machine_pin_get_id(args[0]);
    mp_int_t channel = n_args > 1 ? mp_obj_get_int(args[1]) : 0;
    if (channel < 0 || channel > 3) {
        mp_raise_ValueError(MP_ERROR_TEXT("channel must be 0 to 3"));
    }

    SELF_TYPE *o = (SELF_TYPE *)m_malloc_with_finaliser(sizeof(SELF_TYPE));
    o->base.type = type;
    o->cpp_obj = new PyPowerFunctions(pin, (uint8_t)channel);
    o->cpp_obj->init();
    return MP_OBJ_FROM_PTR(o);
}

DEFINE_PF_METHOD(set_speed, (mp_obj_t self_in, mp_obj_t output, mp_obj_t speed)
{
    GET_SELF_CPP()->setSpeed(get_output(output), get_speed(speed));
    return mp_const_none;
},
MP_DEFINE_CONST_FUN_OBJ_3);

DEFINE_PF_METHOD(set_speeds, (mp_obj_t self_in, mp_obj_t red, mp_obj_t blue)
{
    GET_SELF_CPP()->setSpeeds(get_speed(red), get_speed(blue));
    return mp_const_none;
},
MP_DEFINE_CONST_FUN_OBJ_3);

DEFINE_PF_METHOD(increment, (mp_obj_t self_in, mp_obj_t output)
{
    GET_SELF_CPP()->increment(get_output(output));
    return mp_const_none;
},
MP_DEFINE_CONST_FUN_OBJ_2);

DEFINE_PF_METHOD(decrement, (mp_obj_t self_in, mp_obj_t output)
{
    GET_SELF_CPP()->decrement(get_output(output));
    return mp_const_none;
},
MP_DEFINE_CONST_FUN_OBJ_2);

DEFINE_PF_METHOD(del, (mp_obj_t self_in)
{
    auto self = GET_SELF();
    delete self->cpp_obj;
    self->cpp_obj = nullptr;
    return mp_const_none;
},
MP_DEFINE_CONST_FUN_OBJ_1);

static const mp_rom_map_elem_t lpf2_power_functions_locals_table[] = {
    {MP_ROM_QSTR(MP_QSTR___del__), MP_ROM_PTR(&GET_PF_METHOD_OBJ(del))},
    {MP_ROM_QSTR(MP_QSTR_setSpeed), MP_ROM_PTR(&GET_PF_METHOD_OBJ(set_speed))},
    {MP_ROM_QSTR(MP_QSTR_setSpeeds), MP_ROM_PTR(&GET_PF_METHOD_OBJ(set_speeds))},
    {MP_ROM_QSTR(MP_QSTR_increment), MP_ROM_PTR(&GET_PF_METHOD_OBJ(increment))},
    {MP_ROM_QSTR(MP_QSTR_decrement), MP_ROM_PTR(&GET_PF_METHOD_OBJ(decrement))},
    {MP_ROM_QSTR(MP_QSTR_RED), MP_ROM_INT((int)Lpf2::PowerFunctions::Output::RED)},
    {MP_ROM_QSTR(MP_QSTR_BLUE), MP_ROM_INT((int)Lpf2::PowerFunctions::Output::BLUE)},
    {MP_ROM_QSTR(MP_QSTR_BRAKE), MP_ROM_INT(Lpf2::PowerFunctions::BRAKE)},
};
static MP_DEFINE_CONST_DICT(lpf2_power_functions_locals_dict, lpf2_power_functions_locals_table);

MP_DEFINE_CONST_OBJ_TYPE(
    lpf2_power_functions_type,
    MP_QSTR_power_functions,
    MP_TYPE_FLAG_NONE,
    make_new, (void *)lpf2_power_functions_make_new,
    locals_dict, &lpf2_power_functions_locals_dict
);

} // extern "C"
