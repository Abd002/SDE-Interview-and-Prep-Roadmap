# Flagship Project 2 — An OSEK/VDX-Style RTOS Kernel in Modern C++ on the STM32F4 Discovery

> Part of [SecureFleet](Flagship-SecureFleet.md), the umbrella plan that joins the kernel, raftkv and a Linux gateway into one system, with a learning loop for every repo topic.

**What:** your own small real-time operating system kernel, written in **C++20/23**, that follows the **OSEK/VDX OS** standard (the base of AUTOSAR OS) and runs on your **STM32F4 Discovery** board. It adds what Trampoline's port for this chip doesn't have: **real memory protection between tasks** (unprivileged tasks, per-task MPU regions, a system-call gate). Phase 2 adds a **secure bootloader and secure update** on top, which becomes the rebuilt version of your graduation project. A **QML dashboard** on the PC shows the kernel live: a task timeline, CPU load, stack use, faults and updates.

**Why:**
- **Embedded and automotive jobs** (Valeo, NXP, Siemens, Brightskies, Hitachi Rail): it proves you understand what AUTOSAR OS does underneath, not just how to configure it.
- **Systems jobs** (Canonical's kernel and Ubuntu Core teams): context switches, privilege levels, memory protection, fault handling.
- **Modern C++:** it applies every area of your [CppQuiz study plan](Practice-Bank/Cpp/CppQuiz-Study-Plan.md) to real code (§7), so the C++ you study becomes C++ you've used.
- **It complements raftkv** (Rust, Linux, distributed) instead of repeating it.

**Status:** planned 1 Dec 2026. Nothing is built yet: **never put any of it on a CV until it works** (§10).

**Time:** about 10–12 weeks part-time for Phases 0–5, plus 4–5 weeks for Phase 6 (secure boot) and 2–3 weeks for the dashboard. Alternate with raftkv: finish raftkv's current milestone first, then switch between the two.

---

## 1. What has been checked (1 Dec 2026)

Checked against the real projects and tools, not from memory:

| Claim | Result |
|---|---|
| Trampoline supports your chip | ✅ `machines/cortex-m/armv7em/stm32f407/` exists, with **7 examples for the STM32F4 Discovery** (`blink`, `alarms`, `timer`, `readbutton`, `readbutton_isr`, `readbutton_isr1`, `testDisableEnable`) |
| Trampoline already isolates tasks on this chip | ❌ Its `tpl_memory_protection.c` (209 lines) sets **fixed, full-access** MPU regions (1 MB flash, 128 KB SRAM, a few GPIO/RCC/EXTI blocks). There is **no per-task isolation**: that's the gap this project fills |
| Trampoline has OSEK test material to learn from | ✅ `tests/functional` and an embUnit-based test setup |
| An Ed25519 library small enough for the board | ✅ Monocypher: `crypto_ed25519_check()` in `src/optional/monocypher-ed25519.h`; dual-licensed (CC0 or BSD-2-Clause) |
| The board can run in an emulator in CI | ✅ Renode ships `platforms/boards/stm32f4_discovery-kit.repl` (Cortex-M CPU + NVIC) |
| C++23 host features work on GCC 13 | ✅ `std::expected`, `std::format`, ranges and coroutines compiled and ran with AddressSanitizer + UBSan |
| The modern C++ feature list builds for Cortex-M4F with `-fno-exceptions -fno-rtti` | ✅ No errors or warnings, no hidden library calls, bad configurations rejected at compile time, lock-free atomics (§11) |

---

## 2. The hardware

**Your board:** STM32F4DISCOVERY (STM32F407VG):
- Cortex-M4F at up to 168 MHz with a single-precision FPU;
- 1 MB flash in sectors (4 × 16 KB, 1 × 64 KB, 7 × 128 KB);
- 192 KB RAM (128 KB SRAM + 64 KB CCM, which is data-only);
- an **MPU with 8 regions**, the **DWT cycle counter** (for timing) and a **hardware random number generator**; no AES/hash engine (that's the STM32F415/417);
- on board: ST-LINK debugger, 4 LEDs (PD12–PD15), a user button (PA0), an accelerometer (LIS3DSH or LIS302DL depending on the board revision: check the sticker, MB997B/C/D), an audio DAC.

**Buy (cheap, from any Egyptian electronics shop):**
- a **3.3 V USB-to-UART adapter** (CP2102 or CH340, set to 3.3 V) for the console on USART2 (PA2 TX, PA3 RX). Some ST-LINK revisions offer a virtual COM port, but an adapter always works;
- *(optional, Phase 6)* **two 3.3 V CAN transceiver modules** (SN65HVD230) if you want UDS over real CAN. The chip's bxCAN also has a **loopback mode**, so you can develop CAN code on one board without any transceiver;
- *(optional)* a cheap 8-channel logic analyser to measure interrupt latency on a GPIO pin.

**MPU rules you must design around** (ARMv7-M, PMSAv7):
- region size is a **power of two, at least 32 bytes**, and the base address must be **aligned to the size**;
- regions of 256 bytes or more have 8 sub-regions you can disable;
- 8 regions in total, so the kernel reprograms 2–3 of them on every context switch (task stack, task data, peripheral window).

This is why task stacks in this project are `alignas(N)` with `N` a power of two (the `static_assert` in §11 enforces it).

---

## 3. Architecture

```
osek-cpp/                         (pick your own name)
├── kernel/
│   ├── core/        scheduler, tasks, resources, events, counters/alarms, hooks — no hardware code
│   ├── port/cm4/    startup, vector table, SysTick, PendSV context switch (asm), SVC gate, MPU, faults
│   └── config/      compile-time OS configuration (replaces Trampoline's OIL + goil generator)
├── drivers/         GPIO, UART, timer, accelerometer (SPI), RNG — CRTP templates, zero virtual calls
├── services/        trace ring buffer, console, protection services
├── apps/demo/       the demo "ECU": accelerometer → control task → LED "actuator" + safety monitor
├── boot/            (Phase 6) secure bootloader, image format, UDS server
├── host/
│   ├── tools/       trace decoder, image signer, UDS/flash client (C++23)
│   ├── tests/       GoogleTest unit tests of kernel/core built for the PC, fuzzers
│   └── dashboard/   Qt 6 QML "Kernel Scope"
├── renode/          board script + robot tests for CI
└── docs/            design docs (one per big decision), threat model, measurements
```

**OSEK, AUTOSAR and C++ (say this correctly in interviews):**
- **OSEK/VDX OS** (ISO 17356-3) came first. **AUTOSAR Classic** built its OS on it: AUTOSAR OS = OSEK OS + memory/timing protection, OS-Applications, schedule tables and multicore. An OSEK kernel is the *core* of AUTOSAR OS, not AUTOSAR itself (no RTE, communication or diagnostic stacks).
- **AUTOSAR Classic is C** (C APIs, MISRA C). **AUTOSAR Adaptive is C++** (C++14 `ara::` APIs on a POSIX OS such as QNX or Linux); its "AUTOSAR C++14" coding guidelines were merged into **MISRA C++:2023**.
- So this kernel is **C++ inside** (following MISRA C++:2023-style rules: no heap, exceptions or RTTI) with the **standard OSEK C API outside**: a thin `extern "C"` layer with the real names and types (`StatusType ActivateTask(TaskType)`, `E_OK`, `E_OS_LIMIT`, …), next to a typed C++ API.
- Call it "an OSEK/VDX-style RTOS kernel in C++20 with AUTOSAR-OS-style memory protection". **Never "AUTOSAR-compliant"**: that needs the full specification and certified tooling.

**How Trampoline is used (and not used):** your project runs on **your own kernel**, not on Trampoline. Trampoline is (1) the M0 board check (flash its `blink` example), (2) the reference you read when the OSEK specification is unclear, (3) the list of test scenarios to cover, (4) the baseline in the M5 comparison, and (5) a possible upstream contribution (per-task MPU isolation). It is **GPL-2.0**: read it and learn from it, but write your own code, or your MIT/Apache project would have to become GPL.

**The key design rule:** `kernel/core` has **no hardware code**. It talks to the CPU only through a small `Port` concept (start first task, request a context switch, mask interrupts, program the MPU). That lets the same scheduler code run in **unit tests on the PC with sanitizers**, which is where most bugs get caught.

**OSEK API to implement** (OSEK/VDX OS 2.2.3 names):
- Tasks: `ActivateTask`, `TerminateTask`, `ChainTask`, `Schedule`, `GetTaskID`, `GetTaskState`
- Interrupts: `DisableAllInterrupts`/`EnableAllInterrupts`, `SuspendOSInterrupts`/`ResumeOSInterrupts`; category-1 and category-2 ISRs
- Resources: `GetResource`/`ReleaseResource` with the **OSEK priority-ceiling protocol**, including `RES_SCHEDULER`
- Events (extended tasks): `SetEvent`, `ClearEvent`, `GetEvent`, `WaitEvent`
- Counters and alarms: `SetRelAlarm`, `SetAbsAlarm`, `CancelAlarm`, `GetAlarm`, `GetAlarmBase`; alarm actions: activate task, set event, callback
- OS control and hooks: `StartOS`, `ShutdownOS`, `GetActiveApplicationMode`; `StartupHook`, `ShutdownHook`, `ErrorHook`, `PreTaskHook`, `PostTaskHook`
- Conformance classes: **BCC1 → ECC1** first (one activation per task, unique priorities); BCC2/ECC2 (multiple activations, shared priorities) as a stretch
- Protection (AUTOSAR OS ideas, scaled down): trusted and untrusted tasks, `ProtectionHook`, memory protection, stack monitoring, and optional **timing protection** (an execution budget per task)

---

## 4. Rules that make it impressive

1. **Public repo from the first commit**, MIT or Apache-2.0, small commits, one issue per task, a short design doc for each big decision (context switch, configuration, MPU layout, system calls).
2. **Every claim has proof:** a test, a measurement or a screenshot. The README lists what works and what doesn't.
3. **The scheduler is unit-tested on the PC** with AddressSanitizer and UBSan, and the system-call checker and parsers are **fuzzed**.
4. **CI on every push:** build the firmware with `arm-none-eabi-g++`, run the host tests, run the firmware in **Renode** and check its UART output.
5. **Measure against Trampoline:** the same demo on both, with context-switch time, interrupt latency, flash and RAM use.
6. **No heap, no exceptions, no RTTI on the board.** Everything is static; `-fno-exceptions -fno-rtti -fno-threadsafe-statics`. Explaining why is a great interview answer.

---

## 5. Milestones

Each milestone ends with a commit tag, a README update and the interview questions it prepares you for.

### M0 — Toolchain and "hello" (week 1)
> **Start here:** the [full build guide](Flagship-Embedded-OS-Build-Guide.md) takes you through the whole kernel. Most of it needs **no board**: you build the OSEK core in a PC simulator first, then the ARM port in the Renode emulator, then move to the real board.

- [ ] Install the tools. On your **CachyOS** (Arch): `sudo pacman -S arm-none-eabi-gcc arm-none-eabi-newlib arm-none-eabi-gdb openocd stlink cmake ninja picocom`; Renode from its release page (or the AUR). On Ubuntu: `gcc-arm-none-eabi libnewlib-arm-none-eabi libstdc++-arm-none-eabi-newlib gdb-multiarch openocd stlink-tools cmake ninja-build picocom`.
- [ ] Build and flash Trampoline's `stm32f4discovery/blink` example once, to prove the board, debugger and toolchain work. Read how its port does the context switch (your reference, not your code).
- [ ] Your own repo: CMake toolchain file for Cortex-M4F (`-mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard`), linker script, startup code in C++ (copy `.data`, zero `.bss`), clock to 168 MHz, LED blink, "hello" on USART2.
- [ ] GitHub Actions: build + `arm-none-eabi-size` on every push.
- **Interview prep:** what happens from reset to `main`? What's in a linker script? Why `volatile` for registers?

### M1 — Two tasks and a context switch (weeks 2–3)
- [ ] SysTick tick, PendSV-based context switch in a small assembly file (save R4–R11 and the FPU registers when used; the hardware stacks the rest).
- [ ] Two basic tasks at different priorities blinking two LEDs; `ActivateTask`, `TerminateTask`.
- [ ] Measure the context switch with the DWT cycle counter; log it.
- **Interview prep:** why PendSV at the lowest priority? What's lazy FPU stacking? What's the exception return value (`EXC_RETURN`)?

### M2 — OSEK core: BCC1/ECC1 (weeks 4–6)
- [ ] The compile-time configuration (§7): tasks, priorities, stacks, resources, events, alarms, all checked by `static_assert`/`consteval`.
- [ ] Priority scheduling, preemptive and non-preemptive tasks, `ChainTask`, `Schedule`.
- [ ] Resources with the priority-ceiling protocol; `RES_SCHEDULER`.
- [ ] Extended tasks and events (`WaitEvent` makes a task wait).
- [ ] Counters and alarms (activate task, set event, callback); category-2 ISRs (button interrupt).
- [ ] Hooks and `ErrorHook` with OSEK status codes (`E_OS_LIMIT`, `E_OS_ACCESS`, `E_OS_ID`, …).
- [ ] The standard **OSEK C API** as a thin `extern "C"` layer over the C++ kernel (`TaskType`, `StatusType`, `ActivateTask`, `DeclareTask`-style macros), so plain C applications and Trampoline-style C test sequences run unchanged.
- [ ] Host unit tests for every service. Use Trampoline's `tests/functional` only as a **list of scenarios to cover**, and write each test yourself from the OSEK specification (Trampoline is GPL-2.0: copying its code or tests would make your project GPL).
- **Interview prep:** priority inversion and how the priority ceiling prevents it and deadlock; basic vs extended tasks; why OSEK is static.

### M3 — Memory protection and system calls (weeks 7–9)
- [ ] Untrusted tasks run **unprivileged** (`CONTROL.nPRIV`); the kernel runs privileged.
- [ ] Per-task MPU regions: own stack, own data, read-only code and constants, an allowlisted peripheral window; kernel data is privileged-only.
- [ ] A **system-call gate** through `SVC`: every OSEK call from an unprivileged task goes through it; arguments are checked (IDs in range, pointers inside the caller's own regions).
- [ ] A stack-overflow guard region below each stack.
- [ ] Faults: MemManage/BusFault/UsageFault handlers find the faulting task and address, call `ProtectionHook`, and **terminate just that task** (or restart its group) while the others keep running.
- [ ] A demo button that makes a task write into another task's memory: the dashboard shows the fault and the system keeps running.
- **Interview prep:** privileged vs unprivileged mode; what an MPU can and can't protect; how a system call validates a user pointer (same idea as Linux `copy_from_user`).

### M4 — Timing protection and tracing (weeks 10–11)
- [ ] Execution budget per task (stop or report a task that runs too long), using the DWT counter or a timer.
- [ ] A lock-free single-producer/single-consumer **trace ring buffer** filled from `PreTaskHook`/`PostTaskHook` and ISRs; a trace task streams it over UART in **COBS** frames with a CRC.
- [ ] Per-task CPU load and stack high-water marks.
- **Interview prep:** lock-free SPSC queues and memory order; why COBS framing.

### M5 — Measure, compare, document (week 12)
- [ ] Context-switch cycles, interrupt latency (GPIO + logic analyser or DWT), flash/RAM per feature (`-fstack-usage`, map file).
- [ ] The same demo on Trampoline; a comparison table in the README.
- [ ] Renode CI test that boots the firmware and checks the UART output.
- [ ] A 2-minute demo video.
- **CV-ready after M5** (see §10).

### M6 — Secure boot and secure update: "graduation project v2" (4–5 weeks)
- [ ] Flash layout: bootloader in the 16 KB sectors 0–3; application slots A and B in 128 KB sectors.
- [ ] Image header (magic, version, size, hash, signature). Host signing tool in C++23.
- [ ] Bootloader verifies an **Ed25519** signature (Monocypher) before jumping; A/B slots with **rollback** if the new image doesn't confirm itself; an **anti-rollback** version counter.
- [ ] Chip hardening: write-protect the bootloader sectors (WRP), **read-out protection level 1** only. ⚠️ **Never set level 2:** it's permanent and would lock your only board.
- [ ] UDS server over UART (optional: CAN in loopback, then real CAN with transceivers): `0x10`, `0x11`, `0x22`, `0x34`/`0x36`/`0x37`, and **`0x27` SecurityAccess** with an HMAC-SHA256 challenge-response, attempt counter and lockout.
- [ ] Authenticated command frames (a truncated MAC plus a freshness counter, the AUTOSAR SecOC idea).
- [ ] A short threat model (STRIDE): assets, attackers, threats, and the countermeasure built for each.
- **Honesty:** tag your old graduation-project repo as `v1-graduation-2024` before changing anything, or start a new repo and link back. CV wording: "Graduation project (2024), rebuilt in 2026 with my own OSEK kernel and secure boot."

### M7 — QML dashboard "Kernel Scope" (2–3 weeks, can run in parallel from M4)
See §8.

### M8 — An AUTOSAR-style slice on top of the kernel (6–8 weeks, after M5/M6)
Full AUTOSAR Classic is dozens of modules normally generated by commercial tools (Vector DaVinci, EB tresos) from ARXML; nobody expects one person to build it. Build **one working, end-to-end slice** instead. Download the free Classic Platform specifications from autosar.org and follow each module's **SWS** API names. Keep **C++ inside, C API outside** (`Std_ReturnType`, `Dcm_...`), like the kernel.

1. **AUTOSAR OS features on your kernel**
   - [ ] **OS-Applications** (trusted/untrusted groups of tasks), built on the M3 MPU isolation.
   - [ ] **Schedule tables** (time-triggered activation and events, with expiry points).
   - [ ] Protection services: `ProtectionHook`, `CheckTaskMemoryAccess`, `CallTrustedFunction`; timing protection from M4.
2. **A mini RTE generated by the C++ compiler** (instead of an ARXML tool)
   - [ ] Software components (SWCs) declared in C++ with **sender-receiver** and **client-server** ports, and runnables mapped to OS tasks.
   - [ ] Templates generate type-safe `Rte_Read`/`Rte_Write`/`Rte_Call` at compile time, plus C wrappers with the standard names.
   - [ ] Demo SWCs: accelerometer sensor → control → LED actuator, and a safety monitor.
3. **One vertical slice of basic software: the diagnostic stack**
   - [ ] **MCAL-style drivers** with AUTOSAR names: Dio, Port, Spi, Gpt, Can (continues your university AUTOSAR PORT/GPIO drivers).
   - [ ] **Can → CanIf → PduR → CanTp (ISO-TP) → Dcm**: first in the chip's bxCAN loopback mode, then over two SN65HVD230 transceivers (UART transport as the fallback).
   - [ ] **Dcm** (the M6 UDS services in AUTOSAR form), **Dem** (DTCs, e.g. "accelerometer not responding"), **NvM + Fee** (DTCs stored in flash emulating EEPROM, surviving reset), **Det**, **EcuM** (startup).
   - [ ] Demo: a UDS tester (host tool or the QML dashboard) reads the DTCs over CAN; the request goes through CanTp, PduR, Dcm and Dem, and the answer comes from NvM.
- **Wording:** "AUTOSAR-style", "following the AUTOSAR SWS". **Never "AUTOSAR-compliant"** (that needs conformance testing and certified tools).
- **Interview prep:** the Classic layered architecture (MCAL, ECU abstraction, services, RTE, SWCs); why the RTE is generated; how a UDS request travels through the stack; DTC lifecycle; NvM/Fee wear levelling.

---

## 6. Testing plan

| Level | What | Tools |
|---|---|---|
| Unit (PC) | Scheduler, resources, events, alarms, configuration checks, trace encoder, image format | GoogleTest, GCC + Clang, `-fsanitize=address,undefined` |
| Fuzz (PC) | System-call argument checker, COBS/CRC decoder, UDS request parser, image header parser | libFuzzer (`clang++ -fsanitize=fuzzer,address,undefined`; install `libclang-rt-18-dev` on Ubuntu) |
| Static analysis | Every file | `clang-tidy` (bugprone, cppcoreguidelines, performance), `cppcheck`, `-Wall -Wextra -Wconversion -Wshadow` |
| Emulated board | Boot, tasks, UART output, faults | Renode (`stm32f4_discovery-kit.repl`) in GitHub Actions |
| Real board | Timing, faults, accelerometer, update flow | Your STM32F4 Discovery + logic analyser |

---

## 7. Every C++ topic, applied (your CppQuiz plan, area by area)

The left column is the area from [CppQuiz-Study-Plan.md §1](Practice-Bank/Cpp/CppQuiz-Study-Plan.md#1-the-rules-cppquiz-tests). For each one: where it appears in this project, and a **trap to test** in Compiler Explorer and then guard against in your code.

| # | CppQuiz area | Where you apply it | Trap to test and guard against |
|---|---|---|---|
| 1 | **Initialization** | Task and alarm tables as aggregates with **designated initializers**; kernel tables `constinit` so nothing runs before `main`; zero-initialized `.bss` vs value-initialized objects in the startup code | Narrowing `{}` with `uint8_t` priorities (`-Wnarrowing`); `auto x{1}` vs `auto x = {1}`; the most vexing parse in a host tool's `SerialPort port(Config());` |
| 2 | **Lifetime and special members** | RAII `ResourceGuard` (Get/ReleaseResource) and `InterruptLock` with **copy and move deleted** (rule of 5); host buffers with real move constructors; guaranteed copy elision when building configuration objects | Constructors of global objects run from `__libc_init_array` before `main`: make kernel objects `constexpr`/`constinit` instead; a temporary bound to a reference member dies early (host code) |
| 3 | **Overload resolution** | Kernel API overloads: `SetRelAlarm(AlarmId, Ticks, Ticks)` and a `std::chrono` overload; register write helpers for `uint8_t`/`uint16_t`/`uint32_t` | `uint8_t` promotes to `int` and picks the "wrong" overload; `0` vs `nullptr` in pointer checks; `bool` overloads catching pointers |
| 4 | **Templates** | The whole system as a type `Os<Task<...>, Alarm<...>, Resource<...>>`; **variadic templates + fold expressions** generating tables; **concepts** (`TaskBody`, `Port`, `Device`); a **partial specialization** for register fields; **forwarding references** in the host message builder | Reference collapsing in `T&&`; a function template full specialization vs an overload (which one wins); dependent names needing `typename`/`template` |
| 5 | **Name lookup** | Strong types (`TaskId`, `Priority`, `Ticks`) with **hidden-friend** operators found by **ADL**; namespaces `kernel::core` vs `kernel::port`; `using Base::write;` in derived drivers | A derived driver's `write(span)` **hides** all base `write` overloads until you add the `using` declaration |
| 6 | **Inheritance and virtual functions** | The QML dashboard's C++ backend (QObject models, virtual `data()`/`rowCount()`); a **CRTP vs virtual** comparison for drivers with measured code size and cycles | A virtual call inside a constructor calls the base version; default arguments bind statically; slicing when storing a model by value; a missing virtual destructor |
| 7 | **Expressions** | Register bit manipulation; **unsigned tick-counter wraparound** for alarm expiry (`now - start >= period` stays correct after overflow); the COBS/CRC code | Shifting a promoted `uint8_t` into the sign bit; signed overflow is UB (keep tick math unsigned); order of evaluation in `f(i++, i)` |
| 8 | **Static storage** | Per-task stacks as **`inline` static template members** (one per task type, no ODR clash); static locals avoided on the board (`-fno-threadsafe-statics`); configuration shared across translation units | Static initialization order across files (why everything is `constinit`); thread-safe static locals need `__cxa_guard` code you don't want on the board |
| 9 | **Exceptions** | **Off on the board** (`-fno-exceptions`), with `[[nodiscard]]` status codes and `std::expected` instead; **on in the host tools**, used properly: RAII cleanup during stack unwinding, `noexcept` move constructors so `std::vector` moves instead of copies | A `noexcept` function that throws calls `std::terminate`; throwing from a destructor during unwinding; a function-try-block in a host constructor |
| 10 | **Lambdas** | Alarm callbacks as **capture-less lambdas** converted to function pointers (no heap); **init-captures** and `mutable` in host async code; Qt `connect` with lambdas | Capturing `this` in a Qt `connect` and the object dying first (use the context-object overload); by-value capture happens when the lambda is created |
| 11 | **Pointers, arrays and strings** | `volatile` register pointers; `std::span` instead of pointer + length in drivers and system calls; system-call **pointer validation** | Array-to-pointer decay in a system-call parameter (`sizeof` gives the pointer size); `std::cout << uint8_t{65}` prints `A`, not `65`, in the trace decoder |
| 12 | **UB vs unspecified vs implementation-defined** | Register access via `reinterpret_cast` (implementation-defined, document it); `std::bit_cast` instead of union type punning; alignment of DMA buffers and MPU regions | Strict aliasing; misaligned access; using a value after `std::move`; reading an uninitialized stack variable — caught by UBSan in the PC build of `kernel/core` |

**The modern features listed in your plan, and where each goes:**

| Feature | Where |
|---|---|
| Structured bindings | Unpacking configuration and trace records |
| `if constexpr` | Basic vs extended task code paths; FPU vs no-FPU context save |
| `constexpr` / `consteval` / `constinit` | Configuration validation at compile time; CRC tables built at compile time; kernel tables in `.data` with no startup code |
| `auto` vs `decltype(auto)` | Host accessors that must return references (`decltype(auto)` keeps the `&`) |
| `std::move` (it only casts) | Moving buffers into the host trace pipeline; tests that check the moved-from state |
| Spaceship `<=>` | `Priority` and `Ticks` comparisons with one defaulted line |
| `[[nodiscard]]` | Every OSEK `StatusType` and every `std::expected` |

**C++20/23 beyond the CppQuiz list:**
- concepts;
- `std::span`, `std::bit_cast`, `std::byteswap`, `std::has_single_bit`;
- `std::atomic` with explicit memory orders (trace ring buffer);
- `std::chrono` durations and user-defined literals (`500ms`, `5_prio`);
- `[[likely]]`/`[[unlikely]]`;
- on the host only: ranges, `std::format`, coroutines (an async serial reader), `std::expected` everywhere.

**Skip:** C++20 modules on the board (the ARM toolchain's support is still weak). They're fine to try in the host tools.

**Loop with CppQuiz:** when a CppQuiz question in an area surprises you, add a test in `host/tests/cpp_rules/` that pins the rule (a `static_assert` or a small test), then check whether the kernel code depends on it.

---

## 8. The QML dashboard: "Kernel Scope"

Yes, QML is a good fit: it makes the kernel **visible**, which matters for demos, videos and interviews.

**Stack:** Qt 6 (Qt Quick + QML), `QSerialPort` for the board link, a C++23 backend. Qt Creator or CMake.

**Packages (checked 1 Dec 2026):**
- **CachyOS/Arch** (your machine, current Qt 6): `qt6-declarative qt6-serialport qt6-charts`, plus `qt6-graphs` for the newer charts module.
- **Ubuntu 24.04** ships Qt **6.4**: `qt6-declarative-dev qt6-serialport-dev qt6-charts-dev qml6-module-qtquick qml6-module-qtquick-shapes` all exist, but **Qt Graphs doesn't** (it needs Qt 6.8+). Draw the timeline with Qt Quick `Shape`/`Canvas` or Qt Charts so the dashboard also builds in Ubuntu CI.
- Qt Serial Bus (`libqt6serialbus6`) also exists if you later add CAN through a USB-CAN adapter on Linux (SocketCAN).

**Backend (C++):**
- `SerialLink`: reads the UART on a worker thread, splits COBS frames, checks CRCs, emits typed trace events;
- models exposed to QML: `TaskModel` (`QAbstractListModel`: state, priority, CPU %, stack high-water mark), `TimelineModel` (task switches over time), `FaultModel` (faulting task, address, type);
- commands to the board: activate a task, set an event, inject a fault, start an update (Phase 6).

**Screens (QML):**
1. **Timeline:** a live Gantt chart of which task runs when, with ISRs as thin markers (drawn with Qt Quick `Shape` or `Canvas`, or Qt Graphs).
2. **Tasks:** a table with state, priority, CPU load and a stack-use bar per task.
3. **Protection:** the MPU map per task, and a fault log that lights up when the "attack" button makes a task write into another task's memory.
4. **Sensors:** the accelerometer tilt as a 3D-ish board model or a level indicator, and the LED "actuators".
5. **Update (Phase 6):** firmware upload progress, signature check result, A/B slot status, rollback.

**Why it's worth it:** the C++ topics in §7 rows 6 and 10 (virtual functions, QObject lifetimes, lambdas in `connect`) get real use, and a short video of the timeline reacting to a fault is the best demo you can put in a README or show in an interview.

**Keep it separate from EKSON on your CV:** the EKSON app is **PyQt5**; this dashboard is **Qt 6 QML with a C++ backend**.

---

## 9. What each part teaches for interviews

- **Firmware boot:** reset sequence, vector table, linker scripts, startup code.
- **RTOS internals:** context switch, PendSV/SysTick, scheduling, priority inversion and the priority ceiling, events vs semaphores.
- **AUTOSAR OS:** conformance classes, OS-Applications, protection hooks, timing protection.
- **Security:** privilege levels, MPU, system-call validation, secure boot chain, signatures vs hashes vs MACs, anti-rollback, UDS SecurityAccess, threat modelling.
- **Modern C++:** compile-time configuration, zero-cost abstractions, embedded C++ rules (no heap, exceptions or RTTI) and why.
- **Testing:** host unit tests for embedded code, fuzzing, emulation in CI.

---

## 10. CV rules

- List only what works, with the numbers you measured.
- **After M5:**
  > Wrote an OSEK/VDX-style RTOS kernel in C++20 for the STM32F4 (Cortex-M4F): BCC1/ECC1 scheduling, priority-ceiling resources, events and alarms, configured and validated at compile time. Unprivileged tasks isolated by per-task MPU regions behind an SVC system-call gate; faults terminate only the offending task. Context switch in X cycles; host unit tests with sanitizers, fuzzing and Renode CI.
- **After M6:** add "secure bootloader: Ed25519-signed images, A/B slots with rollback and anti-rollback, UDS SecurityAccess".
- **After M7:** add "Qt 6 QML dashboard showing the live task timeline and protection faults".
- **After M8:** add "AUTOSAR-style stack on the kernel: a compile-time-generated RTE in C++20 and a diagnostic slice (CanTp → PduR → Dcm, Dem, NvM) answering UDS requests over CAN".
- Never call it your graduation project: it's a new project that rebuilds that idea (M6 honesty note).

---

## 11. Toolchain check (1 Dec 2026)

The test program [Flagship-Embedded-OS-feature-check.cpp](Flagship-Embedded-OS-feature-check.cpp) uses every modern C++ feature from §7 that runs on the board: concepts, `consteval` configuration checks, `constinit`, variadic templates and fold expressions, CRTP drivers, RAII guards with deleted copies, `std::atomic`, `std::expected`, `std::span`, `std::optional`, `std::variant`, `std::bit_cast`, `std::byteswap`, `std::chrono` literals, user-defined literals, `<=>`, designated initializers, `alignas` power-of-two stacks as `inline static` template members.

**Built with** `arm-none-eabi-g++` 13.2.1 (Ubuntu 24.04 package), `-std=c++23 -mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard -Os -fno-exceptions -fno-rtti -fno-threadsafe-statics -Wall -Wextra`:

| Check | Result |
|---|---|
| Compiles for Cortex-M4F | ✅ no errors, **no warnings** |
| Size | 134 bytes of code, 24 of data, 4 of BSS |
| Hidden library calls (`arm-none-eabi-nm -u`) | ✅ **none**: no exception, RTTI, atomics or `__cxa_guard` support needed |
| Bad configuration rejected at compile time | ✅ two tasks with the same priority → `static assertion failed: two tasks share a priority`; a 1000-byte stack → `MPU regions must be a power of two` |
| `std::atomic` exchange | ✅ lock-free: compiles to `LDREX`/`STREX` with `DMB` barriers |
| PC side (GCC 13.2, C++23) | ✅ `std::expected`, `std::format`, ranges and coroutines compile and run under AddressSanitizer + UBSan |

**Not checked here (do these on your machine in M0):**
- **Linking a full image.** The ARM `libstdc++` package is 463 MB and couldn't be downloaded in this environment. Install the full toolchain on CachyOS (§5 M0) and link the blink program.
- **MPU fault emulation.** Run one unprivileged write into a protected region in Renode, or in QEMU's `netduinoplus2` machine (STM32F405, the same Cortex-M4 MPU), to confirm the emulator raises a MemManage fault before relying on it in CI.
- **libFuzzer.** On Ubuntu it needs `libclang-rt-18-dev` (the compiler-rt runtime); on CachyOS it comes with `clang`.
