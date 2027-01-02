#include "mod_types.h"

#include "Lpf2/SimpleHub.hpp"
#include "PyBridge.h"
#include <array>
#include <deque>

extern "C" {
#include "py/mphal.h"
}

#define DEFINE_SIMPLE_HUB_METHOD(name, method, fun_obj_def) LPF2_DEFINE_METHOD(simple_hub_##name, method, fun_obj_def)
#define DEFINE_SIMPLE_HUB_METHOD_VAR_BETWEEN(name, method, min_args, max_args) LPF2_DEFINE_METHOD_VAR_BETWEEN(simple_hub_##name, method, min_args, max_args)
#define GET_SIMPLE_HUB_METHOD_OBJ(name) LPF2_GET_METHOD_OBJ(simple_hub_##name)

// One task updates all simple_hubs (Lpf2::SimpleHub wants a single one). Not
// lpf2_update_all(): connecting takes seconds, in which the hub's own ports and
// buttons would stand still. Python threads never touch the Lpf2::SimpleHub and
// never wait for the task: they queue commands and read copies of its state.
// The C++ callbacks queue events, and PyBridge calls the Python functions on
// MicroPython's main task.

// Callback slots: 2 for the button of the hub (pressed, released), 2 for each
// of the 3 buttons on the 2 sides of a remote, then one for each sensor callback
static constexpr size_t SLOT_HUB_BUTTON = 0;
static constexpr size_t SLOT_REMOTE_BUTTONS = 2;
static constexpr size_t SLOTS_PER_SIDE = 6;
static constexpr size_t SLOT_SENSORS = SLOT_REMOTE_BUTTONS + 2 * SLOTS_PER_SIDE;

struct lpf2_simple_hub_event_t
{
    size_t slot; // index in the list of callbacks
    size_t n_args;
    int args[2];
};

class lpf2_simple_hub_bridge_t : public PyBridge
{
public:
    explicit lpf2_simple_hub_bridge_t(mp_obj_t callbacks) : PyBridge(MP_OBJ_NULL), m_callbacks(callbacks) {}

    // With the GIL: the Python object, which keeps the list alive, is finalised.
    void close() { m_callbacks = MP_OBJ_NULL; }

    // From the task. Python may be slow: what it has not taken yet is not
    // repeated, but no press or release of a button is lost.
    void push(const lpf2_simple_hub_event_t &event)
    {
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            bool merged = false;
            for (auto it = m_events.rbegin(); it != m_events.rend() && !merged; ++it) {
                if (event.slot >= SLOT_SENSORS ? it->slot == event.slot : it->slot / 2 == event.slot / 2) {
                    if (it->slot != event.slot) {
                        break; // pressed after released, or the other way round
                    }
                    *it = event;
                    merged = true;
                }
            }
            if (!merged) {
                m_events.push_back(event);
            }
        }
        requestPoll();
    }

protected:
    void poll() override
    {
        std::deque<lpf2_simple_hub_event_t> events;
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            events.swap(m_events);
        }
        for (const lpf2_simple_hub_event_t &event : events) {
            if (m_callbacks == MP_OBJ_NULL) {
                return;
            }
            size_t n_callbacks;
            mp_obj_t *callbacks;
            mp_obj_list_get(m_callbacks, &n_callbacks, &callbacks);
            const mp_obj_t callback = callbacks[event.slot];
            if (callback == mp_const_none) {
                continue;
            }
            attempt([&] {
                mp_obj_t args[2] = {mp_obj_new_int(event.args[0]), mp_obj_new_int(event.args[1])};
                mp_call_function_n_kw(callback, event.n_args, 0, args);
            });
        }
    }

private:
    mp_obj_t m_callbacks; // under the GIL
    std::mutex m_mutex;
    std::deque<lpf2_simple_hub_event_t> m_events;
};

// Made by Python, deleted by the task once close() was called.
struct _mp_obj_lpf2_simple_hub_t;

class lpf2_simple_hub_cpp_t
{
public:
    using Command = std::function<void(Lpf2::SimpleHub &)>;

