# First Finish Line — Kernel v0.1: Boot and a Real Context Switch

> Part of the [OSEK kernel plan](Flagship-Embedded-OS.md) (milestones M0 + M1) inside [SecureFleet](Flagship-SecureFleet.md). Planned 3 Dec 2026.

**The one thing to start and finish:** your STM32F4 Discovery boots **your own C++ startup code**, runs at 168 MHz, prints over UART, and **two tasks preempt each other** through **your own PendSV context switch**, with the switch time **measured in CPU cycles**. Release it as tag `v0.1` with a README that shows the numbers.

**Why this first:**
- It's the base of everything else (the kernel, secure boot, SecureFleet). Nothing later works without it.
- It's small enough to finish in **about 3 weeks** at 1.5–2 hours a day, and it's still real engineering: it's exactly what FreeRTOS, Zephyr and Trampoline do on this chip.
- You already know the board (your USB HID controller and graduation bootloader were on STM32F4), so the new learning is the part that matters: exceptions, stacks and the context switch.
- raftkv's storage layer already exists, so the kernel is the part with nothing built yet.

**Rule for this milestone:** nothing else gets started until `v0.1` is tagged. Write ideas for later in `docs/later.md` and keep going.

---

## 1. What to read, and when

Read **just before** the step that needs it, not everything up front. Everything below is a primary source (the official manual or specification) or a standard textbook. Search for any document by its ID, such as "ARM DDI 0403", and download it from the vendor's site.

### Before step 1: boot (about 4–5 hours)

