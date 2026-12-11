#include "mod_types.h"
#include "lpf2_mp_version.h"
#include "py/objstr.h"

extern "C" {

// Central hook — call from board loop. Pumps every registered
// Python-created C++ object that has an update() method.
// HubEmulation is excluded: it runs its own FreeRTOS task.
extern "C" void lpf2_update_all(void)
{
#if CONFIG_BT_NIMBLE_ENABLED
    lpf2_reg_update_all<Lpf2::Hub>();
#endif
    lpf2_reg_update_all<Lpf2::Port>();
    lpf2_reg_update_all<Lpf2::Virtual::Device>();
    lpf2_reg_update_all<Lpf2::Local::EmulatedPort>();
    PyBridge::retry();
}

/* --- lpf2.local --- */
LPF2_DEFINE_MOD_WITH_GLOB(local,
    { MP_ROM_QSTR(MP_QSTR_port),          MP_ROM_PTR(&lpf2_local_port_type) },
    { MP_ROM_QSTR(MP_QSTR_emulated_port), MP_ROM_PTR(&lpf2_emulated_port_type) }
);

/* --- lpf2.virtual --- */
LPF2_DEFINE_MOD_WITH_GLOB(virtual,
    { MP_ROM_QSTR(MP_QSTR_port),   MP_ROM_PTR(&lpf2_virtual_port_type) },
    { MP_ROM_QSTR(MP_QSTR_device), MP_ROM_PTR(&lpf2_virtual_device_type) }
);

/* --- lpf2.devices --- */
LPF2_DEFINE_MOD_WITH_GLOB(devices,
    LPF2_GET_LPF2_TYPE_REG(basic_motor),
    LPF2_GET_LPF2_TYPE_REG(encoder_motor),
    LPF2_GET_LPF2_TYPE_REG(color_sensor),
    LPF2_GET_LPF2_TYPE_REG(distance_sensor),
    LPF2_GET_LPF2_TYPE_REG(color_distance_sensor),
    LPF2_GET_LPF2_TYPE_REG(hub_led),
    LPF2_GET_LPF2_TYPE_REG(accelerometer),
    LPF2_GET_LPF2_TYPE_REG(gyroscope),
#if LPF2_HAS_PORT_EXPANDER
    LPF2_GET_LPF2_TYPE_REG(port_expander),
#endif
    { MP_ROM_QSTR(MP_QSTR_registerDefault), MP_ROM_PTR(&lpf2_devices_register_default_obj) }
);

#if LPF2_HAS_PORT_EXPANDER
/* --- lpf2.port_expander.port_num --- */
LPF2_DEFINE_MOD_WITH_GLOB_STATIC(port_expander_port_num,
    { MP_ROM_QSTR(MP_QSTR_A), MP_ROM_INT((uint8_t)Lpf2::PortExpander::PortNum::A) },
    { MP_ROM_QSTR(MP_QSTR_B), MP_ROM_INT((uint8_t)Lpf2::PortExpander::PortNum::B) },
    { MP_ROM_QSTR(MP_QSTR_C), MP_ROM_INT((uint8_t)Lpf2::PortExpander::PortNum::C) },
    { MP_ROM_QSTR(MP_QSTR_D), MP_ROM_INT((uint8_t)Lpf2::PortExpander::PortNum::D) }
);

/* --- lpf2.port_expander --- */
LPF2_DEFINE_MOD_WITH_GLOB(port_expander,
    LPF2_GET_LPF2_TYPE_REG(virtual_port_expander_device),
    { MP_ROM_QSTR(MP_QSTR_port_num), MP_ROM_PTR(&LPF2_GET_MOD(port_expander_port_num)) }
);
#endif

/* --- lpf2 --- */
static MP_DEFINE_STR_OBJ(lpf2_version_str_obj, LPF2_MP_VERSION);

LPF2_DEFINE_MOD_WITH_GLOB_ATTR_USED(lpf2,
    { MP_ROM_QSTR(MP_QSTR___version__), MP_ROM_PTR(&lpf2_version_str_obj) },
    LPF2_GET_LPF2_MOD_REG(hub_type),
    LPF2_GET_LPF2_MOD_REG(device_type),
    LPF2_GET_LPF2_MOD_REG(alerts),
    LPF2_GET_LPF2_MOD_REG(battery_type),
    LPF2_GET_LPF2_MOD_REG(button_state),
    LPF2_GET_LPF2_MOD_REG(color),
    LPF2_GET_LPF2_MOD_REG(port_num),
    LPF2_GET_LPF2_MOD_REG(motor_setting),
    LPF2_GET_LPF2_MOD_REG(battery),
#if CONFIG_BT_NIMBLE_ENABLED
    LPF2_GET_LPF2_MOD_REG(hub_property),
#endif
    LPF2_GET_LPF2_MOD_REG(local),
    LPF2_GET_LPF2_MOD_REG(virtual),
    LPF2_GET_LPF2_MOD_REG(devices),
#if LPF2_HAS_PORT_EXPANDER
    LPF2_GET_LPF2_MOD_REG(port_expander),
#endif
    LPF2_GET_LPF2_TYPE_REG(port),
    LPF2_GET_LPF2_TYPE_REG(mode),
    LPF2_GET_LPF2_TYPE_REG(version),
#if CONFIG_BT_NIMBLE_ENABLED
    LPF2_GET_LPF2_TYPE_REG(hub_emulation),
#endif
    LPF2_GET_LPF2_TYPE_REG(device_descriptor),
#if CONFIG_BT_NIMBLE_ENABLED
    LPF2_GET_LPF2_TYPE_REG(hub),
#endif
);

MP_REGISTER_MODULE(MP_QSTR_lpf2, LPF2_GET_MOD(lpf2));
} // extern "C"
