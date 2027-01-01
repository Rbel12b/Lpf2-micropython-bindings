#if defined(__has_include)
#  if __has_include("Lpf2/PortExpander/Device.hpp") && __has_include("Lpf2/PortExpander/VirtualDevice.hpp")
#    define LPF2_HAS_PORT_EXPANDER 1
#  endif
#endif
#ifndef LPF2_HAS_PORT_EXPANDER
#  define LPF2_HAS_PORT_EXPANDER 0
#endif

extern "C" {
#include "py/runtime.h"
#include "py/objtype.h"
}

#define GET_SELF() ((SELF_TYPE*)(MP_OBJ_TO_PTR(self_in)))
#define GET_SELF_CPP() (GET_SELF()->cpp_obj)

// Walk the instance-type tree to extract the native base of native_type.
// Handles multi-level Python subclassing (class C(B(A(native_type)))).
// Returns the native base object, or MP_OBJ_NULL if incompatible type.
static inline mp_obj_t lpf2_cast_to_native_base(mp_obj_t obj, const mp_obj_type_t *native_type)
{
    while (true) {
        const mp_obj_type_t *type = mp_obj_get_type(obj);
        if (mp_obj_is_instance_type(type)) {
            // An instance of a Python class. Its type leads to native_type as
            // well, but the native struct is the object inside of it (there
            // is at most one; none if no base class is native).
            if (!mp_obj_is_subclass_fast(MP_OBJ_FROM_PTR(type), MP_OBJ_FROM_PTR(native_type))) {
                return MP_OBJ_NULL;
            }
            obj = ((mp_obj_instance_t *)MP_OBJ_TO_PTR(obj))->subobj[0];
            continue;
        }
        for (const mp_obj_type_t *t = type; t != NULL;
             t = (const mp_obj_type_t *)MP_OBJ_TYPE_GET_SLOT_OR_NULL(t, parent)) {
            if (t == native_type) {
                return obj;
            }
        }
        return MP_OBJ_NULL;
    }
}

#include "Lpf2/Port.hpp"
#include "Lpf2/Local/Port.hpp"
#include "Lpf2/Local/EmulatedPort.hpp"
#include "Lpf2/LWPConst.hpp"
#include "Lpf2/Virtual/Port.hpp"
#include "Lpf2/Virtual/Device.hpp"
#include "sdkconfig.h"
#if CONFIG_BT_NIMBLE_ENABLED
// Remote hubs and hub emulation need BLE (left out on ESP32-S2 / ESP32-P4).
#include "Lpf2/Remote/Port.hpp"
#include "Lpf2/Hub.hpp"
#include "Lpf2/HubEmulation.hpp"
#endif
#include "Lpf2/DeviceManager.hpp"
#include <vector>
#include <memory>
#include "Port_tampoline.h"
#include <algorithm>

// Registry of live, Python-created C++ objects that need periodic update().
// One vector per base type T. Central lpf2_update_all() iterates each.
// Built-in local ports (constructed C++-side, e.g. hub.ports.A) are NOT
// registered — they're pumped by Ports::update() in hub_main.cpp.
template <typename T>
inline std::vector<T *> &lpf2_reg()
{
    static std::vector<T *> v;
    return v;
}

template <typename T>
inline Lpf2::Utils::Mutex &lpf2_reg_mutex()
{
#ifdef LPF2_MUTEX_INVALID
    static Lpf2::Utils::Mutex m = LPF2_MUTEX_INVALID;
#else
    static Lpf2::Utils::Mutex m;
#endif
    return m;
}

template <typename T>
inline void lpf2_reg_add(T *p)
{
    if (!p) return;
#ifdef LPF2_MUTEX_INVALID
    auto &m = lpf2_reg_mutex<T>();
    if (m == LPF2_MUTEX_INVALID)
        m = LPF2_MUTEX_CREATE();
#endif
    Lpf2::Utils::MutexLock lock(lpf2_reg_mutex<T>());
    lpf2_reg<T>().push_back(p);
}

template <typename T>
inline void lpf2_reg_remove(T *p)
{
#ifdef LPF2_MUTEX_INVALID
    if (lpf2_reg_mutex<T>() == LPF2_MUTEX_INVALID) return;
#endif
    Lpf2::Utils::MutexLock lock(lpf2_reg_mutex<T>());
    auto &v = lpf2_reg<T>();
    v.erase(std::remove(v.begin(), v.end(), p), v.end());
}