| Read | Which part | Why |
|---|---|---|
| **ARMv7-M Architecture Reference Manual** (ARM DDI 0403E) | B1.4 "Registers" (MSP/PSP, CONTROL); B1.5 "ARMv7-M exception model": reset behaviour and the vector table | The CPU's own rules for what happens at reset. This is the source every RTOS port is written from |
| **Cortex-M4 Devices Generic User Guide** (ARM DUI 0553) | Ch. 2 "The Cortex-M4 Processor" (programmer's model, memory model, exception model) | A shorter, easier version of the same rules, specific to your core |
| **STM32F405/407 Reference Manual** (ST RM0090) | "Memory and bus architecture" (memory map); "Embedded Flash memory interface" (wait states: 168 MHz needs 5 at 3.3 V); "Reset and clock control (RCC)" (HSE 8 MHz → PLL → 168 MHz); "GPIO"; "USART" | Every register you touch in step 1 is described here. Don't use HAL for this milestone |
| **STM32F407 datasheet** (ST DS8626) | "Alternate function mapping" table | Shows that USART2 is AF7 on PA2/PA3 |
| **STM32F4DISCOVERY user manual** (ST UM1472) | LEDs, user button and the schematic | The board: LEDs on PD12–PD15, the 8 MHz crystal, ST-LINK |
| **GNU ld manual** ("Linker Scripts" chapter, sourceware.org) | `MEMORY`, `SECTIONS`, the location counter, `AT>` (load vs run address), `KEEP` | You write the linker script yourself and must explain every line |
| **Joseph Yiu, *The Definitive Guide to ARM Cortex-M3 and Cortex-M4 Processors*, 3rd ed.** | Ch. 4 "Architecture"; Ch. 6 "Memory system" | The best book on this core. If you buy one book for the whole kernel, buy this |

### Before step 3: the context switch (about 5–6 hours)

| Read | Which part | Why |
|---|---|---|
| **ARMv7-M Architecture Reference Manual** (DDI 0403E) | B1.5: exception entry (which registers the hardware stacks), stack alignment, **exception return and `EXC_RETURN`**, priorities and **tail-chaining**; B3.3 "SysTick" | The exact behaviour your assembly depends on |
| **Yiu, 3rd ed.** | Ch. 7–8 "Exceptions and interrupts"; **Ch. 10 "OS support features"** (SVC, PendSV, the two stack pointers, a worked context-switch example); Ch. 13 "Floating point" (lazy stacking) | Ch. 10 is the closest thing to a tutorial for exactly this milestone |
| **ARM Application Note AN298, "Cortex-M4(F) Lazy Stacking and Context Switching"** | All of it (short) | How the FPU registers are saved lazily, and what your switch must do about S16–S31. Most first kernels get this wrong |
| **Procedure Call Standard for the Arm Architecture (AAPCS32, IHI 0042)**, github.com/ARM-software/abi-aa | "Core registers" and "VFP register usage" | Why your code saves **R4–R11** (and S16–S31) by hand: they're callee-saved, and the hardware only stacks the caller-saved ones |
| **OSTEP** (*Operating Systems: Three Easy Pieces*, free at ostep.org) | Ch. 6 "Limited Direct Execution"; Ch. 7 "Scheduling: Introduction" | The general OS idea of a context switch, so you can explain it the same way for Linux and for your kernel |
| **OSEK/VDX OS Specification 2.2.3** (also standardised as ISO 17356-3) | Ch. 4 "Task management": task states (running, ready, waiting, suspended), full vs non-preemptive scheduling, priorities | You implement `ActivateTask`/`TerminateTask` in this milestone, so read their real definitions now |
| Your repo: [Scheduling](../Operating%20Systems/Scheduling.md), [Processes](../Operating%20Systems/Processes.md), [Threads](../Operating%20Systems/Threads.md), [Memory Layout](../Programming%20Languages%20and%20Concepts/Memory-Layout.md) | All | Refresh the general theory you already wrote |

**Reference code to read (don't copy):** Trampoline's Cortex-M port, and FreeRTOS's `portable/GCC/ARM_CM4F/port.c` (MIT). Read them **after** you've written your own first version, then compare. Trampoline is GPL-2.0, so read only; FreeRTOS is MIT, but write your own anyway, since that's the point.

**Optional video:** Miro Samek's free course "Modern Embedded Systems Programming" (YouTube), the lessons where he builds a small RTOS (MiROS) on a Cortex-M. Watch it after your own design doc, not before.

### Save for later (M2, priority scheduling and resources)
- Liu and Layland, "Scheduling Algorithms for Multiprogramming in a Hard-Real-Time Environment", *Journal of the ACM*, 1973: fixed-priority scheduling and the rate-monotonic bound.
- Sha, Rajkumar and Lehoczky, "Priority Inheritance Protocols: An Approach to Real-Time Synchronization", *IEEE Transactions on Computers*, 1990: priority inversion and the priority ceiling.
- Baker, "Stack-Based Scheduling of Realtime Processes", *Real-Time Systems*, 1991: the stack resource policy, closest to OSEK's immediate ceiling.
- OSEK/VDX OS 2.2.3, chapters on events, resources and alarms.

---

## 2. The steps

Each step has a **done when** that you can show. Commit after every one.

### Step 1 — Boot without any vendor code (week 1)
- [ ] Repo, licence (MIT or Apache-2.0), CMake toolchain file for Cortex-M4F (`-mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard`), `-fno-exceptions -fno-rtti -fno-threadsafe-statics`.
- [ ] Your own **linker script** (flash at `0x08000000`, SRAM at `0x20000000`, CCM at `0x10000000`) and **startup code in C++**:
  1. a vector table;
  2. the reset handler copies `.data` and zeroes `.bss`;
  3. it enables the FPU (`CPACR`) **before** any float code;
  4. it runs static constructors (`.init_array`);
  5. it calls `main`.
- [ ] Register definitions: use ST's CMSIS device header (`stm32f407xx.h`, Apache-2.0, from `cmsis_device_f4`) or write your own. No HAL.
- [ ] Clock: HSE 8 MHz → PLL → **168 MHz**, flash wait states set first.
- [ ] Blink PD12; "hello" on USART2 at 115200 through your 3.3 V USB-UART adapter.
- [ ] A **HardFault handler** that prints the stacked PC, LR and the fault status registers (CFSR, HFSR, MMFAR, BFAR) over UART. You'll use it all month.
- [ ] GitHub Actions: build and `arm-none-eabi-size` on every push.
- **Done when:** a fresh clone builds with one command, flashes with OpenOCD, prints `hello @ 168 MHz`, and a deliberate bad pointer prints a readable fault report.

### Step 2 — Time and a tested ready queue (week 2, first half)
- [ ] SysTick at 1 kHz.
- [ ] Prove the clock with a measurement: toggle a pin every second and time it, or compare SysTick ticks with the DWT cycle counter.
- [ ] `kernel/core`: a **priority ready queue as a 32-bit bitmap** (highest ready priority with `std::countl_zero`, which compiles to `CLZ`). No hardware code in it.
- [ ] Host tests (GoogleTest, AddressSanitizer + UBSan) for the ready queue, run in CI.
- **Done when:** CI runs host tests and the firmware build; the README states the measured tick accuracy.

### Step 3 — Two tasks and your context switch (week 2 second half – week 3)
- [ ] Write `docs/001-context-switch.md` **before the code**, one page:
  - what the hardware stacks on exception entry and what you stack yourself;
  - why PendSV runs at the lowest priority;
  - how the first task starts;
  - how the FPU context is handled (`EXC_RETURN` bit 4).
- [ ] Task control blocks and static, 8-byte-aligned stacks (power-of-two size and alignment, ready for the MPU in M3).
- [ ] The first-task start (switch to PSP, `SVC` or direct), then a **PendSV handler** in a small assembly file: save R4–R11 (and S16–S31 when the task used the FPU), store the stack pointer, pick the next task, restore, return.
- [ ] `ActivateTask`, `TerminateTask`, full preemption, following the OSEK definitions. Two tasks at different priorities blink PD12 and PD13; a SysTick-driven activation preempts the low-priority task.
- [ ] A test that would catch a broken FPU switch: both tasks do float math and check their results never get mixed up.
- [ ] Stack painting: fill stacks with a pattern at start and report the high-water mark of each task.
- **Done when:** the LEDs show preemption, the float test runs for 10 minutes without an error, and the UART prints each task's stack use.

### Step 4 — Measure, write up, release (end of week 3)
- [ ] Measure the context switch with the **DWT cycle counter** (`CYCCNT`): min, average and max over 10,000 switches, with and without FPU context. Print it, and record it in the README with how you measured it.
- [ ] README: what works, what doesn't yet, the numbers, how to build and flash, a short GIF of the LEDs or a UART log.
- [ ] Tag **`v0.1`** and write a GitHub release note.
- [ ] Answer every question in §3 out loud; log any you couldn't answer in [Knowledge-Check](../Career-Roadmap/Knowledge-Check.md).
- **Done when:** the tag exists and you can do the whiteboard explanation below without notes.

---

## 3. Explain it back (the test of understanding)

Answer each in 1–2 minutes, out loud, without notes:

1. What happens from power-on to the first line of `main`? Where does the first stack pointer come from?
2. Explain every line of your linker script. What's the difference between a section's load address and run address?
3. Why must the flash wait states be set **before** raising the clock?
4. Why is `volatile` needed for registers, and why isn't it a synchronisation tool?
5. What does the hardware push on exception entry, and why does your kernel push R4–R11 itself? (AAPCS)
6. Why does the context switch run in PendSV at the lowest priority, not in SysTick?
7. What is `EXC_RETURN`, and what do its bits tell you?
8. What is lazy FPU stacking, and what breaks if you ignore it?
9. MSP vs PSP: who uses which, and why have two?
10. How did you measure the context switch, and what made the max differ from the average?
11. What does "preemptive" mean in OSEK, and what are the four task states?
12. Compare your context switch with Linux's: what's the same, and what does Linux add (address spaces, TLB, kernel stacks)?

**Whiteboard test:** draw both tasks' stacks before and after a switch, register by register.

---

## 4. CV line once `v0.1` is tagged (only then)

> Writing an OSEK/VDX-style RTOS kernel in C++20 for the STM32F4 (Cortex-M4F): bare-metal startup and linker script, PendSV context switch with lazy FPU stacking, measured at N cycles with the DWT counter; scheduler core unit-tested on the host with sanitizers in CI.

Replace **N** with your real number. Keep the word "Writing" until M2 (the OSEK core) works.

---

## 5. After v0.1

The next finish line is **M2, the OSEK core** (events, resources with the priority ceiling, alarms, the C API), tagged `v0.2`. Read the "Save for later" papers in §1 first.
