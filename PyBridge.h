#pragma once

extern "C" {
#include "py/runtime.h"
}

#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <vector>

/**
 * Link from a C++ object to the Python subclass it was made from. Base of the
 * trampolines (PortTrampoline, VirtualDeviceTrampoline), whose virtual methods
 * go to the Python overrides. Also used for the callbacks of a simple_hub, which
 * only needs the way to MicroPython's main task.
 *
 * - The native MicroPython object does not know the instance of the Python class
 *   around it: that has to be told with bind(). Without it, and for methods that
 *   the class does not override, the trampoline falls back to its default.
 * - The C++ side calls from any task: ports are polled by the hub's main task,
 *   hub emulation has tasks of its own. Python code only runs on tasks that
 *   MicroPython knows, with the GIL. From all others, a call is put into a queue
 *   and made on MicroPython's main task, at the next point where it takes
 *   scheduled callbacks. Those tasks never wait for Python: they may hold locks
 *   that a Python thread needs to go on.
 * - Objects may outlive the program that made them, until they are collected.
 *   Overrides are only called while lpf2_python_runs().
 */
class PyBridge
{
public:
    explicit PyBridge(mp_obj_t native) : m_native(native), m_self(native) {}
    virtual ~PyBridge();
    PyBridge(const PyBridge &) = delete;
    PyBridge &operator=(const PyBridge &) = delete;

    /** The instance of the Python class; the caller keeps it alive. */
    void bind(mp_obj_t instance) { m_self = instance; }
    /** The Python object has been finalised, but C++ holders may keep this one. */
    void orphan() { m_self = m_native = MP_OBJ_NULL; }

    /**
     * Runs `f` as the inherited method `name`: it does not find the override.
     * For the native methods of a Python object, which Python code reaches only
     * if the class has no override, or from inside of it through super(). `f`
     * must not raise.
     */
    template <typename F>
    auto inherited(qstr name, F &&f) const
    {
        const Entered entered(*this, name);
        return f();
    }

    /** `owner` is the shared handle to this object. Once, after construction. */
    static void enlist(PyBridge *bridge, const std::shared_ptr<void> &owner);
    /** From the polling task: repeats a request that did not get through. */
    static void retry();
    /** On MicroPython's main task: makes the calls that wait. */
    static void dispatch();

    /** Whether the current task may run Python code. */
    static bool inPython();

protected:

    /**
     * Looks up a method that the Python class defines itself. False if it has
     * none, or if that one is running right now and came back here through
     * super(). `call` has room for `N` arguments, filled from call.args[0] on.
     */
    template <size_t N>
    struct Call
    {
        mp_obj_t dest[2 + (N ? N : 1)];
        mp_obj_t *args = dest + 2;
        qstr name = 0;
    };
    template <size_t N>
    bool find(qstr name, Call<N> &call) const
    {
        call.name = name;
        return findMethod(name, call.dest);
    }
    /** May raise. */
    template <size_t N>
    mp_obj_t run(Call<N> &call) const { return runMethod(call.name, N, call.dest); }
    /**
     * Prints an exception instead of raising it, at most once a second, and
     * returns MP_OBJ_NULL then.
     */
    template <size_t N>
    mp_obj_t tryRun(Call<N> &call) const { return tryRunMethod(call.name, N, call.dest); }
    /** A method that returns nothing means "worked". */
    static int toResult(mp_obj_t ret) { return ret == mp_const_none ? 0 : mp_obj_get_int(ret); }

    /** Runs `f`, which may raise; an exception is printed as by tryRun(). */
    template <typename F>
    void attempt(F &&f) const
    {
        nlr_buf_t nlr;
        if (nlr_push(&nlr) == 0)
        {
            f();
            nlr_pop();
        }
        else
            report(MP_OBJ_FROM_PTR(nlr.ret_val));
    }

    /** Queues a call. The oldest is dropped when Python does not keep up. */
    void defer(std::function<void()> call);
    /** Asks for poll() on MicroPython's main task, at most once at a time. */
    void requestPoll();
    virtual void poll() {}

private:
    bool findMethod(qstr name, mp_obj_t *dest) const;
    mp_obj_t runMethod(qstr name, size_t nArgs, mp_obj_t *dest) const;
    mp_obj_t tryRunMethod(qstr name, size_t nArgs, mp_obj_t *dest) const;
    void makeCalls(bool allowed);
    void report(mp_obj_t exc) const;

    struct Running
    {
        mp_uint_t thread;
        qstr name;
    };
    void enter(qstr name) const;
    void leave(qstr name) const;
    struct Entered
    {
        Entered(const PyBridge &b, qstr n) : bridge(b), name(n) { bridge.enter(name); }
        ~Entered() { bridge.leave(name); }
        const PyBridge &bridge;
        const qstr name;
    };
    static constexpr size_t MAX_CALLS = 32;

    mp_obj_t m_native;
    mutable mp_obj_t m_self;
    mutable std::vector<Running> m_running; // under the GIL
    mutable mp_uint_t m_lastReport = 0;

    std::mutex m_mutex; // the two below
    std::vector<std::function<void()>> m_calls;
    bool m_pollWanted = false;
};

/**
 * Whether Python code runs that an exception from an override could stop. The
 * board's firmware defines it; by default always.
 */
extern "C" bool lpf2_python_runs(void);

/**
 * In a make_new() slot: the instance of the Python subclass that is being made,
 * or MP_OBJ_NULL. Only known when the class has an __init__() that calls
 * super().__init__().
 */
mp_obj_t lpf2_instance_in_init(const mp_obj_t *args);
