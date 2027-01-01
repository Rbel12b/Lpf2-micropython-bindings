#include "mod_types.h"

#include "Lpf2/SimpleHub.hpp"
#include <deque>

extern "C" {
#include "py/mphal.h"
}

#define DEFINE_SIMPLE_HUB_METHOD(name, method, fun_obj_def) LPF2_DEFINE_METHOD(simple_hub_##name, method, fun_obj_def)
#define DEFINE_SIMPLE_HUB_METHOD_VAR_BETWEEN(name, method, min_args, max_args) LPF2_DEFINE_METHOD_VAR_BETWEEN(simple_hub_##name, method, min_args, max_args)
#define GET_SIMPLE_HUB_METHOD_OBJ(name) LPF2_GET_METHOD_OBJ(simple_hub_##name)

// The C++ callbacks only note what happened: a Python exception must not jump
// through C++ code. update() calls the Python functions when C++ has returned.
// Everything here runs with the GIL held, in the Python thread that calls it;
// that is why a simple_hub is not in the registry of lpf2_update_all().
struct lpf2_simple_hub_event_t
{
    size_t slot; // index in mp_obj_lpf2_simple_hub_t::callbacks
    size_t n_args;
    int args[2];
};

struct lpf2_simple_hub_cpp_t
{
    Lpf2::SimpleHub hub;
    std::deque<lpf2_simple_hub_event_t> events;

    lpf2_simple_hub_cpp_t(Lpf2::HubType type, const std::string &address) : hub(type, address) {}

    std::function<void()> buttonCallback(size_t slot)
    {
        return [this, slot]() { events.push_back({slot, 0, {}}); };
    }

    Lpf2::SimpleHub::DistanceCallback distanceCallback(size_t slot)
    {
        return [this, slot](int distance) { events.push_back({slot, 1, {distance, 0}}); };
    }

    Lpf2::SimpleHub::TiltCallback tiltCallback(size_t slot)
    {
        return [this, slot](int x, int y) { events.push_back({slot, 2, {x, y}}); };
    }
};

// Callback slots: 2 for the button of the hub (pressed, released), 2 for each
// of the 3 buttons on the 2 sides of a remote, then one for each sensor callback
static constexpr size_t SLOT_HUB_BUTTON = 0;
static constexpr size_t SLOT_REMOTE_BUTTONS = 2;
static constexpr size_t SLOTS_PER_SIDE = 6;
static constexpr size_t SLOT_SENSORS = SLOT_REMOTE_BUTTONS + 2 * SLOTS_PER_SIDE;