    lpf2_simple_hub_cpp_t(Lpf2::HubType type, const std::string &address, mp_obj_t callbacks,
                          _mp_obj_lpf2_simple_hub_t *owner)
        : owner(owner), bridge(std::make_shared<lpf2_simple_hub_bridge_t>(callbacks)), m_hub(type, address)
    {
        PyBridge::enlist(bridge.get(), bridge);
    }

    // ---- from Python threads

    // False if there is no memory for the task
    bool start()
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        if (!s_running && xTaskCreate(task, "simple_hub", TASK_STACK, nullptr, TASK_PRIORITY, nullptr) != pdPASS) {
            return false;
        }
        s_running = true;
        s_hubs.push_back(this);
        return true;
    }

    void post(Command command)
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_commands.push_back(std::move(command));
    }

    // Commands posted before are still carried out. Do not use the object after this.
    void close()
    {
        owner = nullptr;
        bridge->close();
        std::lock_guard<std::mutex> lock(m_mutex);
        m_closing = true;
    }

    // Calls f(owner) for the objects that are not closed. It may close them.
    template <typename F>
    static void forEachOwner(F f)
    {
        std::lock_guard<std::mutex> lock(s_mutex); // the task deletes none meanwhile
        for (auto *hub : s_hubs) {
            if (hub->owner) {
                f(hub->owner);
            }
        }
    }

    bool isConnected() const { return m_connected; }
    bool isPressed(size_t button) const { return m_pressed[button]; }
    // For lpf2.hub, which is used from two tasks as any other lpf2.hub
    Lpf2::Hub &hub() { return m_hub.hub(); }

    std::function<void()> buttonCallback(size_t slot)
    {
        return [this, slot]() { bridge->push({slot, 0, {}}); };
    }

    Lpf2::SimpleHub::DistanceCallback distanceCallback(size_t slot)
    {
        return [this, slot](int distance) { bridge->push({slot, 1, {distance, 0}}); };
    }

    Lpf2::SimpleHub::TiltCallback tiltCallback(size_t slot)
    {
        return [this, slot](int x, int y) { bridge->push({slot, 2, {x, y}}); };
    }

    // 0 to 5: up, stop, down of the left side, then of the right
    static Lpf2::SimpleHub::Button &button(Lpf2::SimpleHub &hub, size_t index)
    {
        auto &side = hub.remoteButtons((Lpf2::PoweredUpRemoteHubPort)(index / 3));
        return index % 3 == 0 ? side.up : index % 3 == 1 ? side.stop : side.down;
    }

private:
    static constexpr uint32_t TASK_STACK = 8192;
    static constexpr UBaseType_t TASK_PRIORITY = tskIDLE_PRIORITY + 2; // as hub_main

    // False when the object is to be deleted
    bool update()
    {
        std::vector<Command> commands;
        bool closing;
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            commands.swap(m_commands);
            closing = m_closing;
        }
        for (auto &command : commands) {
            command(m_hub);
        }
        if (closing) {
            if (m_hub.isConnected()) {
                vTaskDelay(pdMS_TO_TICKS(50)); // the last commands, such as setMotor(0), must get out
            }
            return false;
        }
        // An object made from the console stays after the code that made it. It
        // must not connect again then, and start a motor that nobody can stop.
        if (m_hub.isConnected() || lpf2_python_runs()) {
            m_hub.update();
        }
        m_connected = m_hub.isConnected();
        for (size_t i = 0; i < m_pressed.size(); i++) {
            m_pressed[i] = button(m_hub, i).isPressed();
        }
        return true;
    }

    static void task(void *)
    {
        for (;;) {
            std::vector<lpf2_simple_hub_cpp_t *> hubs;
            {
                std::lock_guard<std::mutex> lock(s_mutex);
                if (s_hubs.empty()) {
                    s_running = false;
                    break;
                }
                hubs = s_hubs; // only this task removes some
            }
            for (auto *hub : hubs) {
                if (!hub->update()) {
                    {
                        std::lock_guard<std::mutex> lock(s_mutex);
                        std::erase(s_hubs, hub);
                    }
                    delete hub;
                }
            }
            vTaskDelay(pdMS_TO_TICKS(5));
        }
        vTaskDelete(nullptr);
    }

    inline static std::mutex s_mutex; // the two below
    inline static std::vector<lpf2_simple_hub_cpp_t *> s_hubs;
    inline static bool s_running = false;

    _mp_obj_lpf2_simple_hub_t *owner; // under the GIL; the Python object, until close()
    const std::shared_ptr<lpf2_simple_hub_bridge_t> bridge;
    Lpf2::SimpleHub m_hub; // only the task uses it, except for hub()
    std::atomic<bool> m_connected = false;
    std::array<std::atomic<bool>, 6> m_pressed = {};

    std::mutex m_mutex; // the two below
    std::vector<Command> m_commands;
    bool m_closing = false;
};

