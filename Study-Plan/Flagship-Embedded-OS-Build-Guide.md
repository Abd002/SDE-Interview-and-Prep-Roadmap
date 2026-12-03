# Building the OSEK Kernel — The Full Guide (No Board Needed to Start)

> The step-by-step build guide for the [OSEK kernel plan](Flagship-Embedded-OS.md), part of [SecureFleet](Flagship-SecureFleet.md). Written 3 Dec 2026.

**What you'll build:** your own OSEK/VDX-style real-time kernel in C++20. Most of it can be built **with no board at all**:

| Part | Where it runs | Needs the board? | Ends with |
|---|---|---|---|
| **A. The OSEK kernel core** | Your PC, inside a simulator you write | No | `v0.5`: a complete OSEK BCC1/ECC1 kernel running real task code on Linux, with scenario tests |
| **B. The real ARM port** | An **emulated STM32F4 Discovery** in Renode | No | `v1.0`: the same kernel on Cortex-M4, with memory protection between tasks |
| **C. The real board** | Your STM32F4 Discovery | Yes | Real timing numbers, real LEDs and buttons, comparison with FreeRTOS and Trampoline |

After Part C, the main plan continues with secure boot (M6), the QML dashboard (M7) and the AUTOSAR-style slice (M8).

**How we work:**
- **No books or manuals.** Everything you need is taught in this guide, taken from the real sources and checked against real code:
  - the OSEK/VDX OS 2.2.3 rules, checked against Trampoline's OSEK quick-reference card and its kernel code;
  - ARM's Cortex-M rules;
  - ST's STM32F407 manual;
  - the **FreeRTOS** and **Trampoline** source code, both their Cortex-M ports and their PC (POSIX) ports;
  - Renode's STM32F4 board files and test suite.

  Each fact names its source.
- **No code from me.** I explain what to build and how the real kernels do it, and you choose and write it. When you're stuck, paste your code or error and I'll guide you.
- **One milestone at a time.** Tell me "K1 done" (or what broke) and we review it together before the next one.

---

## Part 0 — The big picture

### 0.1 Three ways to run the same kernel

The trick that makes "no board" possible: the kernel core never touches hardware. Everything hardware-specific goes through a small **port**, and you write three ports:

| Port | What it is | What it proves | What it can't prove |
|---|---|---|---|
| **Fake port** (`port/fake`) | Doesn't run task code at all; it records what the core asked for ("switch to task 3") | Every OSEK rule and error code, in fast unit tests with sanitizers | That tasks really run and switch |
| **Simulator port** (`port/sim`) | Runs real task code on Linux. Each task has its own stack, and "interrupts" come from a virtual clock you control | Real preemption, interrupts, events, alarms, whole applications, repeatably | Anything about ARM: registers, timing, memory protection |
| **Cortex-M4 port** (`port/cm4`) | The real thing: startup, PendSV switch, SVC, MPU | Everything, in Renode first, then on the board | Real timing (only the board gives real cycle counts) |

FreeRTOS and Trampoline both do the same: each has a Cortex-M port **and** a POSIX (Linux) port, built around the same portable kernel.

### 0.2 Folders

```
osek-cpp/
├── kernel/core/      tasks, ready queue, scheduler, resources, events, counters, alarms, hooks, errors
│                     (pure C++: no registers, no Linux calls)
├── kernel/api/       the OSEK C API (extern "C", standard names) + a typed C++ API
├── kernel/config/    compile-time configuration: which tasks/resources/events/alarms exist; all checked
├── port/fake/        for unit tests
├── port/sim/         Linux simulator: task stacks, virtual CPU, virtual interrupts, virtual time
├── port/cm4/         Cortex-M4: startup, vector table, context switch (small assembly file), MPU, faults
├── board/stm32f4/    clocks, GPIO, UART for the STM32F4 Discovery (Renode and the real board)
├── apps/             demo applications + scenario test applications
├── tests/            unit tests (fake port) and scenario tests (sim port, later Renode)
└── docs/             one short design note per big decision
```

### 0.3 The port: the only door between the kernel and the machine