extern "C" {

typedef struct _mp_obj_lpf2_simple_hub_t
{
    mp_obj_base_t base;
    lpf2_simple_hub_cpp_t *cpp_obj;
    mp_obj_t callbacks; // list, see the slots above; None = no callback
    mp_obj_t hub_ref;   // the lpf2.hub returned by hub(), once asked for
} mp_obj_lpf2_simple_hub_t;

typedef struct _mp_obj_lpf2_simple_hub_button_t
{
    mp_obj_base_t base;
    Lpf2::SimpleHub::Button *cpp_obj; // part of the SimpleHub
    mp_obj_t parent_ref;              // keeps the simple_hub alive
    size_t slot;                      // of the pressed callback, released is the next one
} mp_obj_lpf2_simple_hub_button_t;

static void check_callback(mp_obj_t callback, bool allow_none)
{
    if (!mp_obj_is_callable(callback) && !(allow_none && callback == mp_const_none)) {
        mp_raise_TypeError(MP_ERROR_TEXT("callback must be callable"));
    }
}

static mp_int_t get_int_in_range(mp_obj_t value, mp_int_t min, mp_int_t max)
{
    mp_int_t v = mp_obj_get_int(value);
    if (v < min || v > max) {
        mp_raise_msg_varg(&mp_type_ValueError, MP_ERROR_TEXT("must be %d to %d"), (int)min, (int)max);
    }
    return v;
}

static void set_callback(mp_obj_lpf2_simple_hub_t *self, size_t slot, mp_obj_t callback)
{
    mp_obj_list_store(self->callbacks, MP_OBJ_NEW_SMALL_INT(slot), callback);
}

// ---- lpf2._button ----------------------------------------------------------

#define SELF_TYPE mp_obj_lpf2_simple_hub_button_t

DEFINE_SIMPLE_HUB_METHOD_VAR_BETWEEN(button_on_pressed,
{
    auto self = (SELF_TYPE *)MP_OBJ_TO_PTR(args[0]);
    auto parent = (mp_obj_lpf2_simple_hub_t *)MP_OBJ_TO_PTR(self->parent_ref);
    check_callback(args[1], true);
    uint32_t repeat_ms = n_args > 2 ? mp_obj_get_uint(args[2]) : 0;
    set_callback(parent, self->slot, args[1]);
    self->cpp_obj->onPressed(parent->cpp_obj->buttonCallback(self->slot), repeat_ms);
    return mp_const_none;
},
2, 3);

DEFINE_SIMPLE_HUB_METHOD(button_on_released, (mp_obj_t self_in, mp_obj_t callback)
{
    auto self = GET_SELF();
    auto parent = (mp_obj_lpf2_simple_hub_t *)MP_OBJ_TO_PTR(self->parent_ref);
    check_callback(callback, true);
    set_callback(parent, self->slot + 1, callback);
    self->cpp_obj->onReleased(parent->cpp_obj->buttonCallback(self->slot + 1));
    return mp_const_none;
},
MP_DEFINE_CONST_FUN_OBJ_2);

DEFINE_SIMPLE_HUB_METHOD(button_is_pressed, (mp_obj_t self_in)
{
    return mp_obj_new_bool(GET_SELF_CPP()->isPressed());
},
MP_DEFINE_CONST_FUN_OBJ_1);

static const mp_rom_map_elem_t lpf2_simple_hub_button_locals_table[] = {
    {MP_ROM_QSTR(MP_QSTR_onPressed), MP_ROM_PTR(&GET_SIMPLE_HUB_METHOD_OBJ(button_on_pressed))},
    {MP_ROM_QSTR(MP_QSTR_onReleased), MP_ROM_PTR(&GET_SIMPLE_HUB_METHOD_OBJ(button_on_released))},
    {MP_ROM_QSTR(MP_QSTR_isPressed), MP_ROM_PTR(&GET_SIMPLE_HUB_METHOD_OBJ(button_is_pressed))},
};
static MP_DEFINE_CONST_DICT(lpf2_simple_hub_button_locals_dict, lpf2_simple_hub_button_locals_table);

static MP_DEFINE_CONST_OBJ_TYPE(
    lpf2_simple_hub_button_type,
    MP_QSTR__button,
    MP_TYPE_FLAG_NONE,
    locals_dict, &lpf2_simple_hub_button_locals_dict
);

#undef SELF_TYPE

// ---- lpf2.simple_hub -------------------------------------------------------

#define SELF_TYPE mp_obj_lpf2_simple_hub_t

static mp_obj_t lpf2_simple_hub_make_new(const mp_obj_type_t *type,
                                         size_t n_args, size_t n_kw,
                                         const mp_obj_t *args)
{
    mp_arg_check_num(n_args, n_kw, 0, 2, false);
    mp_uint_t hub_type = n_args > 0 ? mp_obj_get_uint(args[0]) : (mp_uint_t)Lpf2::HubType::UNKNOWNHUB;
    const char *address = n_args > 1 ? mp_obj_str_get_str(args[1]) : "";

    SELF_TYPE *o = (SELF_TYPE *)m_malloc_with_finaliser(sizeof(SELF_TYPE));
    o->base.type = type;
    o->cpp_obj = nullptr;
    o->hub_ref = MP_OBJ_NULL;
    o->callbacks = mp_obj_new_list(0, NULL);
    for (size_t i = 0; i < SLOT_SENSORS; i++) {
        mp_obj_list_append(o->callbacks, mp_const_none);
    }
    o->cpp_obj = new lpf2_simple_hub_cpp_t((Lpf2::HubType)hub_type, address);
    return MP_OBJ_FROM_PTR(o);
}

static void simple_hub_update(SELF_TYPE *self)
{
    self->cpp_obj->hub.update();

    auto &events = self->cpp_obj->events;
    while (!events.empty()) {
        const lpf2_simple_hub_event_t event = events.front();
        events.pop_front();
        size_t n_callbacks;
        mp_obj_t *callbacks;
        mp_obj_list_get(self->callbacks, &n_callbacks, &callbacks);
        mp_obj_t callback = callbacks[event.slot];
        if (callback != mp_const_none) {
            mp_obj_t args[2] = {mp_obj_new_int(event.args[0]), mp_obj_new_int(event.args[1])};
            mp_call_function_n_kw(callback, event.n_args, 0, args);
        }
    }
}

DEFINE_SIMPLE_HUB_METHOD(update, (mp_obj_t self_in)
{
    simple_hub_update(GET_SELF());
    return mp_const_none;
},
MP_DEFINE_CONST_FUN_OBJ_1);

// connect() and wait() are loops of their own: mp_hal_delay_ms() lets other
// threads run and raises the exception that stops a program.
DEFINE_SIMPLE_HUB_METHOD_VAR_BETWEEN(connect,
{
    auto self = (SELF_TYPE *)MP_OBJ_TO_PTR(args[0]);
    const mp_uint_t timeout_ms = n_args > 1 ? mp_obj_get_uint(args[1]) : 30000;
    const mp_uint_t start = mp_hal_ticks_ms();
    while (!self->cpp_obj->hub.isConnected()) {
        if (mp_hal_ticks_ms() - start >= timeout_ms) {
            return mp_const_false;
        }
        simple_hub_update(self);
        mp_hal_delay_ms(1);
    }
    return mp_const_true;
},
1, 2);

DEFINE_SIMPLE_HUB_METHOD(wait, (mp_obj_t self_in, mp_obj_t ms_in)
{
    auto self = GET_SELF();
    const mp_uint_t ms = mp_obj_get_uint(ms_in);
    const mp_uint_t start = mp_hal_ticks_ms();
    do {
        simple_hub_update(self);
        mp_hal_delay_ms(1);
    } while (mp_hal_ticks_ms() - start < ms);
    return mp_const_none;
},
MP_DEFINE_CONST_FUN_OBJ_2);

DEFINE_SIMPLE_HUB_METHOD(is_connected, (mp_obj_t self_in)
{
    return mp_obj_new_bool(GET_SELF_CPP()->hub.isConnected());
},
MP_DEFINE_CONST_FUN_OBJ_1);

DEFINE_SIMPLE_HUB_METHOD(hub, (mp_obj_t self_in)
{
    auto self = GET_SELF();
    if (self->hub_ref == MP_OBJ_NULL) {
        mp_obj_lpf2_hub_t *o = (mp_obj_lpf2_hub_t *)m_malloc_with_finaliser(sizeof(mp_obj_lpf2_hub_t));
        o->base.type = &lpf2_hub_type;
        o->cpp_obj = &self->cpp_obj->hub.hub();
        o->owned = false;
        o->parent_ref = self_in;
        o->port_cache = mp_obj_new_dict(0);
        self->hub_ref = MP_OBJ_FROM_PTR(o);
    }
    return self->hub_ref;
},
MP_DEFINE_CONST_FUN_OBJ_1);

DEFINE_SIMPLE_HUB_METHOD_VAR_BETWEEN(set_motor,
{
    auto self = (SELF_TYPE *)MP_OBJ_TO_PTR(args[0]);
    if (n_args == 2) {
        self->cpp_obj->hub.setMotor(mp_obj_get_int(args[1]));
    } else {
        mp_int_t port = get_int_in_range(args[1], 0, 255);
        self->cpp_obj->hub.setMotor((Lpf2::PortNum)port, mp_obj_get_int(args[2]));
    }
    return mp_const_none;
},
2, 3);

DEFINE_SIMPLE_HUB_METHOD(set_light, (mp_obj_t self_in, mp_obj_t brightness)
{
    GET_SELF_CPP()->hub.setLight(mp_obj_get_int(brightness));
    return mp_const_none;
},
MP_DEFINE_CONST_FUN_OBJ_2);

DEFINE_SIMPLE_HUB_METHOD(set_led_color, (mp_obj_t self_in, mp_obj_t color)
{
    GET_SELF_CPP()->hub.setLedColor((Lpf2::ColorIDX)get_int_in_range(color, 0, 255));
    return mp_const_none;
},
MP_DEFINE_CONST_FUN_OBJ_2);

DEFINE_SIMPLE_HUB_METHOD_VAR_BETWEEN(set_led_rgb,
{
    auto self = (SELF_TYPE *)MP_OBJ_TO_PTR(args[0]);
    const uint8_t r = get_int_in_range(args[1], 0, 255);
    const uint8_t g = get_int_in_range(args[2], 0, 255);
    const uint8_t b = get_int_in_range(args[3], 0, 255);
    self->cpp_obj->hub.setLedRgb(r, g, b);
    return mp_const_none;
},
4, 4);

DEFINE_SIMPLE_HUB_METHOD(on_button_pressed, (mp_obj_t self_in, mp_obj_t callback)
{
    auto self = GET_SELF();
    check_callback(callback, true);
    set_callback(self, SLOT_HUB_BUTTON, callback);
    self->cpp_obj->hub.onButtonPressed(self->cpp_obj->buttonCallback(SLOT_HUB_BUTTON));
    return mp_const_none;
},
MP_DEFINE_CONST_FUN_OBJ_2);

DEFINE_SIMPLE_HUB_METHOD(on_button_released, (mp_obj_t self_in, mp_obj_t callback)
{
    auto self = GET_SELF();
    check_callback(callback, true);
    set_callback(self, SLOT_HUB_BUTTON + 1, callback);
    self->cpp_obj->hub.onButtonReleased(self->cpp_obj->buttonCallback(SLOT_HUB_BUTTON + 1));
    return mp_const_none;
},
MP_DEFINE_CONST_FUN_OBJ_2);

// Returns the slot of a new sensor callback
static size_t add_sensor_callback(SELF_TYPE *self, mp_obj_t callback)
{
    check_callback(callback, false);
    size_t slot;
    mp_obj_t *items;
    mp_obj_list_get(self->callbacks, &slot, &items);
    mp_obj_list_append(self->callbacks, callback);
    return slot;
}

DEFINE_SIMPLE_HUB_METHOD_VAR_BETWEEN(on_distance_changed,
{
    auto self = (SELF_TYPE *)MP_OBJ_TO_PTR(args[0]);
    const mp_int_t port = n_args > 2 ? get_int_in_range(args[1], 0, 255) : -1;
    const size_t slot = add_sensor_callback(self, args[n_args - 1]);
    auto cpp = self->cpp_obj;
    auto callback = cpp->distanceCallback(slot);
    if (port < 0) {
        cpp->hub.onDistanceChanged(callback);
    } else {
        cpp->hub.onDistanceChanged((Lpf2::PortNum)port, callback);
    }
    return mp_const_none;
},
2, 3);

DEFINE_SIMPLE_HUB_METHOD_VAR_BETWEEN(on_tilt_changed,
{
    auto self = (SELF_TYPE *)MP_OBJ_TO_PTR(args[0]);
    const mp_int_t port = n_args > 2 ? get_int_in_range(args[1], 0, 255) : -1;
    const size_t slot = add_sensor_callback(self, args[n_args - 1]);
    auto cpp = self->cpp_obj;
    auto callback = cpp->tiltCallback(slot);
    if (port < 0) {
        cpp->hub.onTiltChanged(callback);
    } else {
        cpp->hub.onTiltChanged((Lpf2::PortNum)port, callback);
    }
    return mp_const_none;
},
2, 3);

static mp_obj_t simple_hub_new_button(mp_obj_t parent, Lpf2::SimpleHub::Button *button, size_t slot)
{
    auto o = mp_obj_malloc(mp_obj_lpf2_simple_hub_button_t, &lpf2_simple_hub_button_type);
    o->cpp_obj = button;
    o->parent_ref = parent;
    o->slot = slot;
    return MP_OBJ_FROM_PTR(o);
}

static const qstr remote_buttons_fields[] = {MP_QSTR_up, MP_QSTR_stop, MP_QSTR_down};

DEFINE_SIMPLE_HUB_METHOD(remote_buttons, (mp_obj_t self_in, mp_obj_t side_in)
{
    const mp_int_t side = get_int_in_range(side_in, 0, 1); // PoweredUpRemoteHubPort LEFT, RIGHT
    auto &buttons = GET_SELF_CPP()->hub.remoteButtons((Lpf2::PoweredUpRemoteHubPort)side);
    const size_t slot = SLOT_REMOTE_BUTTONS + side * SLOTS_PER_SIDE;
    mp_obj_t items[3];
    items[0] = simple_hub_new_button(self_in, &buttons.up, slot);
    items[1] = simple_hub_new_button(self_in, &buttons.stop, slot + 2);
    items[2] = simple_hub_new_button(self_in, &buttons.down, slot + 4);
    return mp_obj_new_attrtuple(remote_buttons_fields, 3, items);
},
MP_DEFINE_CONST_FUN_OBJ_2);

DEFINE_SIMPLE_HUB_METHOD(del, (mp_obj_t self_in)
{
    auto self = GET_SELF();
    delete self->cpp_obj;
    self->cpp_obj = nullptr;
    return mp_const_none;
},
MP_DEFINE_CONST_FUN_OBJ_1);

static const mp_rom_map_elem_t lpf2_simple_hub_locals_table[] = {
    {MP_ROM_QSTR(MP_QSTR___del__), MP_ROM_PTR(&GET_SIMPLE_HUB_METHOD_OBJ(del))},
    {MP_ROM_QSTR(MP_QSTR_connect), MP_ROM_PTR(&GET_SIMPLE_HUB_METHOD_OBJ(connect))},
    {MP_ROM_QSTR(MP_QSTR_update), MP_ROM_PTR(&GET_SIMPLE_HUB_METHOD_OBJ(update))},
    {MP_ROM_QSTR(MP_QSTR_wait), MP_ROM_PTR(&GET_SIMPLE_HUB_METHOD_OBJ(wait))},
    {MP_ROM_QSTR(MP_QSTR_isConnected), MP_ROM_PTR(&GET_SIMPLE_HUB_METHOD_OBJ(is_connected))},
    {MP_ROM_QSTR(MP_QSTR_hub), MP_ROM_PTR(&GET_SIMPLE_HUB_METHOD_OBJ(hub))},
    {MP_ROM_QSTR(MP_QSTR_setMotor), MP_ROM_PTR(&GET_SIMPLE_HUB_METHOD_OBJ(set_motor))},
    {MP_ROM_QSTR(MP_QSTR_setLight), MP_ROM_PTR(&GET_SIMPLE_HUB_METHOD_OBJ(set_light))},
    {MP_ROM_QSTR(MP_QSTR_setLedColor), MP_ROM_PTR(&GET_SIMPLE_HUB_METHOD_OBJ(set_led_color))},
    {MP_ROM_QSTR(MP_QSTR_setLedRgb), MP_ROM_PTR(&GET_SIMPLE_HUB_METHOD_OBJ(set_led_rgb))},
    {MP_ROM_QSTR(MP_QSTR_onButtonPressed), MP_ROM_PTR(&GET_SIMPLE_HUB_METHOD_OBJ(on_button_pressed))},
    {MP_ROM_QSTR(MP_QSTR_onButtonReleased), MP_ROM_PTR(&GET_SIMPLE_HUB_METHOD_OBJ(on_button_released))},
    {MP_ROM_QSTR(MP_QSTR_onDistanceChanged), MP_ROM_PTR(&GET_SIMPLE_HUB_METHOD_OBJ(on_distance_changed))},
    {MP_ROM_QSTR(MP_QSTR_onTiltChanged), MP_ROM_PTR(&GET_SIMPLE_HUB_METHOD_OBJ(on_tilt_changed))},
    {MP_ROM_QSTR(MP_QSTR_remoteButtons), MP_ROM_PTR(&GET_SIMPLE_HUB_METHOD_OBJ(remote_buttons))},
};
static MP_DEFINE_CONST_DICT(lpf2_simple_hub_locals_dict, lpf2_simple_hub_locals_table);

MP_DEFINE_CONST_OBJ_TYPE(
    lpf2_simple_hub_type,
    MP_QSTR_simple_hub,
    MP_TYPE_FLAG_NONE,
    make_new, (void *)lpf2_simple_hub_make_new,
    locals_dict, &lpf2_simple_hub_locals_dict
);

} // extern "C"