extern "C" {

typedef struct _mp_obj_lpf2_simple_hub_t
{
    mp_obj_base_t base;
    lpf2_simple_hub_cpp_t *cpp_obj; // nullptr after the end of the program, see get_cpp()
    mp_obj_t callbacks; // list, see the slots above; None = no callback
    mp_obj_t hub_ref;   // the lpf2.hub returned by hub(), once asked for
} mp_obj_lpf2_simple_hub_t;

typedef struct _mp_obj_lpf2_simple_hub_button_t
{
    mp_obj_base_t base;
    mp_obj_t parent_ref; // keeps the simple_hub alive
    size_t index;        // see lpf2_simple_hub_cpp_t::button()
} mp_obj_lpf2_simple_hub_button_t;

static lpf2_simple_hub_cpp_t *get_cpp(mp_obj_lpf2_simple_hub_t *self)
{
    if (!self->cpp_obj) {
        mp_raise_msg(&mp_type_RuntimeError, MP_ERROR_TEXT("the program of this simple_hub has ended"));
    }
    return self->cpp_obj;
}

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

static size_t button_slot(size_t index)
{
    return SLOT_REMOTE_BUTTONS + 2 * index;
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
    const size_t index = self->index;
    set_callback(parent, button_slot(index), args[1]);
    auto callback = get_cpp(parent)->buttonCallback(button_slot(index));
    get_cpp(parent)->post([=](Lpf2::SimpleHub &hub) { lpf2_simple_hub_cpp_t::button(hub, index).onPressed(callback, repeat_ms); });
    return mp_const_none;
},
2, 3);

DEFINE_SIMPLE_HUB_METHOD(button_on_released, (mp_obj_t self_in, mp_obj_t callback)
{
    auto self = GET_SELF();
    auto parent = (mp_obj_lpf2_simple_hub_t *)MP_OBJ_TO_PTR(self->parent_ref);
    check_callback(callback, true);
    const size_t index = self->index;
    set_callback(parent, button_slot(index) + 1, callback);
    auto released = get_cpp(parent)->buttonCallback(button_slot(index) + 1);
    get_cpp(parent)->post([=](Lpf2::SimpleHub &hub) { lpf2_simple_hub_cpp_t::button(hub, index).onReleased(released); });
    return mp_const_none;
},
MP_DEFINE_CONST_FUN_OBJ_2);

