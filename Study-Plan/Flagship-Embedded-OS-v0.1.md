# First Finish Line — Kernel v0.1: Boot and a Real Context Switch

> Part of the [OSEK kernel plan](Flagship-Embedded-OS.md) (milestones M0 + M1) inside [SecureFleet](Flagship-SecureFleet.md). Rewritten 3 Dec 2026.

**The goal:** your STM32F4 Discovery boots **your own C++ startup code**, runs at 168 MHz and prints over UART. Two tasks **preempt each other** through **your own context switch**, measured in CPU cycles. Release it as tag `v0.1`.

**How we work:**
- **No books and no manuals.** Everything you need is in this file, already taken from the real sources: ARM's architecture manual for the Cortex-M, ST's reference manual for the STM32F407, and the **FreeRTOS** and **Trampoline** source code I read for you. Each fact names its source, so you can check it if you ever want to.
- **No code from me.** I explain what to build, how the real kernels do it, and which choice to make. You write the code. When you get stuck, paste your code or the error and I'll guide you.
- **One step at a time.** Tell me "step N done" (or what broke), and we move on.

**Rule:** start nothing else until `v0.1` is tagged.

---

## 1. Your kernel's architecture

### 1.1 Folders and layers

```
osek-cpp/
├── board/          STM32F4 Discovery: clocks, GPIO, UART, LEDs        (knows the chip)
├── port/cm4/       Cortex-M4 only: startup, vector table, SysTick,    (knows the CPU)
│                   context switch (one small assembly file), faults
├── kernel/core/    tasks, ready queue, scheduler, later: resources,   (knows NOTHING about hardware)
│                   events, alarms
├── kernel/api/     the OSEK C API (extern "C") + a typed C++ API
├── config/         which tasks exist, priorities, stack sizes: checked at compile time
├── apps/demo/      your two blinking tasks
├── host/tests/     tests for kernel/core, run on your PC
└── docs/           one short design note per big decision
```

**The one rule:** `kernel/core` never touches a register. When it needs the CPU (for example to "please switch tasks now" or "block interrupts"), it calls the **port**. That's what lets you test the scheduler on your PC. FreeRTOS works the same way: `tasks.c` is portable, and everything CPU-specific is in `portable/GCC/ARM_CM4F/port.c`.

### 1.2 How the pieces talk (the main flow)

```
 SysTick interrupt (every 1 ms)
        │
        ▼
 kernel/core: "time passed" → activates a task (later: alarms do this)
        │
        ▼
 scheduler: is a ready task now higher priority than the running one?
        │ yes
        ▼
 port: "request a switch" = set PendSV pending  (one register write)
        │
        ▼  (after every other interrupt has finished)
 PendSV handler (assembly): save the old task's registers → ask core "who's next?" → load the new task's registers
        │
        ▼
 the new task runs
```

A task calling `ActivateTask` or `TerminateTask` follows the same path: core updates the ready queue, and if the running task must change, the port sets PendSV pending.

### 1.3 The design decisions (FreeRTOS vs Trampoline, and what you'll do)

I read both kernels' Cortex-M4 code. They make different choices, which is exactly what you'll be asked about in interviews.

