#include "PyBridge.h"

extern "C" {
#include "py/gc.h"
#include "py/mphal.h"
#include "py/mpthread.h"
#include "py/objtype.h"
}

#include <algorithm>
#include <utility>

namespace
{
    struct Entry
    {
        PyBridge *bridge;
        std::weak_ptr<void> owner;
    };

    // Function-local, because ports may be made before static constructors of
    // other files have run.
    std::mutex &listMutex()
    {
        static std::mutex m;
        return m;
    }
    std::vector<Entry> &list()
    {
        static std::vector<Entry> v;
        return v;
    }

    std::atomic<bool> s_scheduled = false;
    std::atomic<bool> s_retry = false;

}

extern "C" __attribute__((weak)) bool lpf2_python_runs(void)
{
    return true;
}

extern "C" {
static mp_obj_t lpf2_bridge_dispatch(mp_obj_t unused)
{
    (void)unused;
    static bool busy = false; // under the GIL
    s_scheduled = false;
    if (busy)
    {
        s_retry = true;
        return mp_const_none;
    }
    busy = true;
    // While the scheduler is locked, as in every callback, the VM does not
    // release the GIL. An override that takes long or never ends would shut out
    // the task that receives the host's STOP.
    mp_sched_unlock();
    PyBridge::dispatch(); // does not raise
    mp_sched_lock();
    busy = false;
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_1(lpf2_bridge_dispatch_obj, lpf2_bridge_dispatch);
}

static void request()
{
    if (s_scheduled.exchange(true))
        return;
    if (!mp_sched_schedule(MP_OBJ_FROM_PTR(&lpf2_bridge_dispatch_obj), mp_const_none))
    {
        s_scheduled = false; // the scheduler's queue is full
        s_retry = true;
    }
}

PyBridge::~PyBridge()
{
    std::lock_guard<std::mutex> lock(listMutex());
    std::erase_if(list(), [this](const Entry &e) { return e.bridge == this; });
}

void PyBridge::enlist(PyBridge *bridge, const std::shared_ptr<void> &owner)
{
    std::lock_guard<std::mutex> lock(listMutex());
    list().push_back({bridge, owner});
}

void PyBridge::retry()
{
    if (s_retry.exchange(false))
        request();
}

void PyBridge::dispatch()
{
    // The calls may make or drop ports, and other tasks may drop the last
    // reference meanwhile: hold each object while it is used, and no lock.
    std::vector<std::pair<PyBridge *, std::shared_ptr<void>>> alive;
    {
        std::lock_guard<std::mutex> lock(listMutex());
        for (const Entry &e : list())
            if (std::shared_ptr<void> owner = e.owner.lock())
                alive.emplace_back(e.bridge, std::move(owner));
    }
    for (auto &[bridge, owner] : alive)
        bridge->makeCalls(lpf2_python_runs());
}

bool PyBridge::inPython()
{
    // The firmware's own code on a MicroPython task (menu, protocol) does not
    // count: an exception would find no handler there.
    return mp_thread_get_state() != nullptr && MP_STATE_THREAD(nlr_top) != nullptr;
}

void PyBridge::defer(std::function<void()> call)
{
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_calls.size() >= MAX_CALLS)
            m_calls.erase(m_calls.begin());
        m_calls.push_back(std::move(call));
    }
    request();
}

void PyBridge::requestPoll()
{
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_pollWanted)
            return;
        m_pollWanted = true;
    }
    request();
}

void PyBridge::makeCalls(bool allowed)
{
    std::vector<std::function<void()>> calls;
    bool wanted;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        calls.swap(m_calls);
        wanted = std::exchange(m_pollWanted, false);
    }
    if (!allowed)
        return;
    for (auto &call : calls)
    {
        nlr_buf_t nlr;
        if (nlr_push(&nlr) == 0)
        {
            call();
            nlr_pop();
        }
        else
            report(MP_OBJ_FROM_PTR(nlr.ret_val));
    }
    if (wanted)
        poll();
}