In plain words, the core needs the port to:
1. **Prepare a task to start from the beginning**, on its own empty stack.
2. **Start the very first task** (this never returns).
3. **Request a switch**: "the running task must change; do it as soon as it's safe". On Cortex-M that sets PendSV pending; in the simulator, it sets your own "switch pending" flag.
4. **Block and unblock interrupts**, at two levels:
   - "all interrupts" (for OSEK's `DisableAllInterrupts`);
   - "only interrupts that may call the OS" (category 2), which is what the kernel uses internally.
5. **Tell where we are**: in a task, in an interrupt, or in a hook. OSEK calls this the **call level** and needs it for error checks.
6. **Idle** when nothing is ready.
7. Later (Part B): program memory protection, and switch between privileged and unprivileged mode.

Write this list as a C++20 **concept** in `kernel/core`. Each port is a class that satisfies it, and the core is a template on the port. There are no virtual calls; the compiler checks that each port has every function.

---

## Part A — The OSEK core on your PC

### What OSEK is, in plain words
*(Source: OSEK/VDX OS 2.2.3, checked against Trampoline's OSEK quick-reference card, `documentation/qrdc/osek_qrdc.pdf`.)*

- OSEK is a **static** real-time OS standard from the car industry. Every task, resource, event and alarm is **known before the program runs**, so there's no creating tasks at run time and no heap. That's why it fits compile-time C++ so well.
- **Priorities:** a bigger number means a higher priority, and 0 is the lowest.
- **Status codes** (each service returns one):

  | Value | Code |
  |---|---|
  | 0 | `E_OK` |
  | 1 | `E_OS_ACCESS` |
  | 2 | `E_OS_CALLEVEL` |
  | 3 | `E_OS_ID` |
  | 4 | `E_OS_LIMIT` |
  | 5 | `E_OS_NOFUNC` |
  | 6 | `E_OS_RESOURCE` |
  | 7 | `E_OS_STATE` |
  | 8 | `E_OS_VALUE` |
- **Standard vs extended status:**
  - "extended" is the debug build: every check is done (bad IDs, wrong caller and so on);
  - "standard" is the production build: only a few errors are reported (for example `E_OS_LIMIT`, and the alarm `E_OS_NOFUNC`/`E_OS_STATE`).

  Make this a compile-time switch. Your tests run both.
- **Conformance classes:**

  | Class | Tasks | Activations | Priorities |
  |---|---|---|---|
  | BCC1 | basic tasks only | one queued activation each | one task per priority |
  | BCC2 | basic | several activations queued | several tasks may share a priority |
  | ECC1 / ECC2 | adds extended tasks (they can wait for events) | extended tasks always have one activation | as BCC1 / BCC2 |

  **Build BCC1 → ECC1 first; BCC2/ECC2 come almost free if you design the ready queue right (K1).**

---

### K0 — Project skeleton (week 1)

**Build:**
- Repo with a licence (MIT or Apache-2.0).
- CMake, presets for "host debug + sanitizers" and (later) "arm".
- GoogleTest.
- GitHub Actions running the tests with AddressSanitizer and UBSan.
- Compiler warnings as errors.
- The port concept (§0.3), and an empty fake port that satisfies it.
- `docs/000-architecture.md`: copy the table in §0.1 and the folder tree in your own words.

**Done when:** CI is green on an empty test, and a port missing one function fails to compile with a readable message.

---

### K1 — Tasks and the scheduler (weeks 2–3)

**What you need to know** *(OSEK 2.2.3 task management, checked against the reference card)*:
- **Basic task states:** suspended → ready → running → suspended. Extended tasks add **waiting** (K4).
- **Services:**
  - **`ActivateTask(id)`:** suspended → ready. If the task is already active and has no activations left → **`E_OS_LIMIT`**. A bad id → `E_OS_ID` (extended status).
  - **`TerminateTask()`:** the caller → suspended. On success it **never returns**.
    - Holding a resource → `E_OS_RESOURCE`.
    - Called from an interrupt → `E_OS_CALLEVEL`.
  - **`ChainTask(id)`:** terminate yourself, then activate `id`, as one step.
    - **Chaining to yourself is allowed:** you're terminated first, so the activation succeeds.
    - If the target has no activations left → `E_OS_LIMIT`, and **the caller is not terminated**.
  - **`Schedule()`:** "if someone more important is ready, let them run now". Non-preemptive tasks use it to offer a switch point. Same errors as `TerminateTask`.
  - **`GetTaskID(ref)`, `GetTaskState(id, ref)`:** simple queries.
- **Full-preemptive tasks:** the moment a higher-priority task becomes ready, it runs.
- **Non-preemptive tasks:** they only lose the CPU at `TerminateTask`, `ChainTask`, `Schedule` or `WaitEvent`.
- **Ordering rules inside one priority level** (these matter for your data structure):
  - a newly activated task goes to the **back** of its priority's queue;
  - a **preempted** task goes to the **front**: it's treated as the oldest, so it continues first;
  - a task released from waiting (K4) goes to the **back**.
- **When a task terminates,** its stack is thrown away. The next activation starts it **from the first line, on an empty stack**. So "prepare a fresh start" happens on **every** activation, not once.

**Design decisions:**

1. **The ready queue.** The obvious idea, "one bit per priority, since BCC1 has unique priorities", **breaks** once resources arrive in K3:
   - a task holding a resource runs at the resource's **ceiling priority**, which equals the priority of another task;
   - if it's preempted there, two tasks sit at the same priority, and the preempted one must be first.

   So build: **a bitmap of non-empty priority levels**, where "highest ready" is one `std::countl_zero` (one `CLZ` instruction on ARM), **plus a small FIFO per level**. Size each FIFO at compile time (the tasks whose base priority or reachable ceiling is that level). This also gives you BCC2 for free.
   - FreeRTOS uses one list per priority plus an optional `CLZ` bitmap (`configUSE_PORT_OPTIMISED_TASK_SELECTION`).
   - Trampoline also keeps a ready list ordered by priority.
2. **The running task isn't in the ready queue.** The scheduler compares "highest ready priority" with "running task's **current** priority" and switches only if it's **strictly higher**.
3. **Two tables per task:**
   - a **constant** one (entry function, base priority, stack, max activations, basic/extended, preemptive or not);
   - a **changing** one (state, activations left, current priority, saved context, events, held resources).

   The constant table lives in flash on ARM.
4. **A single kernel state object:** running task, call level, interrupt-lock nesting, application mode, and the error info for `ErrorHook`.

**Build:** everything above in `kernel/core`, with the fake port. Calling `TerminateTask` with the fake port just records "terminated, switch to X" and returns, so tests can continue.

**Prove (unit tests):**
- every service, every error code, in both standard and extended status;
- preemption order;
- the preempted-task-goes-first rule;
- `ChainTask` to self;
- `E_OS_LIMIT` leaves the caller running;
- non-preemptive tasks don't get preempted by activations.

**Explain back:**
- Why must the preempted task be first at its level?
- Why doesn't one bit per priority work once resources exist?
- What's the difference between base priority and current priority?

---

### K2 — The simulator: real task code on Linux (weeks 4–5)

**What you need to know** *(source: the FreeRTOS POSIX port, `portable/ThirdParty/GCC/Posix/port.c`, and the Trampoline POSIX port, `machines/posix/`)*:

The two real kernels do it in two different ways:

| | FreeRTOS POSIX port | Trampoline POSIX port | **Recommended for you** |
|---|---|---|---|
| **A task is…** | a real **pthread**; only one may run at a time, and the others wait on a condition variable | a piece of code on its **own stack** in one single thread; it creates the stack with an alternate signal stack trick and switches with `setjmp`/`longjmp` | a **fiber**: its own stack in one single thread, switched with `swapcontext` (`ucontext`) |
| **Interrupts are…** | real Linux signals (`SIGALRM` for the tick) | real Linux signals (`SIGALRM`, `SIGUSR2` for counters) | **virtual interrupts** from a virtual clock that your test controls |
| **Blocking interrupts** | careful signal masking | `sigprocmask` | a flag in your virtual CPU, mirroring Cortex-M `BASEPRI` and `PRIMASK` |
| **Good for** | easy debugging (each task shows up in gdb) | closest to a real single-CPU kernel | **repeatable tests**: the same test always runs the same way |

**Why fibers + virtual interrupts:**
- **`swapcontext`** saves the current registers and stack pointer into one structure and loads another. That's a context switch, the same idea as your future PendSV handler, just done by the C library.
  - It's still in glibc on Linux and works on your CachyOS, even though POSIX removed it from the standard in 2008.
  - One honest detail: glibc's `swapcontext` also saves the signal mask with a system call, so it's slower than a real switch. Irrelevant for a simulator, and a nice thing to know.
- **Interrupts only happen at "interrupt points"**: when a task enters or leaves any kernel service, or calls a `sim::cpu_step()` that you put inside task loops to say "time passes here".
  - The test says things like "at tick 5, raise interrupt 3".
  - A failing test fails the **same way every time**, so you can debug it. The raftkv plan uses the same idea (deterministic simulation), and so do serious distributed-systems teams.
- **AddressSanitizer and stack switching:** ASan needs to be told when you switch stacks. Use `__sanitizer_start_switch_fiber` and `__sanitizer_finish_switch_fiber` (from `<sanitizer/common_interface_defs.h>`) around each switch, or it reports false errors.

**Make the virtual CPU mirror the Cortex-M** so everything you learn transfers:
- a "switch pending" flag (= PendSV pending) that's handled only when no interrupt is running;
- interrupt priorities, and a "mask below level N" register (= `BASEPRI`);
- category-1 interrupts above the OS level and category-2 below it.

**OSEK interrupts and OS control** *(OSEK 2.2.3, checked against the reference card)*:
- **Category 1 ISRs** never call the OS: they're the fastest, and the OS doesn't even know they ran.
- **Category 2 ISRs** may call some services (`ActivateTask`, `SetEvent`, alarm services, `GetTaskID`…). If they activate a task, the switch happens **when the outermost ISR ends**, never in the middle.
- **Not allowed from an ISR** → `E_OS_CALLEVEL`: `TerminateTask`, `ChainTask`, `Schedule`, `WaitEvent`, `ClearEvent`.
- **Interrupt services:**
  - `DisableAllInterrupts`/`EnableAllInterrupts`: block everything, **can't be nested**;
  - `SuspendAllInterrupts`/`ResumeAllInterrupts`: everything, **can be nested**;
  - `SuspendOSInterrupts`/`ResumeOSInterrupts`: only category 2, can be nested.
- **`StartOS(mode)`:**
  1. activates the tasks (and later the alarms) marked "autostart" for that application mode;
  2. calls `StartupHook`;
  3. starts scheduling.

  It **never returns**.
- **`ShutdownOS(error)`** calls `ShutdownHook` and never returns.
- **Hooks:**
  - `ErrorHook` is called whenever a service returns something other than `E_OK`, but never from inside `ErrorHook` itself (no recursion);
  - `PreTaskHook` runs just after a task gets the CPU, and `PostTaskHook` just before it loses it.

**Build:**
- the sim port;
- ISR1/ISR2 with interrupt nesting;
- the interrupt services;
- `StartOS`/`ShutdownOS`;
- the hooks;
- a task returning without `TerminateTask` goes to an error handler (AUTOSAR calls this `E_OS_MISSINGEND`).

**Prove (scenario tests on the sim port):**
- a low task is preempted by an activation from an ISR2 **exactly at the end of the ISR**;
- an ISR1 inside `SuspendOSInterrupts` still runs;
- hooks are called in the right order;
- the same scenario run 1,000 times gives the same trace.

**Explain back:**
- Why do ISR2 switches wait until the outermost ISR ends?
- Fibers vs threads for simulating a single CPU?
- Why are deterministic tests worth the effort?

---

### K3 — Resources and the priority ceiling (week 6)

**What you need to know** *(OSEK 2.2.3 resource management, checked against the reference card)*:
- **The problem: priority inversion.**
  - A low-priority task holds a lock, and a high-priority task needs it and has to wait.
  - Then a **medium**-priority task, which doesn't need the lock, preempts the low one.
  - Now the high task waits for the medium one, for an unbounded time. This really happened on NASA's Mars Pathfinder in 1997.
- **OSEK's fix: the priority ceiling protocol** (the "immediate" version):
  - Each resource has a **ceiling** = the highest priority of all tasks that use it. **Your compile-time config computes this; nobody writes it by hand.**
  - `GetResource` **raises** the caller's priority to the ceiling at once. So no other user of that resource can even start while it's held.
  - That's why OSEK resources **never block**: there's nothing to wait for, so **no deadlock is possible**. A high task is delayed at most once, by one lower task's critical section, before it starts.
- **Rules:**
  - Release in **LIFO order** (last taken, first released).
  - **Can't** `TerminateTask`, `ChainTask`, `Schedule` or `WaitEvent` while holding one → `E_OS_RESOURCE`.
  - **`GetResource` errors:** `E_OS_ID` (bad id), `E_OS_ACCESS` (already held, or the caller's base priority is above the ceiling).
  - **`ReleaseResource` errors:** `E_OS_ID`; `E_OS_NOFUNC` (not held, or not the last one taken); `E_OS_ACCESS`.
  - **`RES_SCHEDULER`** is a built-in resource whose ceiling is the highest task priority. Holding it makes the task non-preemptible by tasks, while interrupts still run.
- **Stretch:** resources shared with ISR2 (ceiling becomes an interrupt level) and OSEK **internal resources** (groups of tasks that never preempt each other).

**Design:**
- each held resource remembers the **previous priority** of its owner;
- each task keeps a **LIFO list** of the resources it holds (linked through the resource objects, so there's no extra memory);
- on release, the priority drops back and the scheduler checks whether someone else should run now.

**Prove:**
- a scenario where a medium task **can't** cause priority inversion;
- every error code;
- "release in wrong order" is caught;
- a resource's ceiling computed by the config matches what you'd compute by hand.

**Explain back:**
- Priority inheritance (Linux mutexes, FreeRTOS mutexes) vs the OSEK ceiling: which blocks, which needs to know users in advance, and why does OSEK prefer the ceiling?

---

### K4 — Extended tasks and events: ECC1 (week 7)

**What you need to know** *(OSEK 2.2.3 event mechanism, checked against the reference card)*:
- **Ownership:** an **event** is a bit in a mask **owned by one extended task**.
  - Anyone may set it: tasks, ISR2 and alarms.
  - Only the owner can wait for it or clear it.
- **`WaitEvent(mask)`:** if none of those events are set, the task goes to **waiting**, and it keeps its stack. **This is why extended tasks need their own stacks.**
  - Not an extended task → `E_OS_ACCESS`.
  - Holding a resource → `E_OS_RESOURCE`.
  - Called from an ISR → `E_OS_CALLEVEL`.
- **`SetEvent(task, mask)`:** if the target was waiting for any of those events, it becomes ready (at the **back** of its level) and may preempt the caller.
  - Not an extended task → `E_OS_ACCESS`.
  - Task suspended → **`E_OS_STATE`**.
- **`ClearEvent(mask)`:** only by the owner, not from an ISR.
- **`GetEvent(task, ref)`:** same `E_OS_ACCESS` and `E_OS_STATE` checks as `SetEvent`.
- **Activating an extended task clears all its events.**

**Design:**
- per task: "events set" and "events waited for" masks;
- the event bit names come from the config;
- the config checks that **events only belong to extended tasks** and that **extended tasks have exactly one activation**.

**Stack note:** basic tasks never wait, so they always finish in LIFO order. Real OSEK kernels use that to let **all basic tasks share one stack**, saving RAM. Note it as a later optimisation in `docs/`; it's a great interview detail.

**Prove:**
- set before wait, so the task doesn't block;
- wait then set from an ISR2;
- events cleared on reactivation;
- every error;
- a producer/consumer pair through events.

**Explain back:**
- Why do basic tasks not need their own stacks but extended tasks do?

---

### K5 — Counters, alarms and application modes (weeks 8–9)

**What you need to know** *(OSEK 2.2.3 alarms, checked against the reference card and Trampoline's `os/tpl_os_alarm_kernel.c`)*:
- A **counter** counts ticks, usually from a timer interrupt. Each counter has:
  - **max allowed value** (after it, it wraps to 0);
  - **ticks per base** (for unit conversion);
  - **min cycle** (the smallest allowed alarm cycle).

  `GetAlarmBase` returns these three.
- An **alarm** is attached to one counter. When it expires it does one action:
  - **activate a task**;
  - **set an event**;
  - **call an alarm callback** (a short function; inside it, only `SuspendAllInterrupts`/`ResumeAllInterrupts` may be called).
- **Services:**
  - **`SetRelAlarm(alarm, offset, cycle)`:** expire `offset` ticks from now, then every `cycle` ticks if `cycle` > 0. `offset` must be > 0. Values outside the min cycle/max range → `E_OS_VALUE` (extended).
  - **`SetAbsAlarm(alarm, start, cycle)`:** expire when the counter **reaches** `start`.
  - Setting an alarm that's **already running** → **`E_OS_STATE`** (Trampoline's code returns exactly this).
  - **`CancelAlarm`** and **`GetAlarm`** on an alarm that isn't running → `E_OS_NOFUNC`.
- **Wrap-around:** counter values go around (… max, 0, 1 …). Every comparison must be done in modulo arithmetic. This is the classic bug: test it right at the wrap point.
- **Application modes:** `StartOS(mode)` chooses which tasks and alarms autostart. A typical use is "normal" vs "diagnostic" mode.

**Design:**
- **Per counter, keep armed alarms in a list sorted by time-to-expiry.** Then each tick only looks at the front: insertion is O(n) and the tick is O(1). That's the right trade, because ticks happen far more often than arming.
- The counter is advanced by a tick ISR2 (sim: the virtual timer; Cortex-M: SysTick).
- **All alarm actions for one tick run first; rescheduling happens once at the end of that ISR.**

**Prove:**
- cyclic alarms are exact over 10,000 ticks;
- alarms across the wrap point;
- two alarms expiring on the same tick;
- every error;
- autostart per application mode;
- a cyclic alarm activating a task every 10 ticks, in the sim, with exact timestamps.

**Explain back:**
- Sorted list vs scan-all vs timer wheel (Linux uses timer wheels): when is each best?

---

### K6 — Compile-time config, the C API, and the full test suite (weeks 10–11)

**Compile-time configuration** (this replaces Trampoline's OIL files and their code generator):
- The whole system (tasks, priorities, stacks, resources and who uses them, events, alarms, app modes) is described in C++ in `kernel/config`.
- Checked at compile time with `consteval` and `static_assert`:
  - BCC1 priorities are unique;
  - extended tasks have one activation;
  - events only on extended tasks;
  - each resource's ceiling is computed from its users;
  - alarms point at existing tasks and events;
  - stack sizes are powers of two and big enough (for the MPU in Part B);
  - total RAM fits.
- A mistake becomes a **compile error with a readable message**, before the program ever runs. This is your best C++ showcase: see §7 of the main plan for the C++ features each part uses.

**The standard OSEK C API** in `kernel/api`, as a thin `extern "C"` layer:
- the real types: `TaskType`, `StatusType`, `TaskStateType`, `EventMaskType`, `TickType`, `AlarmBaseType`, `AppModeType`;
- the real constants: `SUSPENDED`, `READY`, `RUNNING`, `WAITING`, `INVALID_TASK`, `OSDEFAULTAPPMODE`;
- the declaration macros: `DeclareTask`, `TASK(name)`, `ISR(name)`, `ALARMCALLBACK(name)`.

A plain C OSEK application should compile against your kernel unchanged.

**The full scenario test suite:**
- Trampoline's functional tests follow the categories of the official OSEK test plan: **tasks (23 scenarios), alarms (16), hooks (12), events (8), interrupts (8), resources (7)**.
- Use those **categories and counts as your checklist**, and write each scenario yourself from the rules above. Trampoline is GPL-2.0: don't copy its tests or code.
- Add a **model-based random test**: a tiny, obviously-correct model of the OSEK rules, plus random sequences of API calls run against both your kernel and the model. They must always agree. It finds bugs you'd never think of.

**Release `v0.5`:**
- README: what's implemented, the test counts, how to run the simulator, and an example application.
- **CV line (honest at this point):** "Built an OSEK/VDX-style kernel core (BCC1/ECC1: tasks, priority-ceiling resources, events, alarms) in C++20 with compile-time configuration, verified by N scenario tests and model-based random testing in a deterministic PC simulator."

**Explain back** (interview-ready):
- Walk through `ActivateTask` from an ISR2 to the new task running.
- Why is OSEK static?
- What does your config catch at compile time?
- How does your random test work?

---

## Part B — The real ARM port, in an emulator (no board)

**The emulator:** **Renode** (free, open source) emulates the **STM32F4 Discovery** (`platforms/boards/stm32f4_discovery-kit.repl`).
- I checked its files: Cortex-M4 CPU, NVIC interrupt controller, SysTick, GPIO port D with the LED, USART2, RCC.
- **Memory protection works there:** Renode's own test suite (`tests/unit-tests/mpu.robot`) runs Zephyr's memory-protection and userspace tests on this exact board model.

**Differences from the real board** (from Renode's `stm32f4.repl`):
- **No CCM memory** (`0x10000000`) is defined. Keep stacks in normal SRAM, or add CCM in your own board file.
- **SRAM is 256 KB and flash 2 MB** in the model; the real chip has 128 KB + 64 KB CCM and 1 MB. Size your linker script for the **real** chip.
- **The SysTick frequency is fixed at 72 MHz** in the model. Set it to 168 MHz in your own `.repl` file, or your tick timing will be off.
- **Clock setup always "succeeds" instantly.** Real PLL bugs show up only on the board.
- **Timing isn't real.** Cycle counts are measured only on the board (Part C).

Install Renode on CachyOS from its GitHub releases or the AUR. **Renode tests run in GitHub Actions**: a Robot Framework test boots your firmware and waits for "ALL TESTS PASSED" on USART2.

### K7 — Boot on the emulated STM32F4 (weeks 12–13)

**What you need to know** (Cortex-M boot, from ARM's architecture rules and ST's manual):

1. **Power-on.** With the BOOT0 pin low, flash (`0x08000000`) appears at address 0. At reset the CPU reads two words: **word 0 = the starting stack pointer**, **word 1 = the reset handler's address**.
2. **The vector table.** Those two words start it: an array of handler addresses (SVC = 11, PendSV = 14, SysTick = 15, the chip's interrupts from 16).
   - Code addresses have **bit 0 set** (Thumb mode), or the CPU faults immediately.
   - Mark the table as kept (`KEEP`) in the linker script, so the linker doesn't throw it away.
3. **Your reset handler**, in order:
   1. copy initial values of global variables (`.data`) from flash to RAM;
   2. zero `.bss`;
   3. turn on the FPU: full access for coprocessors 10 and 11 in `CPACR`, address `0xE000ED88`, bits 20–23. FreeRTOS does this in `vPortEnableVFP`;
   4. run C++ static constructors (`.init_array`);
   5. call `main`.
4. **The linker script, in plain words:**
   - `MEMORY` says what exists: flash 1 MB at `0x08000000`, RAM 128 KB at `0x20000000`.
   - `SECTIONS` says where things go:
     - the vector table first, then code and constants, in flash;
     - `.data` **runs** in RAM but is **stored** in flash (two addresses, exported so the reset handler knows what to copy);
     - `.bss` in RAM;
     - the stack at the top of RAM.
5. **Clock to 168 MHz** (ST's manual; Trampoline's `system_stm32f4xx.c` uses the same values):
   1. turn on the 8 MHz external crystal (HSE);
   2. set the voltage scaling to scale 1;
   3. set flash **wait states to 5 *before* raising the clock** (flash can't keep up otherwise);
   4. set the PLL with M = 8, N = 336, P = 2 (→ **168 MHz**) and Q = 7 (→ 48 MHz for USB);
   5. set APB1 ÷4 (42 MHz) and APB2 ÷2 (84 MHz);
   6. switch the system clock to the PLL.
6. **UART:** USART2 TX = **PA2**, RX = **PA3**, alternate function **7**, on APB1 (42 MHz). Baud register ≈ 42,000,000 ÷ 115,200 = 22.79, split into a whole part and a ÷16 fraction. Work it out yourself and check it with me.
7. **LEDs:** PD12 green, PD13 orange, PD14 red, PD15 blue.
8. **Fault reports:** on a HardFault, print:
   - the **stacked PC** (the crashing instruction);
   - **CFSR** (`0xE000ED28`), **HFSR** (`0xE000ED2C`), and **MMFAR**/**BFAR** (`0xE000ED34`/`0xE000ED38`).

   Bit 2 of LR says whether the stack frame is on MSP or PSP. Turn the PC into a source line with `arm-none-eabi-addr2line`.

**Build:**
- the Cortex-M4F toolchain file (`-mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard`, with `-fno-exceptions -fno-rtti -fno-threadsafe-statics`);
- the linker script and startup code;
- ST's CMSIS device header (`stm32f407xx.h`, Apache-2.0) for register names, and no HAL;
- clock, LED, UART, fault report;
- your own `.repl` (SysTick at 168 MHz) and a Robot test in CI.

**Done when:** CI boots the firmware in Renode and sees `hello @ 168 MHz` on USART2, and a deliberate crash prints a correct fault report.

### K8 — The Cortex-M4 port: your kernel on ARM (weeks 14–16)

**What you need to know** (ARM exception rules; FreeRTOS `port.c` for ARM_CM4F; Trampoline `machines/cortex-m`):

1. **Two stack pointers:** **MSP** for the kernel and interrupts, **PSP** for tasks. Both kernels do this.
2. **On interrupt entry the CPU itself pushes 8 words:** R0–R3, R12, LR, PC, xPSR. If the task used the FPU, it adds S0–S15 + FPSCR, 26 words in all.
3. **What it doesn't save: R4–R11 and S16–S31.** C's calling rules (AAPCS) make functions preserve those themselves, so normal interrupts don't need them. **A context switch does**, so the kernel saves them by hand.
4. **`EXC_RETURN`** (the special value in LR inside a handler):

   | Value | Returns to |
   |---|---|
   | `0xFFFFFFFD` | a task on PSP, no FPU |
   | `0xFFFFFFED` | a task on PSP, with FPU |
   | `0xFFFFFFF9` | thread mode on MSP |
   | `0xFFFFFFF1` | another handler |

   **Bit 4 = 0 means the frame has FPU registers.** Each task keeps its own `EXC_RETURN`.
5. **Lazy FPU stacking** (on by default in `FPCCR`): the CPU only *reserves* room for S0–S15 and fills it only if the handler uses the FPU. You save S16–S31 only when bit 4 says the task used the FPU.
6. **Why PendSV at the lowest priority:** it runs only **after every other interrupt has finished**, so the switch always happens between tasks, never in the middle of an interrupt.
   - Several "switch please" requests become one switch (a pending bit isn't a counter).
   - If PendSV is pending when another handler ends, the CPU goes straight into it (**tail-chaining**) without unstacking.
   - FreeRTOS sets PendSV and SysTick to the lowest priority (`0xFF` in `SHPR3`) and SVC to the highest.
7. **Where the context goes:**
   - **FreeRTOS** pushes it onto the task's own stack, and the task control block stores only the stack pointer.
   - **Trampoline** copies it into a separate structure per task, and switches inside its system-call handler, not PendSV.
   - **Choose FreeRTOS's way** (simpler and faster), and write why in `docs/`.
8. **The switch, in words:**
   1. read PSP;
   2. if bit 4 of LR is 0, push S16–S31;
   3. push R4–R11 and LR;
   4. save the stack pointer in the current task;
   5. **raise `BASEPRI`** and ask the core "who's next?", then lower it;
   6. load the next task's stack pointer;
   7. pop R4–R11 and LR;
   8. if bit 4 is 0, pop S16–S31;
   9. write PSP and return. The hardware pops the rest.
9. **A brand-new task's "fake frame"** (FreeRTOS `pxPortInitialiseStack`): build at the top of its stack exactly what an interrupted task would have:
   - xPSR = `0x01000000` (only the Thumb bit);
   - PC = the task's entry;
   - LR = a "task returned without `TerminateTask`" trap;
   - then `EXC_RETURN` = `0xFFFFFFFD` and R4–R11.

   Then starting a task is the same as restoring it. **OSEK: rebuild it on every activation** (K1).
10. **The first task** (FreeRTOS `prvPortStartFirstTask`): reset MSP to its top, enable interrupts, execute `svc 0`. The SVC handler only does the "load" half of the switch.
11. **`BASEPRI` and OSEK interrupt categories:** both kernels use `BASEPRI`. Trampoline's `armv7m/tpl_interrupts.S` uses it to block ISR2 while still letting ISR1 through. Put category-1 interrupts above the OS level and category-2 below it. `DisableAllInterrupts` uses `PRIMASK` (blocks everything).

**Build:**
- `port/cm4` with exactly the same port concept as the sim;
- SysTick as the tick ISR2 driving the OSEK counter;
- the PendSV switch (a small assembly file);
- SVC first start;
- the fake frame;
- `BASEPRI` levels.
- Then **run the same scenario tests** as Part A, built for ARM and printing PASS/FAIL on USART2, checked by Robot in CI.

**Done when:** the full scenario suite passes in Renode, an FPU stress test (two tasks doing float math and checking results) passes, and each task's stack high-water mark is printed.

**Explain back:**
- What the hardware stacks vs what you stack, and why (AAPCS).
- Why PendSV is at the lowest priority.
- Lazy FPU stacking.
- FreeRTOS vs Trampoline context storage.
- Your sim's "switch pending" flag vs PendSV.

### K9 — Memory protection between tasks (weeks 17–19)

This is the feature that makes your project stand out. Trampoline's STM32F407 port has a memory-protection file (`machines/cortex-m/armv7em/stm32f407/tpl_memory_protection.c`), but it's only a skeleton: the per-task function `tpl_set_process_mp` is empty, and the code that switches between user and kernel protection is commented out (checked against its October 2026 code). Your kernel will do it for real, and finishing Trampoline's version is a possible upstream contribution later.

**What you need to know** (ARMv7-M MPU, PMSAv7):
- **8 regions.** Each has a start address, a size and permissions (read/write/execute, privileged/unprivileged).
- **Size rules:** a power of two, at least 32 bytes, and the start **aligned to the size**. This is why your config forces power-of-two stacks with matching alignment.
- **Privileged vs unprivileged:** tasks run **unprivileged** (bit 0 of `CONTROL`). They can't touch the MPU, interrupt settings or other tasks' memory. Trampoline's port switches tasks to unprivileged with `CONTROL` = 3 (unprivileged + PSP).
- **The system-call gate:** an unprivileged task can't call kernel functions directly any more.
  1. The task executes **`SVC`**.
  2. The handler reads the service number and arguments from the stacked registers.
  3. It **checks every argument**: IDs in range, pointers inside the caller's own memory.
  4. It then calls the core.

  Trampoline routes every service through `SVC` this way (`tpl_sc_handler.S`).
- **On every switch,** reprogram 2–3 regions: the task's stack, its data, and its allowed peripherals. Everything else stays fixed: kernel code and data privileged-only, and code read-only + executable.
- **A bad access** raises **MemManage fault**. AUTOSAR's answer is a **`ProtectionHook`** that decides what to do. Usually: kill only the guilty task, and keep the rest running.

**Build:**
- MPU layout (`docs/`);
- per-task regions;
- unprivileged tasks;
- the SVC gate, with argument checks **fuzzed on the PC**;
- the MemManage handler and `ProtectionHook`;
- a stack overflow caught by the MPU instead of silently corrupting memory.

**Prove (in Renode):**
- a "bad" task writes into another task's memory → only that task is killed, and the others keep running;
- a stack overflow is caught;
- the fuzzed system-call checker never accepts a bad pointer.

**Release `v1.0`:** "OSEK/VDX-style kernel in C++20 with AUTOSAR-OS-style memory protection, verified in emulation".

### K10 (optional) — Timing protection and tracing (week 20)
- **Timing protection:** each task has an execution budget, and exceeding it calls `ProtectionHook` (an AUTOSAR OS idea).
- **Tracing:** the kernel writes small events (switch, activation, ISR enter/exit) into a ring buffer, sent over UART in COBS frames with a CRC. A PC tool converts them into a **Perfetto** trace, so you can see your scheduler on a timeline in the browser. The QML dashboard (M7) reads the same stream later.

---

## Part C — On the real board (when you have it again)

- **C1:** flash the same firmware. Check that the clock really is 168 MHz (time 60 LED blinks against a stopwatch) and that the UART works through a 3.3 V USB-UART adapter.
- **C2 — Real measurements with the DWT cycle counter:**
  - enable it with `DEMCR.TRCENA` (bit 24), then `DWT_CTRL.CYCCNTENA` (bit 0); at 168 MHz one cycle is 5.95 ns;
  - measure the context switch (min, average and max over 10,000, with and without FPU) and the interrupt latency;
  - run the **same demo on FreeRTOS and Trampoline**, then compare speed, flash and RAM.
- **C3:** the demo application: accelerometer task, button ISR2, LEDs as "actuators", with a safety monitor task.
- **CV line after Part C:** add the real numbers ("context switch in N cycles").

Then continue with **M6 (secure boot)**, **M7 (QML dashboard)** and **M8 (AUTOSAR-style slice)** in the [main plan](Flagship-Embedded-OS.md).

---

## Timeline

| Part | Milestones | Time (part-time) | Board? |
|---|---|---|---|
| A | K0–K6 → `v0.5` | about 11 weeks | No |
| B | K7–K9 (+K10) → `v1.0` | about 8–9 weeks | No |
| C | C1–C3 | about 2–3 weeks | Yes |

**Your first step now:** K0. Create the repo, CMake, GoogleTest and CI, and write the port concept (§0.3) and an empty fake port. Then send me the port concept and we'll review it together before you start K1.