| Decision | FreeRTOS (`port.c`, ARM_CM4F) | Trampoline (`machines/cortex-m`) | **Your kernel** |
|---|---|---|---|
| **Where a task's registers are saved** | Pushed onto the task's **own stack**; the task control block (TCB) only keeps the saved stack pointer as its first field | Copied into a separate **context struct** per task (R4–R11 and the stack pointer) | **On the task's own stack** (FreeRTOS way). It's faster and simpler: the TCB stores one number |
| **When the switch happens** | Always in **PendSV**, at the lowest interrupt priority | Inside the **SVC handler** (system call) and when an interrupt finishes | **PendSV** (see §2.4 for why) |
| **Floating-point registers** | **Lazy**: saves S16–S31 only if the task really used the FPU (checks bit 4 of `EXC_RETURN`); turns lazy stacking on in `FPCCR` | **Eager**: saves all S0–S31 + FPSCR for any task configured as a "float" task | **Lazy** (FreeRTOS way). It's more to understand, but faster and a great interview topic |
| **How tasks call the kernel** | Direct function calls inside a critical section | Through **SVC** (a system-call instruction), tasks run unprivileged | **Direct calls for now**. SVC arrives in M3 with memory protection. Keep all kernel entry in `kernel/api` so the change is local |
| **Blocking interrupts in the kernel** | `BASEPRI`: blocks only interrupts below a priority threshold; urgent ones still run | Also `BASEPRI`: its kernel level blocks OS interrupts (ISR2) but still lets ISR1 through (`armv7m/tpl_interrupts.S`) | **`BASEPRI`**. It maps exactly onto OSEK: **category-1 ISRs** (never call the OS) sit above the threshold and are never delayed; **category-2 ISRs** (may call the OS) sit below it |
| **Finding the next task** | One list per priority + an optional bitmap with the `CLZ` instruction | Ready list per priority | **One 32-bit bitmap + `CLZ`**. In OSEK BCC1 every task has a unique priority, so one bit per priority is enough: "next task" is one instruction |
| **Starting the first task** | Resets MSP, enables interrupts, then `svc 0`; the SVC handler loads the first task | Sets `CONTROL` to use the task stack (PSP) and unprivileged mode, then jumps | **SVC, like FreeRTOS**: starting a task becomes "restore a context", the same as every later switch |

You'll write each of these decisions as two or three lines in `docs/001-context-switch.md`.

---

## 2. What you need to know (taught here, from the real sources)

### 2.1 From power-on to `main`
*(Sources: ARMv7-M Architecture Reference Manual, the reset and vector table rules; ST RM0090, boot configuration.)*

- With the BOOT0 pin low (the Discovery default), the chip maps **flash (`0x08000000`) at address 0**.
- At reset the CPU reads just **two words**:
  - word 0 = the starting **stack pointer** (MSP);
  - word 1 = the address of the **reset handler**.
- That's the start of the **vector table**: an array of addresses, one for each exception and interrupt (reset, NMI, HardFault, … SVC = 11, PendSV = 14, SysTick = 15, then the chip's interrupts from 16).
- Addresses of code must have **bit 0 set** (Thumb mode). If it's clear, the CPU faults immediately. The linker does this for you if the symbols are functions.
- Nothing else is ready: RAM holds garbage, global variables aren't set, and the clock is the internal **16 MHz** oscillator.
- **Your reset handler must**, in order:
  1. copy initial values of global variables (`.data`) from flash to RAM;
  2. zero the rest (`.bss`);
  3. turn on the FPU (see below) before any float instruction runs;
  4. run C++ static constructors (the `.init_array` list);
  5. call `main`.
- **FPU:** it's off at reset. Enable full access for coprocessors 10 and 11 in `CPACR` (address `0xE000ED88`, bits 20–23). FreeRTOS does exactly this in `vPortEnableVFP`.

### 2.2 The linker script, in plain words
*(Source: GNU ld manual, "Linker Scripts".)*
- **`MEMORY`** says what exists:
  - FLASH: 1 MB at `0x08000000`;
  - RAM: 128 KB at `0x20000000`;
  - CCM: 64 KB at `0x10000000`. CCM is fast but **data only**: no code, and **no DMA**. It's a good place for task stacks.