bool PyBridge::findMethod(qstr name, mp_obj_t *dest) const
{
    if (m_self == m_native) // not bound, or finalised
        return false;
    const mp_uint_t thread = mp_thread_get_id();
    for (const Running &r : m_running)
        if (r.thread == thread && r.name == name)
            return false;
    mp_load_method_maybe(m_self, name, dest);
    // The inherited native method is bound to the native object. It would only
    // call back into here.
    return dest[0] != MP_OBJ_NULL && dest[1] != m_native;
}

void PyBridge::enter(qstr name) const
{
    m_running.push_back({mp_thread_get_id(), name});
}

void PyBridge::leave(qstr name) const
{
    const mp_uint_t thread = mp_thread_get_id();
    const auto it = std::find_if(m_running.begin(), m_running.end(),
                                 [&](const Running &r) { return r.thread == thread && r.name == name; });
    if (it != m_running.end())
        m_running.erase(it);
}

mp_obj_t PyBridge::runMethod(qstr name, size_t nArgs, mp_obj_t *dest) const
{
    // Not with Entered: an exception does not run destructors.
    enter(name);
    nlr_buf_t nlr;
    if (nlr_push(&nlr) == 0)
    {
        mp_obj_t ret = mp_call_method_n_kw(nArgs, 0, dest);
        nlr_pop();
        leave(name);
        return ret;
    }
    leave(name);
    nlr_jump(nlr.ret_val);
}

mp_obj_t PyBridge::tryRunMethod(qstr name, size_t nArgs, mp_obj_t *dest) const
{
    nlr_buf_t nlr;
    if (nlr_push(&nlr) == 0)
    {
        mp_obj_t ret = runMethod(name, nArgs, dest);
        nlr_pop();
        return ret;
    }
    report(MP_OBJ_FROM_PTR(nlr.ret_val));
    return MP_OBJ_NULL;
}

void PyBridge::report(mp_obj_t exc) const
{
    if (mp_obj_is_subclass_fast(MP_OBJ_FROM_PTR(mp_obj_get_type(exc)), MP_OBJ_FROM_PTR(&mp_type_Exception)))
    {
        // update() is called a few hundred times a second, and may fail each time.
        const mp_uint_t now = mp_hal_ticks_ms();
        if (m_lastReport == 0 || now - m_lastReport >= 1000)
        {
            mp_obj_print_exception(&mp_plat_print, exc);
            m_lastReport = now | 1; // not 0
        }
        return;
    }
    // SystemExit or KeyboardInterrupt: it is meant for the program, not only for
    // this method, which must not be called again.
    m_self = m_native;
    mp_sched_exception(exc);
}

mp_obj_t lpf2_instance_in_init(const mp_obj_t *args)
{
    // super().__init__(...) calls make_new() with the arguments that follow the
    // instance (native_base_init_wrapper() in py/objtype.c), so it is the word
    // before them. In any other call that word is something else, perhaps no
    // object at all: look at it only if it is a live block of the heap.
    if (args == nullptr)
        return MP_OBJ_NULL;
    const mp_obj_t candidate = args[-1];
    if (!mp_obj_is_obj(candidate))
        return MP_OBJ_NULL;
    const auto *instance = (const mp_obj_instance_t *)MP_OBJ_TO_PTR(candidate);
    if (gc_nbytes(instance) < sizeof(mp_obj_instance_t) + sizeof(mp_obj_t))
        return MP_OBJ_NULL;
    const mp_obj_type_t *type = instance->base.type;
    if (gc_nbytes(type) < sizeof(mp_obj_type_t) || !mp_obj_is_instance_type(type))
        return MP_OBJ_NULL;
    // Until make_new() returns, this stands for the native object.
    if (instance->subobj[0] != MP_OBJ_FROM_PTR(&mp_native_base_init_wrapper_obj))
        return MP_OBJ_NULL;
    return candidate;
}