DEFINE_SIMPLE_HUB_METHOD(button_is_pressed, (mp_obj_t self_in)
{
    auto self = GET_SELF();
    auto parent = (mp_obj_lpf2_simple_hub_t *)MP_OBJ_TO_PTR(self->parent_ref);
    return mp_obj_new_bool(parent->cpp_obj && parent->cpp_obj->isPressed(self->index));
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
    auto cpp = new lpf2_simple_hub_cpp_t((Lpf2::HubType)hub_type, address, o->callbacks, o);
    if (!cpp->start()) {
        delete cpp;
        mp_raise_msg(&mp_type_MemoryError, MP_ERROR_TEXT("no memory for the simple_hub task"));
    }
    o->cpp_obj = cpp;
    return MP_OBJ_FROM_PTR(o);
}

// connect(), wait() and update() only wait: mp_hal_delay_ms() lets other threads
// run, calls the callbacks and raises the exception that stops a program.
DEFINE_SIMPLE_HUB_METHOD(update, (mp_obj_t self_in)
{
    (void)self_in;
    mp_hal_delay_ms(0);
    return mp_const_none;
},
MP_DEFINE_CONST_FUN_OBJ_1);

DEFINE_SIMPLE_HUB_METHOD_VAR_BETWEEN(connect,
{
    auto self = (SELF_TYPE *)MP_OBJ_TO_PTR(args[0]);
    const mp_uint_t timeout_ms = n_args > 1 ? mp_obj_get_uint(args[1]) : 30000;
    const mp_uint_t start = mp_hal_ticks_ms();
    while (!get_cpp(self)->isConnected()) {
        if (mp_hal_ticks_ms() - start >= timeout_ms) {
            return mp_const_false;
        }
        mp_hal_delay_ms(5);
    }
    return mp_const_true;
},
1, 2);

DEFINE_SIMPLE_HUB_METHOD(wait, (mp_obj_t self_in, mp_obj_t ms_in)
{
    (void)self_in;
    mp_hal_delay_ms(mp_obj_get_uint(ms_in));
    return mp_const_none;
},
MP_DEFINE_CONST_FUN_OBJ_2);

DEFINE_SIMPLE_HUB_METHOD(is_connected, (mp_obj_t self_in)
{
    return mp_obj_new_bool(GET_SELF_CPP() && GET_SELF_CPP()->isConnected());
},
MP_DEFINE_CONST_FUN_OBJ_1);

DEFINE_SIMPLE_HUB_METHOD(hub, (mp_obj_t self_in)
{
    auto self = GET_SELF();
    if (self->hub_ref == MP_OBJ_NULL) {
        auto cpp = get_cpp(self); // may raise: before the allocation
        mp_obj_lpf2_hub_t *o = (mp_obj_lpf2_hub_t *)m_malloc_with_finaliser(sizeof(mp_obj_lpf2_hub_t));
        o->base.type = &lpf2_hub_type;
        o->cpp_obj = &cpp->hub();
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
        const int power = mp_obj_get_int(args[1]);
        get_cpp(self)->post([=](Lpf2::SimpleHub &hub) { hub.setMotor(power); });
    } else {
        mp_int_t port = get_int_in_range(args[1], 0, 255);
        const int power = mp_obj_get_int(args[2]);
        get_cpp(self)->post([=](Lpf2::SimpleHub &hub) { hub.setMotor((Lpf2::PortNum)port, power); });
    }
    return mp_const_none;
},
2, 3);

DEFINE_SIMPLE_HUB_METHOD(set_light, (mp_obj_t self_in, mp_obj_t brightness)
{
    const int value = mp_obj_get_int(brightness);
    get_cpp(GET_SELF())->post([=](Lpf2::SimpleHub &hub) { hub.setLight(value); });
    return mp_const_none;
},
MP_DEFINE_CONST_FUN_OBJ_2);

DEFINE_SIMPLE_HUB_METHOD(set_led_color, (mp_obj_t self_in, mp_obj_t color)
{
    const auto value = (Lpf2::ColorIDX)get_int_in_range(color, 0, 255);
    get_cpp(GET_SELF())->post([=](Lpf2::SimpleHub &hub) { hub.setLedColor(value); });
    return mp_const_none;
},
MP_DEFINE_CONST_FUN_OBJ_2);

DEFINE_SIMPLE_HUB_METHOD_VAR_BETWEEN(set_led_rgb,
{
    auto self = (SELF_TYPE *)MP_OBJ_TO_PTR(args[0]);
    const uint8_t r = get_int_in_range(args[1], 0, 255);
    const uint8_t g = get_int_in_range(args[2], 0, 255);
    const uint8_t b = get_int_in_range(args[3], 0, 255);
    get_cpp(self)->post([=](Lpf2::SimpleHub &hub) { hub.setLedRgb(r, g, b); });
    return mp_const_none;
},
4, 4);

DEFINE_SIMPLE_HUB_METHOD(on_button_pressed, (mp_obj_t self_in, mp_obj_t callback)
{
    auto self = GET_SELF();
    check_callback(callback, true);
    set_callback(self, SLOT_HUB_BUTTON, callback);
    auto function = get_cpp(self)->buttonCallback(SLOT_HUB_BUTTON);
    get_cpp(self)->post([=](Lpf2::SimpleHub &hub) { hub.onButtonPressed(function); });
    return mp_const_none;
},
MP_DEFINE_CONST_FUN_OBJ_2);

DEFINE_SIMPLE_HUB_METHOD(on_button_released, (mp_obj_t self_in, mp_obj_t callback)
{
    auto self = GET_SELF();
    check_callback(callback, true);
    set_callback(self, SLOT_HUB_BUTTON + 1, callback);
    auto function = get_cpp(self)->buttonCallback(SLOT_HUB_BUTTON + 1);
    get_cpp(self)->post([=](Lpf2::SimpleHub &hub) { hub.onButtonReleased(function); });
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
    auto cpp = get_cpp(self);
    auto callback = cpp->distanceCallback(slot);
    if (port < 0) {
        cpp->post([=](Lpf2::SimpleHub &hub) { hub.onDistanceChanged(callback); });
    } else {
        cpp->post([=](Lpf2::SimpleHub &hub) { hub.onDistanceChanged((Lpf2::PortNum)port, callback); });
    }
    return mp_const_none;
},
2, 3);

DEFINE_SIMPLE_HUB_METHOD_VAR_BETWEEN(on_tilt_changed,
{
    auto self = (SELF_TYPE *)MP_OBJ_TO_PTR(args[0]);
    const mp_int_t port = n_args > 2 ? get_int_in_range(args[1], 0, 255) : -1;
    const size_t slot = add_sensor_callback(self, args[n_args - 1]);
    auto cpp = get_cpp(self);
    auto callback = cpp->tiltCallback(slot);
    if (port < 0) {
        cpp->post([=](Lpf2::SimpleHub &hub) { hub.onTiltChanged(callback); });
    } else {
        cpp->post([=](Lpf2::SimpleHub &hub) { hub.onTiltChanged((Lpf2::PortNum)port, callback); });
    }
    return mp_const_none;
},
2, 3);

static mp_obj_t simple_hub_new_button(mp_obj_t parent, size_t index)
{
    auto o = mp_obj_malloc(mp_obj_lpf2_simple_hub_button_t, &lpf2_simple_hub_button_type);
    o->parent_ref = parent;
    o->index = index;
    return MP_OBJ_FROM_PTR(o);
}

static const qstr remote_buttons_fields[] = {MP_QSTR_up, MP_QSTR_stop, MP_QSTR_down};

DEFINE_SIMPLE_HUB_METHOD(remote_buttons, (mp_obj_t self_in, mp_obj_t side_in)
{
    const mp_int_t side = get_int_in_range(side_in, 0, 1); // PoweredUpRemoteHubPort LEFT, RIGHT
    mp_obj_t items[3];
    for (size_t i = 0; i < 3; i++) {
        items[i] = simple_hub_new_button(self_in, 3 * side + i);
    }
    return mp_obj_new_attrtuple(remote_buttons_fields, 3, items);
},
MP_DEFINE_CONST_FUN_OBJ_2);

DEFINE_SIMPLE_HUB_METHOD(del, (mp_obj_t self_in)
{
    auto self = GET_SELF();
    if (self->cpp_obj) {
        self->cpp_obj->close(); // the task deletes it
        self->cpp_obj = nullptr;
    }
    return mp_const_none;
},
MP_DEFINE_CONST_FUN_OBJ_1);

// At the end of a program, with the GIL: the connections have to end now, even if
// something keeps the Python objects alive.
void lpf2_simple_hub_close_all(void)
{
    lpf2_simple_hub_cpp_t::forEachOwner([](mp_obj_lpf2_simple_hub_t *self) {
        if (self->hub_ref != MP_OBJ_NULL) {
            // Its C++ object goes away: leave it one that is not connected
            auto hub = (mp_obj_lpf2_hub_t *)MP_OBJ_TO_PTR(self->hub_ref);
            hub->cpp_obj = new Lpf2::Hub();
            hub->owned = true;
        }
        self->cpp_obj->close(); // the task disconnects and deletes it
        self->cpp_obj = nullptr;
    });
}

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