- **`SECTIONS`** says where each kind of data goes:
  - the vector table first in flash (mark it `KEEP` so it isn't thrown away), then code and constants;
  - `.data` **runs** in RAM but is **stored** in flash. `AT>` gives it a run address and a load address, and you export both so the reset handler knows what to copy;
  - `.bss` in RAM;
  - the stack top at the end of RAM.
- You must be able to explain every line: it's a classic embedded interview question.

### 2.3 Clock to 168 MHz
*(Source: ST RM0090, RCC and flash interface chapters. The same values are in Trampoline's `system_stm32f4xx.c` for this board.)*

1. Turn on the external 8 MHz crystal (**HSE**) and wait until it's ready.
2. Set the power voltage scale to "scale 1" (needed for 168 MHz).
3. **Before** raising the clock, set flash **latency to 5 wait states**. Flash can't keep up with 168 MHz; if you raise the clock first, the CPU reads garbage and crashes.
4. Configure the PLL: divide by **M = 8** (→ 1 MHz), multiply by **N = 336** (→ 336 MHz), divide by **P = 2** (→ **168 MHz**). **Q = 7** gives 48 MHz for USB.
5. Bus dividers: APB1 **/4 → 42 MHz** (its maximum), APB2 **/2 → 84 MHz**.
6. Turn on the PLL, wait until it's ready, then switch the system clock to the PLL and wait until the switch is confirmed.

**Prove it:** blink with SysTick (below) and time 60 blinks against your phone's stopwatch, or later compare with the cycle counter.

### 2.4 UART "hello" and the LEDs
*(Sources: ST DS8626 pin table; UM1472 board manual.)*
- **LEDs:** PD12 green, PD13 orange, PD14 red, PD15 blue. Turn on the GPIOD clock first (in RCC), then set the pins to output.
- **UART:**
  - USART2 TX is **PA2** and RX is **PA3**, both **alternate function 7**. Turn on the GPIOA and USART2 clocks; USART2 is on **APB1 (42 MHz)**.
  - Baud register = bus clock ÷ baud rate (with 16× oversampling, split into a whole part and a ÷16 fraction). For 115200 at 42 MHz you get about 22.79. Work out the register value yourself and check it with me.
  - Connect the adapter's RX to PA2, TX to PA3 and GND to GND, at **3.3 V**. Open it with `picocom -b 115200 /dev/ttyUSB0`.

### 2.5 Exceptions: what the hardware does for you
*(Source: ARMv7-M Architecture Reference Manual, exception entry and return; confirmed by both kernels' code.)*

- **Two stack pointers:**
  - **MSP** is used by the kernel and all interrupts;
  - **PSP** is used by tasks.

  Your tasks run on PSP. Both FreeRTOS and Trampoline do this, so a task's stack never has to hold interrupt nesting.
- **On interrupt entry**, the CPU itself pushes **8 words** onto the current stack: **R0–R3, R12, LR, PC, xPSR**. If the task used the FPU, it reserves space for **S0–S15 + FPSCR** as well, making 26 words.
- **It doesn't save R4–R11 (or S16–S31).** The C calling rules (AAPCS) say any function that uses those registers restores them itself. So normal interrupt handlers don't need to save them. **But a context switch does**, because you're changing which task those registers belong to. That's why both kernels save R4–R11 by hand.
- **`EXC_RETURN`:** inside a handler, LR holds a special value that tells the CPU how to return. The ones you'll see:

  | Value | Returns to | Using | FPU frame |
  |---|---|---|---|
  | `0xFFFFFFFD` | a task | PSP | no |
  | `0xFFFFFFED` | a task | PSP | yes |
  | `0xFFFFFFF9` | thread mode | MSP | no |
  | `0xFFFFFFF1` | another handler | MSP | no |

  **Bit 4 = 0 means "this frame has FPU registers".** Each task must keep its own `EXC_RETURN`, because one task may use the FPU and another not. FreeRTOS saves LR together with R4–R11 for exactly this reason.
- **Lazy FPU stacking** (`FPCCR` bits ASPEN + LSPEN, on by default): on interrupt entry the CPU only *reserves* space for S0–S15 and writes them only if the handler itself uses the FPU. You still have to save **S16–S31** yourself, but only when bit 4 of `EXC_RETURN` says the task used the FPU. FreeRTOS's PendSV does exactly that test before saving and after loading.
- **Stack alignment:** the CPU keeps stack frames **8-byte aligned** on entry. Make every task stack 8-byte aligned. The plan uses power-of-two sizes and alignment anyway, for the MPU later.

### 2.6 Why PendSV, and why the lowest priority
*(Source: the FreeRTOS port sets PendSV and SysTick to the lowest priority, `0xFF` in register `SHPR3`, and SVC to the highest.)*
- **PendSV** is an exception you can make "pending" by writing one bit (in `ICSR`). It runs **after every other interrupt has finished**, because it has the lowest priority.
- If you switched tasks inside SysTick or a UART interrupt, you could switch **in the middle of another interrupt** that was itself interrupted, and corrupt the stacks. Running the switch last means it always happens from task to task, never in the middle of an interrupt.
- Several "please switch" requests in one interrupt burst become **one** switch: a pending bit is a bit, not a counter.
- **Tail-chaining:** if PendSV is pending when another handler ends, the CPU goes straight into PendSV without unstacking and restacking the 8 words in between. It's free speed.

### 2.7 A new task's stack: the "fake frame" trick
*(Source: FreeRTOS `pxPortInitialiseStack`.)*
- A task that has never run has no saved context, so you **build one by hand** at the top of its stack, exactly as if it had been interrupted:
  - **xPSR = `0x01000000`**: only the Thumb bit;
  - **PC** = the task's entry function;
  - **LR** = a "task returned by mistake" function;
  - R12 and R0–R3 = anything;
  - then your own part: **`EXC_RETURN` = `0xFFFFFFFD`** and R4–R11.
- Store the resulting stack pointer in the TCB. Now **starting a task = restoring a context**, and the first PendSV or SVC that loads it "returns" into the task's first line.
- **OSEK difference:** in OSEK, `TerminateTask` sends a task back to *suspended*, and the next `ActivateTask` starts it **from the beginning** with an empty stack. So you **rebuild the fake frame on every activation**, not just once at startup. FreeRTOS tasks never end, so it doesn't need this. It's a good detail to mention in an interview.
- **If a task function simply returns** (forgetting `TerminateTask`), its LR sends it into your "task returned" function. Report the error and terminate the task (AUTOSAR calls this error `E_OS_MISSINGEND`).

### 2.8 The PendSV switch, in words
*(Source: FreeRTOS `xPortPendSVHandler`, with your design choices.)*
1. Read the current task's stack pointer from PSP.
2. If bit 4 of LR (`EXC_RETURN`) is 0, push S16–S31 onto that stack.
3. Push R4–R11 **and LR** onto that stack.
4. Store the new stack pointer in the current TCB.
5. **Raise `BASEPRI`** (block category-2 interrupts) and call your C++ function "pick next task": a bitmap and `CLZ`. Then lower `BASEPRI` again.
6. Load the next task's saved stack pointer from its TCB.
7. Pop R4–R11 and LR; if bit 4 of that LR is 0, pop S16–S31.
8. Write PSP, then return with `bx lr`. The hardware pops the other 8 (or 26) words, and the new task runs.

**Starting the first task** (FreeRTOS `prvPortStartFirstTask` + `vPortSVCHandler`): reset MSP to the top of its stack (it's never coming back to `main`), enable interrupts and execute `svc 0`. The SVC handler does only steps 6–8 for the first task.

### 2.9 Measuring the switch
*(Source: ARMv7-M debug chapter. FreeRTOS's run-time stats use the same counter.)*
- **DWT `CYCCNT`** counts every CPU cycle (5.95 ns at 168 MHz).
- To turn it on, set `TRCENA` (bit 24) in `DEMCR`, then `CYCCNTENA` (bit 0) in `DWT_CTRL`.
- **Measure:** read it just before requesting the switch and as the first thing in the new task. Do it 10,000 times and keep min, average and max, with and without FPU use.
- **Expect** a few dozen to around 100 cycles for the PendSV handler. Whatever you get, explain it.

### 2.10 Fault reports (your best debugging tool this month)
*(Source: ARMv7-M fault status registers.)*
- On HardFault, the hardware has pushed the 8-word frame. Its **stacked PC** is the instruction that crashed.
- Print it, plus:
  - **CFSR** (`0xE000ED28`): which kind of fault;
  - **HFSR** (`0xE000ED2C`);
  - **MMFAR / BFAR** (`0xE000ED34` / `0xE000ED38`): the bad address.
- Use bit 2 of LR to tell whether the frame is on MSP or PSP.
- Look up the printed PC with `arm-none-eabi-addr2line -e your.elf 0x…` to get the exact source line.

---

## 3. The steps

Tell me when you finish each one, or paste what broke.

### Step 1 — Boot (about 1 week)
- [ ] Repo with a licence (MIT or Apache-2.0); CMake with a Cortex-M4F toolchain file (`-mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard`), and `-fno-exceptions -fno-rtti -fno-threadsafe-statics`.
- [ ] Linker script and C++ startup (§2.1, §2.2). For register names, use ST's CMSIS device header `stm32f407xx.h` (Apache-2.0, repo `STMicroelectronics/cmsis_device_f4`) plus ARM's `core_cm4.h`. No HAL.
- [ ] Clock to 168 MHz (§2.3); LED blink; "hello" on USART2 (§2.4).
- [ ] HardFault report (§2.10). Test it by writing to an invalid address on purpose.
- [ ] GitHub Actions: build and print the size.
- **Done when:** a fresh clone builds and flashes, prints `hello @ 168 MHz`, and a deliberate crash prints a fault report pointing at the right line.

### Step 2 — Tick and the ready queue (half a week)
- [ ] SysTick at 1 kHz (reload = 168,000 − 1, using the CPU clock).
- [ ] `kernel/core`: the 32-bit ready bitmap. "Highest ready priority" uses `std::countl_zero`, which compiles to one `CLZ` instruction.
- [ ] Tests on your PC (GoogleTest, with AddressSanitizer + UBSan) in CI.
- **Done when:** CI runs the PC tests and the firmware build.

### Step 3 — Your context switch (about 1 week)
- [ ] `docs/001-context-switch.md`: your choices from §1.3 in a few lines each.
- [ ] TCB (saved stack pointer first, then state and priority) and static stacks.
- [ ] Fake frame (§2.7); PendSV handler (§2.8); first-task start through SVC.
- [ ] Set PendSV and SysTick to the lowest priority, and SVC to the highest.
- [ ] `ActivateTask` and `TerminateTask` with OSEK behaviour:
  - activating an already active task returns `E_OS_LIMIT` (BCC1 allows one activation);
  - terminating sends the task back to suspended.
- [ ] Demo: a low-priority task blinks PD12 forever; every 500 ms SysTick activates a high-priority task that blinks PD13 once and terminates. The low task must pause and resume correctly.
- [ ] FPU test: both tasks do float math and check their own results. Run it for 10 minutes.
- [ ] Stack high-water mark: fill stacks with a pattern at start, then report how deep each task went.
- **Done when:** the LEDs show preemption, the FPU test passes for 10 minutes, and stack use is printed.

### Step 4 — Measure and release (half a week)
- [ ] Switch time with `CYCCNT` (§2.9): min, average and max, with and without FPU use.
- [ ] README: what works, the numbers, how to build and flash, a short GIF or UART log.
- [ ] Tag **`v0.1`**.
- [ ] Explain-back check with me (§4).

---

## 4. Explain it back

When you finish, I'll ask you these and correct your answers:

1. What happens from power-on to `main`? Where does the first stack pointer come from?
2. Walk through your linker script. What's a section's load address vs its run address?
3. Why set flash wait states before raising the clock?
4. Why `volatile` for registers, and why isn't it enough for sharing data between tasks?
5. What does the hardware push on interrupt entry, and why does the kernel push R4–R11 itself?
6. Why PendSV at the lowest priority?
7. What is `EXC_RETURN`, and what does bit 4 mean?
8. What is lazy FPU stacking, and why does each task keep its own `EXC_RETURN`?
9. MSP vs PSP?
10. FreeRTOS vs Trampoline: where do they save context, and why did you choose yours?
11. Why do OSEK tasks need a fresh stack frame on every activation?
12. Your switch takes N cycles: where do those cycles go?

---

## 5. CV line (only after `v0.1` is tagged)

> Writing an OSEK/VDX-style RTOS kernel in C++20 for the STM32F4 (Cortex-M4F): bare-metal startup and linker script, PendSV context switch with lazy FPU stacking, measured at N cycles with the DWT counter; scheduler core unit-tested on the host with sanitizers in CI.

Replace **N** with your real number. Keep "Writing" until M2 (the OSEK core) works.