template <typename T>
inline void lpf2_reg_update_all()
{
#ifdef LPF2_MUTEX_INVALID
    if (lpf2_reg_mutex<T>() == LPF2_MUTEX_INVALID) return;
#endif
    Lpf2::Utils::MutexLock lock(lpf2_reg_mutex<T>());
    for (auto *p : lpf2_reg<T>()) if (p) p->update();
}

extern "C" void lpf2_update_all(void);

#include "Lpf2/Devices/BasicMotor.hpp"
#include "Lpf2/Devices/EncoderMotor.hpp"
#include "Lpf2/Devices/ColorSensor.hpp"
#include "Lpf2/Devices/DistanceSensor.hpp"
#include "Lpf2/Devices/ColorDistanceSensor.hpp"
#include "Lpf2/Devices/HubLED.hpp"
#include "Lpf2/Devices/Accelerometer.hpp"
#include "Lpf2/Devices/Gyroscope.hpp"
#if LPF2_HAS_PORT_EXPANDER
#include "Lpf2/PortExpander/Device.hpp"
#include "Lpf2/PortExpander/VirtualDevice.hpp"
#endif

#define LPF2_DEFINE_METHOD(name, method, fun_obj_def) \
    static mp_obj_t lpf2_##name method \
    fun_obj_def(lpf2_##name##_obj, lpf2_##name);

#define LPF2_DEFINE_METHOD_VAR_BETWEEN(name, method, min_args, max_args) \
    static mp_obj_t lpf2_##name(size_t n_args, const mp_obj_t *args) method \
    MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(lpf2_##name##_obj, min_args, max_args, lpf2_##name);

#define LPF2_GET_METHOD_OBJ(name) lpf2_##name##_obj

#define LPF2_REG(str, name) { MP_ROM_QSTR(MP_QSTR_##str), MP_ROM_INT((uint8_t)name) }
#define LPF2_DEFINE_CONST_DICT(name) MP_DEFINE_CONST_DICT(lpf2_##name##_globals, lpf2_##name##_globals_table)
#define LPF2_DEFINE_MOD(name) \
    const mp_obj_module_t lpf2_##name##_module = { \
        .base = { &mp_type_module }, \
        .globals = (mp_obj_dict_t*)&lpf2_##name##_globals, \
    }

#define LPF2_DEFINE_GLOB_TABLE(name, ...) \
    const mp_rom_map_elem_t lpf2_##name##_globals_table[] = { \
        { MP_ROM_QSTR(MP_QSTR___name__), MP_ROM_QSTR(MP_QSTR_##name) }, \
        __VA_ARGS__ \
    }

#define LPF2_DEFINE_GLOB_TABLE_DICT(name, ...) \
    static LPF2_DEFINE_GLOB_TABLE(name, __VA_ARGS__); \
    static LPF2_DEFINE_CONST_DICT(name)

#define LPF2_DEFINE_MOD_WITH_GLOB(name, ...) \
    LPF2_DEFINE_GLOB_TABLE_DICT(name, __VA_ARGS__); \
    LPF2_DEFINE_MOD(name)

#define LPF2_DEFINE_MOD_WITH_GLOB_STATIC(name, ...) \
    LPF2_DEFINE_GLOB_TABLE_DICT(name, __VA_ARGS__); \
    static LPF2_DEFINE_MOD(name)

#define LPF2_DEFINE_MOD_WITH_GLOB_ATTR_USED(name, ...) \
    LPF2_DEFINE_GLOB_TABLE_DICT(name, __VA_ARGS__); \
    extern "C" __attribute__((used)) \
    LPF2_DEFINE_MOD(name)

#define LPF2_MOD_EXTERN(name) extern const mp_obj_module_t lpf2_##name##_module
#define LPF2_GET_MOD(name) lpf2_##name##_module

#define LPF2_GET_LPF2_MOD_REG(name) { MP_ROM_QSTR(MP_QSTR_##name), MP_ROM_PTR(&lpf2_##name##_module) }
#define LPF2_GET_LPF2_TYPE_REG(name) { MP_ROM_QSTR(MP_QSTR_##name), MP_ROM_PTR(&lpf2_##name##_type) }

#define LPF2_GET_PORT_METHOD_OBJ(name) LPF2_GET_METHOD_OBJ(port_##name)
#define LPF2_DEFINE_PORT_METHOD_OBJ_EXTERN(name) extern const mp_obj_fun_builtin_fixed_t LPF2_GET_PORT_METHOD_OBJ(name)
#define LPF2_DEFINE_PORT_METHOD_VAR_OBJ_EXTERN(name) extern const mp_obj_fun_builtin_var_t LPF2_GET_PORT_METHOD_OBJ(name)

extern "C" {

// Port wrappers (lpf2.port and lpf2.virtual.port share this prefix layout).
// `shared` holds this wrapper's share of the C++ port (Python-created ports,
// remote hub ports, port expander sub-ports); nullptr for statically owned
// ports (hub.ports.*). Freed in __del__; C++ holders (HubEmulation, a virtual
// port expander) may keep the port alive longer.
typedef struct _mp_obj_lpf2_port_t
{
    mp_obj_base_t base;
    Lpf2::Port *cpp_obj = nullptr;
    std::shared_ptr<Lpf2::Port> *shared = nullptr;
    bool is_trampoline = false;
    mp_obj_t parent_ref; // keeps the parent wrapper (hub / expander) alive, for identity of cached wrappers;
                         // with is_trampoline: the instance of the Python subclass, once known
} mp_obj_lpf2_port_t;
extern const mp_obj_type_t lpf2_port_type;
extern const mp_obj_type_t lpf2_remote_port_type;
extern const mp_obj_dict_t lpf2_port_locals_dict;
extern const mp_obj_type_t lpf2_local_port_type;

#if CONFIG_BT_NIMBLE_ENABLED
typedef struct _mp_obj_lpf2_hub_t
{
    mp_obj_base_t base;
    Lpf2::Hub *cpp_obj = nullptr;
    bool owned = false;
    mp_obj_t port_cache; // dict PortNum(int) -> port wrapper; identity + GC anchor
    mp_obj_t parent_ref; // the simple_hub that owns cpp_obj, else MP_OBJ_NULL
} mp_obj_lpf2_hub_t;
extern const mp_obj_type_t lpf2_hub_type;
extern const mp_obj_type_t lpf2_simple_hub_type;
#endif

typedef struct _mp_obj_lpf2_virtual_port_t
{
    mp_obj_base_t base;
    Lpf2::Virtual::Port *cpp_obj = nullptr;
    std::shared_ptr<Lpf2::Port> *shared = nullptr; // same slot as mp_obj_lpf2_port_t::shared
    bool is_trampoline = false;
    mp_obj_t device_ref; // keeps attached virtual device alive for GC
} mp_obj_lpf2_virtual_port_t;
extern const mp_obj_type_t lpf2_virtual_port_type;

typedef struct _mp_obj_lpf2_mode_t
{
    mp_obj_base_t base;
    Lpf2::Mode *cpp_obj = nullptr;
    bool owned = false; // if true cpp_obj is owned by the mp obj
} mp_obj_lpf2_mode_t;
extern const mp_obj_type_t lpf2_mode_type;
typedef struct _mp_obj_lpf2_version_t
{
    mp_obj_base_t base;
    Lpf2::Version *cpp_obj = nullptr;
    bool owned = false; // if true cpp_obj is owned by the mp obj
} mp_obj_lpf2_version_t;
extern const mp_obj_type_t lpf2_version_type;

typedef struct _mp_obj_lpf2_device_descriptor_t
{
    mp_obj_base_t base;
    Lpf2::DeviceDescriptor *cpp_obj = nullptr;
    bool owned = false; // if true cpp_obj is owned by the mp obj
    mp_obj_t combo_list;
    mp_obj_t mode_list;
    mp_obj_t fw_version_ref;
    mp_obj_t hw_version_ref;
} mp_obj_lpf2_device_descriptor_t;
extern const mp_obj_type_t lpf2_device_descriptor_type;

typedef struct _mp_obj_lpf2_virtual_device_t
{
    mp_obj_base_t base;
    Lpf2::Virtual::Device *cpp_obj = nullptr;
    std::shared_ptr<Lpf2::Virtual::Device> *shared = nullptr; // this wrapper's share; freed in __del__
    mp_obj_t descriptor_ref; // keeps DeviceDescriptor alive (GenericDevice holds a reference)
    mp_obj_t write_data_cb;  // optional Python writeData callback
    mp_obj_t instance_ref;   // the instance of the Python subclass, once known
} mp_obj_lpf2_virtual_device_t;

/**
 * Tell the native object inside of an instance of a Python subclass who it
 * belongs to, so that calls from C++ go to the overrides (see PyBridge). Called
 * wherever such a port or device is handed to C++. Nothing happens for others.
 */
void lpf2_virtual_device_bind(mp_obj_t device);
void lpf2_port_bind(mp_obj_t port);
extern const mp_obj_type_t lpf2_virtual_device_type;

#if CONFIG_BT_NIMBLE_ENABLED
typedef struct _mp_obj_lpf2_hub_emulation_t
{
    mp_obj_base_t base;
    Lpf2::HubEmulation *cpp_obj = nullptr;
    bool owned = false; // if true cpp_obj is owned by the mp obj
    mp_obj_t attached_ports; // Python list keeping attached port objects alive for GC
} mp_obj_lpf2_hub_emulation_t;
extern const mp_obj_type_t lpf2_hub_emulation_type;
#endif

typedef struct _mp_obj_lpf2_emulated_port_t
{
    mp_obj_base_t base;
    Lpf2::Local::EmulatedPort *cpp_obj = nullptr;
    bool owned = false;
    mp_obj_t port_ref;   // keeps the Local::Port alive (its UART is in use)
    mp_obj_t device_ref; // keeps the attached virtual device alive
} mp_obj_lpf2_emulated_port_t;
extern const mp_obj_type_t lpf2_emulated_port_type;
extern const mp_obj_type_t lpf2_power_functions_type;

typedef struct {
    mp_obj_base_t base;
    // Heap-allocated shared ownership of the Device returned by
    // Port::device(); freed in __del__. Tracks the port: methods no-op
    // while unplugged or after a different kind of device replaced it
    // (Lpf2::Device::_exists() false), and work again on re-plug.
    std::shared_ptr<Lpf2::Device> *device;
    mp_obj_t port_ref;
    // Typed handle from port.device(cls): never retired, may hold no
    // device; follows the port to whatever device of its kind is plugged
    // in (see lpf2_device_follow). false for plain port.device() wrappers.
    bool follow;
} mp_obj_lpf2_basic_motor_t;
typedef struct {
    mp_obj_base_t base;
    std::shared_ptr<Lpf2::Device> *device;
    mp_obj_t port_ref;
    bool follow;
} mp_obj_lpf2_encoder_motor_t;
typedef struct {
    mp_obj_base_t base;
    std::shared_ptr<Lpf2::Device> *device;
    mp_obj_t port_ref;
    bool follow;
} mp_obj_lpf2_color_sensor_t;
typedef struct {
    mp_obj_base_t base;
    std::shared_ptr<Lpf2::Device> *device;
    mp_obj_t port_ref;
    bool follow;
} mp_obj_lpf2_distance_sensor_t;
typedef struct {
    mp_obj_base_t base;
    std::shared_ptr<Lpf2::Device> *device;
    mp_obj_t port_ref;
    bool follow;
} mp_obj_lpf2_color_distance_sensor_t;
typedef struct {
    mp_obj_base_t base;
    std::shared_ptr<Lpf2::Device> *device;
    mp_obj_t port_ref;
    bool follow;
} mp_obj_lpf2_hub_led_t;
typedef struct {
    mp_obj_base_t base;
    std::shared_ptr<Lpf2::Device> *device;
    mp_obj_t port_ref;
    bool follow;
} mp_obj_lpf2_accelerometer_t;
typedef struct {
    mp_obj_base_t base;
    std::shared_ptr<Lpf2::Device> *device;
    mp_obj_t port_ref;
    bool follow;
} mp_obj_lpf2_gyroscope_t;
#if LPF2_HAS_PORT_EXPANDER
typedef struct {
    mp_obj_base_t base;
    std::shared_ptr<Lpf2::Device> *device;
    mp_obj_t port_ref;
    bool follow;
} mp_obj_lpf2_port_expander_dev_t;
#endif
extern const mp_obj_type_t lpf2_basic_motor_type;
extern const mp_obj_type_t lpf2_encoder_motor_type;
extern const mp_obj_type_t lpf2_color_sensor_type;
extern const mp_obj_type_t lpf2_distance_sensor_type;
extern const mp_obj_type_t lpf2_color_distance_sensor_type;
extern const mp_obj_type_t lpf2_hub_led_type;
extern const mp_obj_type_t lpf2_accelerometer_type;
extern const mp_obj_type_t lpf2_gyroscope_type;
#if LPF2_HAS_PORT_EXPANDER
extern const mp_obj_type_t lpf2_port_expander_type;
#endif

} // extern "C"

// Typed handle (`follow`): when it holds no device, or its device was
// dropped for good because another kind was plugged in, take the port's
// current device if it is of kind Cpp. A device that is merely unplugged is
// kept: the port re-attaches the same object on re-plug.
template <typename Cpp, typename Wrapper>
static inline void lpf2_device_follow(Wrapper *self)
{
    if (!self->follow || !self->device || self->port_ref == MP_OBJ_NULL)
        return;
    std::shared_ptr<Lpf2::Device> &cur = *self->device;
    if (cur && !cur->_removed())
        return;
    auto *port = (mp_obj_lpf2_port_t *)MP_OBJ_TO_PTR(self->port_ref);
    if (!port->cpp_obj)
        return;
    std::shared_ptr<Lpf2::Device> dev = port->cpp_obj->device();
    if (dev && dev->hasCapability(Cpp::CAP))
        cur = std::move(dev);
}

// Resolve the typed device pointer from a device wrapper, or nullptr when
// there is none (a typed handle before its kind of device was plugged in).
// The device may be unplugged or replaced on its port; it is still a valid
// object and its members fail silently, so no check is done here. Callers
// treat nullptr the same way: no-op, readings 0.
template <typename Cpp, typename Wrapper>
static inline Cpp *lpf2_device_get_cpp(mp_obj_t self_in)
{
    auto *self = (Wrapper *)MP_OBJ_TO_PTR(self_in);
    lpf2_device_follow<Cpp>(self);
    if (!self->device || !*self->device)
        return nullptr;
    return static_cast<Cpp *>(self->device->get());
}

// Free the heap-allocated shared_ptr; safe to call multiple times.
template <typename Wrapper>
static inline void lpf2_device_del(mp_obj_t self_in)
{
    auto *self = (Wrapper *)MP_OBJ_TO_PTR(self_in);
    if (self->device) {
        delete self->device;
        self->device = nullptr;
    }
}

// Shared handle to a native port wrapper's C++ port, for C++ APIs that take
// shared ownership. Statically owned ports (no `shared`) get a non-owning
// handle — they live for the whole program.
static inline std::shared_ptr<Lpf2::Port> lpf2_port_shared(mp_obj_t native_port)
{
    auto *p = (mp_obj_lpf2_port_t *)MP_OBJ_TO_PTR(native_port);
    if (p->shared)
        return *p->shared;
    return std::shared_ptr<Lpf2::Port>(p->cpp_obj, [](Lpf2::Port *) {});
}

// Drop a port wrapper's share (and orphan its trampoline, which C++ holders
// may keep alive). Safe to call multiple times.
static inline void lpf2_port_release(mp_obj_t native_port)
{
    auto *p = (mp_obj_lpf2_port_t *)MP_OBJ_TO_PTR(native_port);
    if (!p->shared)
        return;
    if (p->cpp_obj)
        lpf2_reg_remove<Lpf2::Port>(p->cpp_obj);
    if (p->is_trampoline)
        static_cast<PortTrampoline *>(p->cpp_obj)->orphan();
    delete p->shared;
    p->shared = nullptr;
    p->cpp_obj = nullptr;
}

extern "C" {

#if LPF2_HAS_PORT_EXPANDER
typedef struct _mp_obj_lpf2_virtual_port_expander_device_t
{
    mp_obj_base_t base;
    Lpf2::Virtual::PortExpanderDevice *cpp_obj = nullptr;
    std::shared_ptr<Lpf2::Virtual::Device> *shared = nullptr; // this wrapper's share; freed in __del__
    mp_obj_t port_refs[4]; // indexed by PortExpander::PortNum (A=0..D=3)
} mp_obj_lpf2_virtual_port_expander_device_t;
extern const mp_obj_type_t lpf2_virtual_port_expander_device_type;
#endif

extern const mp_obj_fun_builtin_fixed_t lpf2_devices_register_default_obj;

LPF2_MOD_EXTERN(color);
LPF2_MOD_EXTERN(hub_type);
LPF2_MOD_EXTERN(hub_property);
LPF2_MOD_EXTERN(device_type);
LPF2_MOD_EXTERN(battery_type);
LPF2_MOD_EXTERN(alerts);
LPF2_MOD_EXTERN(button_state);
LPF2_MOD_EXTERN(port_num);
LPF2_MOD_EXTERN(port_expander_port_num);
LPF2_MOD_EXTERN(motor_setting);
LPF2_MOD_EXTERN(battery);
#if CONFIG_BT_NIMBLE_ENABLED
LPF2_MOD_EXTERN(remote);
#endif

LPF2_DEFINE_PORT_METHOD_OBJ_EXTERN(update);
LPF2_DEFINE_PORT_METHOD_OBJ_EXTERN(init);
LPF2_DEFINE_PORT_METHOD_VAR_OBJ_EXTERN(device);
LPF2_DEFINE_PORT_METHOD_OBJ_EXTERN(write_data);
LPF2_DEFINE_PORT_METHOD_OBJ_EXTERN(start_power);
LPF2_DEFINE_PORT_METHOD_OBJ_EXTERN(set_acc_time);
LPF2_DEFINE_PORT_METHOD_OBJ_EXTERN(set_dec_time);
LPF2_DEFINE_PORT_METHOD_VAR_OBJ_EXTERN(start_speed);
LPF2_DEFINE_PORT_METHOD_VAR_OBJ_EXTERN(start_speed_for_time);
LPF2_DEFINE_PORT_METHOD_VAR_OBJ_EXTERN(start_speed_for_degrees);
LPF2_DEFINE_PORT_METHOD_VAR_OBJ_EXTERN(goto_abs_pos);
LPF2_DEFINE_PORT_METHOD_OBJ_EXTERN(preset_encoder);
LPF2_DEFINE_PORT_METHOD_OBJ_EXTERN(set_rgb_color_idx);
LPF2_DEFINE_PORT_METHOD_VAR_OBJ_EXTERN(set_rgb_color);
LPF2_DEFINE_PORT_METHOD_VAR_OBJ_EXTERN(set_mode);
LPF2_DEFINE_PORT_METHOD_VAR_OBJ_EXTERN(set_mode_combo);
LPF2_DEFINE_PORT_METHOD_OBJ_EXTERN(is_device_connected);
LPF2_DEFINE_PORT_METHOD_OBJ_EXTERN(get_value);
LPF2_DEFINE_PORT_METHOD_OBJ_EXTERN(get_value_str);
LPF2_DEFINE_PORT_METHOD_OBJ_EXTERN(get_device_type);
LPF2_DEFINE_PORT_METHOD_OBJ_EXTERN(get_mode_count);
LPF2_DEFINE_PORT_METHOD_OBJ_EXTERN(get_view_count);
LPF2_DEFINE_PORT_METHOD_OBJ_EXTERN(get_mode);
LPF2_DEFINE_PORT_METHOD_OBJ_EXTERN(get_mode_combo_count);
LPF2_DEFINE_PORT_METHOD_OBJ_EXTERN(get_mode_combo);
LPF2_DEFINE_PORT_METHOD_OBJ_EXTERN(get_active_modes);
LPF2_DEFINE_PORT_METHOD_OBJ_EXTERN(get_input_modes);
LPF2_DEFINE_PORT_METHOD_OBJ_EXTERN(get_output_modes);
LPF2_DEFINE_PORT_METHOD_OBJ_EXTERN(get_capabilities);
LPF2_DEFINE_PORT_METHOD_OBJ_EXTERN(get_info_str);
LPF2_DEFINE_PORT_METHOD_OBJ_EXTERN(speed_to_raw);
LPF2_DEFINE_PORT_METHOD_OBJ_EXTERN(raw_to_speed);

} // extern "C"