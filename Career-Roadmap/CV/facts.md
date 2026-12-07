# Career facts: the single source of truth

Every CV, LinkedIn text and interview answer must match this file. It was built from an interview on 11 Oct 2026 and checked against public sources (GitHub, the Google Summer of Code report).

**If something changes, update this file first, then the CVs and LinkedIn.**

## Identity
| Item | Fact |
|---|---|
| Name (use everywhere) | **Abdelrahman Khalifa** |
| Email | abdelrahman.khalifa.gad@gmail.com |
| Phone | +20 114 250 5042 (kept on the CVs) |
| Location | Cairo, Egypt |
| Links | linkedin.com/in/abd002 · github.com/Abd002 · codeforces.com/profile/_Khalifa |
| Military service | **Completed** (Egypt). During service he kept working at EKSON part-time/remote. |
| English | Full professional proficiency, as he set it on LinkedIn (IELTS not taken yet) |
| Languages, self-rated | **Rust, modern C++, C: strong** · Python: good |
| Linux distribution he uses | **CachyOS** (Arch-based); said on the Canonical form, 31 Oct 2026 |
| Development environment | **Neovim, tmux and fish**, all set up automatically from his own dotfiles repository, plus **VS Code** (Canonical written interview, 22 Nov 2026) |
| Networking during military service | Worked with network infrastructure (switches, routers, Cisco equipment) and attended Cisco labs on network security. He rates his networking knowledge **intermediate**; no large-scale production networking |
| English on job forms | LinkedIn says full professional proficiency; on Workday forms (Nov 2026) he chose **Advanced (4/5)**. Arabic: native |

## Experience

### EKSON: Embedded Software Engineer · Aug 2025 – Present
Part-time/remote during military service; still part-time now.

- **Team:** EKSON has other software engineers; he is the only one on the **simulator** product, where he owns the firmware, desktop app, web app and CI. **Never write or say "sole/only software engineer"** (his decision, 13 Oct 2026).
- **Product:** pneumatic motion simulators, 3-DoF and 6-DoF, for training and gaming.
- **Firmware** (he wrote all of it):
  - ESP32-S3, first on **ESP-IDF/FreeRTOS**, then **migrated to Zephyr RTOS**.
  - Why Zephyr:
    - a real production-grade RTOS;
    - more deterministic timing for motion control;
    - devicetree and portable drivers;
    - maintainability (west, structure);
    - easier to move to other boards later.
  - Drives pneumatic **valves/pressure** to move the actuators.
  - **Closed-loop PID** control with IMU feedback.
  - Reads sensors: **MPU6050 IMU over I2C**, with calibration and a **Mahony filter** for orientation.
  - **Safety stop:** e-stop, limits, watchdog.
  - Talks to the PC over **UART** (serial protocol).
  - Not known: the PID loop rate. **Never quote a number.**
- **Desktop control app: PyQt5 (Python).** It is **not** C++/Qt and **never** had a C++/QML version.
  - Sends commands and receives telemetry over UART.
  - **About 40% lower CPU usage/latency**, measured, after making serial I/O and processing **asynchronous with Python's `asyncio`** plus background threads, off the UI thread. **What asyncio did:** it waits for incoming messages from the **ESP32 (serial/UART)** and from the **server (REST)** at the same time, so the app never blocks while waiting for either one. **He says asyncio is what gave the performance gain**, so always name it first.
- **Remote operation:**
  - The path is web app → **Node.js/Express** server with **MongoDB** → the desktop app **polls the REST API** → UART → microcontroller.
  - Used for remote control and session/telemetry data.
- **FOTA (firmware update):**
  - The new firmware is uploaded in the web app.
  - The desktop app downloads it via the REST API.
  - It then flashes the ESP32-S3 with **esptool.py**.
- **CI:** GitHub Actions for build and test during development.
- **Custom USB input controller (side project at EKSON):** built the company's custom input controller on an **STM32F4** as a **USB HID** device, so any computer recognises it without a driver.
- **How he tests firmware:** on the real hardware, and with **Proteus Design Suite** for circuit simulation.
- **Why MongoDB:** commands and session records change shape as the simulators gain features, so a document store let him add fields without migrations; it also fits Node.js.
- **Unity proof of concept:** a game scene that sent motion data to the simulator, to prove in-house simulator sessions could be built. Low priority; LinkedIn only.
- **His own view:** the desktop and web code was built without a senior to guide it, so he doesn't consider it his best code. Present it as **ownership and end-to-end delivery**, not as a code-quality showcase.

### Google Summer of Code 2026: The Linux Foundation / OpenPrinting · May 2026 – Oct 2026
- **Title (the program's rules, Oct 2026):** always **"Google Summer of Code 2026 Contributor"**, followed by **The Linux Foundation (OpenPrinting)**. **Never "GSoC"**, and never call it a job or internship at Google or The Linux Foundation: he was a program contributor, not an employee. On the CVs the job line is `Google Summer of Code Contributor | The Linux Foundation (OpenPrinting) | May 2026 – Oct 2026` (the year sits in the dates, because parsers read a year in the title as a date), and each Summary has the full "Google Summer of Code 2026 contributor with The Linux Foundation (OpenPrinting)". LinkedIn: title "Google Summer of Code 2026 Contributor", employment type empty. Rules: [LinkedIn.md §2.1](LinkedIn.md#21-google-summer-of-code-rules). In interviews, say "I was a Google Summer of Code 2026 contributor with The Linux Foundation's OpenPrinting project".
- **Outcome:** passed the final evaluation. Google confirmed on 18 Nov 2026 that he successfully completed GSoC 2026 and made him a **GSoC Preferred Candidate** for Google jobs (his name was shared with Google's hiring team). He is **still maintaining** cosmic-printers.
- **Main mission: the Printers page in COSMIC Settings** (System76's desktop), in **Rust**. Always say this first.
  - The page shows printers grouped by physical printer, their state and supply levels, and the print queue (pause, resume, cancel, move jobs). It also sets the default printer and options, prints a test page, and updates live.
  - **Add Printer flow:** legacy printers are set up through Printer Applications (PAPPL) instead of PPD drivers, which is the CUPS 3 way.
  - A **standalone printers app** shares the same UI.
  - PR: **pop-os/cosmic-settings #2182** "feat(printers): add printer setup tool to COSMIC Settings". Open, ready for review since 26 Sep 2026.
- **Mentors:** Till Kamppeter, Mintu Gogoi, Michael Murphy, Titiksha Bansal.
- **How it started:** he was already interested in OpenPrinting, found the open issue asking for printer settings in COSMIC Settings (**pop-os/cosmic-settings #1800**), discussed it with the OpenPrinting mentors, then decided to solve it.
- **Idiomatic Rust (his "recent skill" story):** he already wrote Rust (Boa, Clippy merged Dec 2025), but early in Google Summer of Code small changes or new tests meant editing many files. He then read ***Rust for Rustaceans*** and applied it: easier testing and debugging, cleaner architecture, new features without fighting the code.
- **5 crates:**
  - `printers-core`: types, grouping queues into physical printers;
  - `printers-client`: async varlink client;
  - `printers-server`: CUPS, IPP, DNS-SD and Printer Application backend;
  - `printers-ui`: iced/libcosmic;
  - `printers-app`: the standalone app.
- **Backend as a separate process:** runs inside **cosmic-settings-daemon** over **varlink** IPC, so a crash in the C/FFI code can't take down the Settings app. The standalone app falls back to running the server in-process.
- **11 PRs merged in OpenPrinting** (checked on GitHub, 2 Nov 2026; the old "7" counted only #18–#22 + libcups):
  - **During GSoC (8):** cups-rs **#18–#22** (port to libcups3, CUPS 2 + 3 builds, IPP management and Printer Application support, IP/port connections, DNS-SD FFI bindings, lpoptions), cups-rs **#23** (CI: full matrix across architectures and CUPS versions; merged 31 Oct 2026), libcups **#164, #165** (DNS-SD/Avahi crash fixes and a leaked client).
  - **Before GSoC (3):** cups-rs **#8** (re-export job helpers and FORMAT_* constants, merged 29 Jan 2026), **#9** (fix IPP request op handling; Destination attribute fetch API, merged 2 May 2026), **#16** (cargo fmt across the repo, merged 2 Sep 2026).
  - **Closed, not merged:** cups-rs #11 (lp/lpstat), #12, #13, #17.
  - CV wording: "11 PRs merged upstream in cups-rs and libcups". Link: github.com/OpenPrinting/cups-rs/pulls?q=is:pr+author:Abd002+is:merged
- **In review (not merged):** cosmic-settings #2182 and cosmic-settings-daemon #188.
- **Design (from his GSoC proposal):**
  - IPP-first.
  - The UI sits behind a backend trait, so it isn't tied to one libcups generation (CUPS 2 → 3 transition).
  - A normalisation and grouping stage de-duplicates the same printer seen through several destinations or discovery paths.
  - Main view: IPP destinations grouped by device or Printer Application, with a button that opens the device's web admin page.
  - Add Printer suggests a Printer Application for legacy devices, with a manual fallback.
  - He studied OpenPrinting's GNOME printer-setup work for the CUPS transition, and GNOME/KDE code (built on CUPS 2).
  - The proposal mentions "Winter of Code 2026" (lp/lpstat in cups-rs). That label and those PRs stay off CVs and the written interview (see "Removed" below).
- **Testing:** real HP printers (PageWide Color MFP P77940, PageWide Color MFP 780, LaserJet M402dn, LaserJet 700 M712, all driverless; DesignJet 800 through a Printer Application) and six Printer Applications on the same network (Ghostscript, Gutenprint, HPLIP, hp-printer-app, LPrint, PostScript). CI runs `ippeveprinter` on several architectures.
- **Performance (not benchmarked; designed to stay responsive, checked in the code 22 Nov 2026):** blocking libcups calls run in `tokio::task::spawn_blocking`; DNS-SD discovery runs on its own thread; the UI updates from events the server pushes, not polling. `printers-ui` keeps libcups3 optional, so COSMIC Settings never links libcups.
- **Hardest part:** writing the **DNS-SD FFI module** in cups-rs from scratch (C callbacks from libcups's own Avahi thread, pointers, lifetimes, converting C data to Rust). One shared DNS-SD context, because each context is an Avahi client with its own thread. Porting cups-rs to build for both CUPS 2 and 3 was the easier part.
- **CUPS 3 status he builds on (check before quoting):** libcups3 is stable (3.0.1); cups-local and cups-sharing aren't released; CUPS 2.5 was still in beta in Nov 2026. cosmic-printers uses libcups3 and talks to cupsd 2.5 through its local socket.
- **Biggest lesson ("what I'd do differently"):** early on he followed CUPS-2-era advice from experienced community members who didn't design CUPS 3. He asked on the CUPS mailing list how to add an undiscovered IPP printer in CUPS 3.x; the author of CUPS answered, and he deleted a large part of his code for a simpler design. Lesson: go to the primary source early. Don't name the people involved.
- **Before designing:** read GNOME's printers panel (C) and KDE's print manager (C++), both built on CUPS 2.
- **cups-rs CI (#23, his):** 4 architectures (amd64 and arm64 native, armhf and riscv64 under QEMU) × 3 CUPS releases (distro 2.4, 2.5 and libcups3 from source) = 12 combinations; each failure is labelled upstream breakage or cups-rs regression, and the from-source legs don't block.

### Orange Digital Center (ODC): Embedded Linux Systems Intern · Dec 2024 – Jan 2025
- Built Linux images with **Yocto and Buildroot**.
- **Wrote a kernel module / device driver.**
- Worked with device trees, root file systems and flashing hardware.
- **Scored 100% in the final internship evaluation** (from his LinkedIn, 12 Oct 2026).

## Open source (all merged unless noted)
| What | When | Status | Link |
|---|---|---|---|
| **Zephyr RTOS:** `IP_MULTICAST_LOOP` socket option for IPv4 in `net_context` (6 networking modules, 150+ lines). His **first open-source contribution**, a "good first issue". | **Mar 2025** | Merged, commit b117036; issue #86977, PR #87167 | github.com/zephyrproject-rtos/zephyr/issues/86977 |
| **Boa** (JavaScript engine in Rust): `JsStr::code_points()` fast path for Latin1 strings, with tests | Dec 2025 | **Merged** | boa-dev/boa #4553 |
| **Rust Clippy:** made the `ref_as_ptr` lint fire for non-temporary references in `let`/`const`, where it had been skipped entirely, so real cases were missed (it fixed missed warnings, i.e. false negatives, not false positives; corrected 7 Dec 2026 from the code) | Dec 2025 | **Merged** | rust-lang/rust-clippy #16214 |
| **cups-rs** (OpenPrinting) | 2026 | 9 merged: #8, #9, #16, #18–#23 | Google Summer of Code (and just before it) |
| **libcups** (OpenPrinting, C) | 2026 | #164, #165 merged | Google Summer of Code |
| **COSMIC** settings + daemon | 2026 | **In review** | #2182, #188 |
| **Turso** (Rust database, MVCC) | Dec 2025 | **Closed, not merged** | tursodatabase/turso #4202 "mvcc: bitpack RowVersion begin/end fields" (285+/185− in `core/mvcc`). **Never list it as a contribution.** You can mention it in a Turso/Supabase interview as "a PR I proposed". **His lesson** (told to Canonical): a TODO comment isn't proof a change is needed; understand the code deeply and prove the change before proposing it. |
| **TaskScheduler** (Arduino library) | Aug 2025 | **Closed, not merged** | arkhipenko/TaskScheduler #204 (C++20 volatile compound assignments). Don't list. |

**Where these go in a CV:** cups-rs, libcups and COSMIC were Google Summer of Code work, so they appear only inside the GSoC entry under Experience, never again under Open Source (decided 31 Oct 2026). The Open Source section lists only Zephyr, Boa and Rust Clippy.

**Removed from all documents:**
- the "Winter of Code 2026" label;
- the lp/lpstat PRs (not merged);
- the "kernel synchronization fix" wording.

**Zephyr "Technical Contributor":** a real certification/badge. Keep it on LinkedIn.

## raftkv (flagship, in progress)
- **Repo:** [github.com/Abd002/raftkv](https://github.com/Abd002/raftkv), public, started 24 Nov 2026, MIT OR Apache-2.0. Goal: a Raft-replicated KV store in Rust (plan: `Study-Plan/Flagship-Project.md`).
- **Done (checked 25 Nov 2026, 11 commits, tests pass, Clippy clean):**
  - `kv-wal` crate: records framed as `[crc32][len][payload]` (little-endian), 64 MiB record cap, `sync_data()` before a write counts as durable, torn-tail truncation on open, directory fsync when the file is created, and a **poisoned** state after a failed write or fsync.
  - `kv-storage` crate: `Storage` trait (get/put/delete/scan), an in-memory engine and a durable engine (WAL + replay), command encoding, and one **conformance test suite** shared by both engines.
  - CI: `cargo fmt`, Clippy with `-D warnings`, tests.
- **Not done yet — never claim:** SSTables, compaction, gRPC, Raft, benchmarks. CV wording: "raftkv (Rust, in progress)" + the storage-layer facts above.

## Education
- **High school: Thanaweya Amma** (Egyptian General Secondary Education Certificate). **Total 402.5/410 (98.2%)**, **Mathematics 119/120** (pure and applied), **Arabic 79/80**.
  - **Rank:** 1st in his school class (out of 25); nationally roughly in the top 2,500 of about 107,000 students (about the top 2.3%). Canonical written interview, 22 Nov 2026.
  - **What kind of student:** hard-working, strongest in mathematics; took part in a **line-following robot competition**. Friends remember him as the one good at maths. He started competitive programming **at university**, not in high school.
  - **Why Minia:** he wanted Cairo University, but Egypt's regional admission rules only let him join a university in his home region, even though his score qualified.
- **B.Sc. Computer and Systems Engineering, Minia University.** 2020 – 2025, **Very Good (84.6%) with Honors**.
- **Graduation project:** AUTOSAR-based V2X / software-defined vehicle prototype, team project, **STM32**.
  - **His part: FOTA and the bootloader.**
    - An ESP32/Raspberry Pi gateway downloads the image and sends it to the STM32 over **UART**. CAN was tried first, but the CAN hardware caused too many problems.
    - **Two banks with rollback.**
    - **CRC/signature check** before jumping to the new image.
  - **Also:** studied **Trampoline** (an OSEK/VDX RTOS) in depth and helped the RTOS/firmware teammate start on it. The team later moved to **FreeRTOS**.
  - **Honest lesson:** "I couldn't keep up with him, and my lack of experience then made the CAN path fail. I learned a lot."

## Achievements and activities
- **Codeforces Expert** (max rating 1600–1899), handle _Khalifa.
- **4-time ECPC finalist, 2021–2024** (Egyptian Collegiate Programming Contest).
- **IEEE student branch Treasurer:** managed a budget of more than $10k.
- **ICPC community mentor:** taught problem solving in C++ to 20+ colleagues in his local ICPC community (from the Canonical form, 31 Oct 2026). Recognised as **Golden Mentor of the month** by the ICPC Minia community. Also mentored through the IEEE Minia University Student Branch (MUSB).
- **VLSI course project lead:** led the team's traffic light controller in Verilog on a Spartan-3E FPGA (xc3s500e): FSM, debounce and delay modules, testbenches. Coursework, so count it as leadership, not an outside initiative.
- **Removed:** the Deloitte mentorship (not to be listed).

## Projects to keep
- **Strongest:**
  - COSMIC printers (Google Summer of Code);
  - the graduation project (FOTA/bootloader);
  - IoT TCP client-server (C++, QEMU ARM clients, Raspberry Pi server; **TCP only**, see the GitHub check below);
  - CMU 15-445 BusTub Project 0 (thread-safe Count-Min Sketch, C++17);
  - **Kernel Monitor** ([github.com/Abd002/kernel-monitor](https://github.com/Abd002/kernel-monitor), the ODC internship kernel module, uploaded Dec 2024). Checked against the code on 18 Oct 2026:
    - **What it does:** a Linux kernel module in C registers the character device `/dev/kernel_tasks`. On `open()` it walks every process with `for_each_process` under `rcu_read_lock()` and writes each task's name, PID, TGID, parent PID, UIDs/GIDs, VM size, thread count, voluntary and involuntary context switches, and utime/stime into a buffer. `read()` copies that buffer to user space with `copy_to_user`.
    - **User-space side:** a C program with a pthread re-reads the device every 2 s and prints the data. It is cross-compiled with `arm-none-linux-gnueabihf-gcc`.
    - **Target:** runs on QEMU `vexpress-a9` (ARM) with a custom kernel (`zImage`, device tree) and a BusyBox ext4 root filesystem.
    - **Do not claim** "CPU usage %", "memory statistics" or "visualization/GUI". The README lists them as goals, but the code doesn't implement them; it outputs text only.
    - **Before an interview, know its weak spots:**
      - `module_exit` doesn't call `cdev_del`/`unregister_chrdev`.
      - `cdev_add` gets the major number instead of `MKDEV(major, 0)`.
      - `buffer_len` can pass 16 KB (`snprintf` returns the length it wanted to write).
      - There is no lock when two processes open the device at once.
      - `main.cpp` has an operator-precedence bug in `(bytesRead = read(...) > 0)`.
      - An interviewer may open the repo, so either fix these or be ready to explain how you would.
  - seat heater (FreeRTOS, Tiva C);
  - AUTOSAR PORT/GPIO drivers;
  - traffic light (Verilog FPGA);
  - door locker.
- **Others (master CV only):**
  - OS simulator (Java);
  - inventory system (C#);
  - sports management web app (team);
  - function solver (Python);
  - phonebook (MERN);
  - team apps: Sarh Al-Tafawuq, Nafaqati;
  - chess, children-safety app, face-mask CNN, smart garage.

## GitHub check of every own repo (2 Nov 2026)
Read from the repos themselves (clones of github.com/Abd002/*), not from READMEs alone.
- **db-systems-journey** (Apr 2026): CMU 15-445 work.
  - **BusTub Project 0** (C++17): a **thread-safe Count-Min Sketch**: a depth × width counter matrix, one `std::mutex` per row, `Insert`, `Count` (min over rows), `Merge`, `Clear`, move constructor/assignment and `TopK` over candidates.
  - **Homework 1:** six SQL queries in DuckDB on the Lahman baseball database (joins, aggregation, upsert with `ON CONFLICT`).
  - Only Project 0 is done; **don't claim** the buffer pool, B+ tree or later projects.
- **Graduation-Project** (Dec 2024): STM32F4 bootloader in C (282 lines) plus a UDS layer (212 lines), and an ESP32 gateway (365 lines).
  - **Bootloader:** UDS-style services over UART: 0x10 session control, 0x11 ECU reset, 0x22 read version, 0x14 clear DTCs, 0x34 request download, 0x36 transfer data, 0x37 transfer exit. It verifies the image with the STM32 hardware **CRC** unit, stores the firmware version in flash, and jumps to the application.
  - **ESP32 gateway:** downloads the image from **Firebase Storage** into LittleFS, compares versions, then sends the image with UDS requests over UART.
  - The public repo is an earlier snapshot: the dual-bank layout and rollback (his account) aren't in it. Say "dual-bank with rollback" only if you can explain it; the UDS and CRC parts are in the code.
- **IoT-Comm-System-RPi4-QEMU** (Jan–Mar 2025): **only TCP is implemented.**
  - The code is a small C++ `TCP` class (server/client, about 200 lines) plus a server and a client; the client is cross-compiled and run on two QEMU `vexpress-a9` instances booted with U-Boot over a bridged TAP network (TFTP), with the server on a Raspberry Pi or a PC.
  - **Network setup (QEMU/README.md):** a Linux bridge `br0` with TAP interfaces (`qemu-ifup` adds each tap to the bridge), `bridge-utils` and `dnsmasq` installed, `net.ipv4.ip_forward=1`, a TFTP folder `/srv/tftp`; U-Boot env (`ipaddr`, `serverip`, `gatewayip`, `netmask`) for network boot, and static IPs in each VM.
  - The UDP files are empty, and Yocto appears only in the README title. **Don't claim UDP multicast or Yocto for this project.** (The CVs sent to Canonical, Cloudflare, Igalia and NXP still say "UDP multicast"; implement it or be ready to correct it.)
- **os-simulator** (Mar 2024, team of 3): Java CLI OS simulator (round-robin scheduling, memory, mutexes, system calls). **His part:** the Kernel, SystemCalls and Process package.
- **SeatHeaterControlSystem** (Sep 2024): FreeRTOS on Tiva C, two seats. Event groups for button events, periodic 100 ms tasks, sensor-failure diagnostics logged to memory, UART display, and run-time measurements (CPU load, task execution time, lock time) with GPTM.
- **Door-Locker-Security-Systems:** two ATmega32 at 8 MHz, layered architecture (HMI ECU and Control ECU) over UART.
- **Traffic-Light-Controller:** Verilog FSM with debounce and delay modules.
- **Inventory-Management-System:** C#, MVVM and Observer pattern, SQL Server with audit-log triggers using the session context.
- **Rocket-Chess:** only bitboard helpers (about 50 lines). **Not CV material.**
- **dotfiles:** fish, tmux, Neovim, starship, rofi on CachyOS + COSMIC. `install.sh` (177 lines of Bash, `set -euo pipefail`) is **idempotent**: installs pacman packages, links configs and backs up existing files to a dated folder, installs COSMIC shortcuts, tmux plugins and Neovim plugins/LSPs/parsers, sets fish as the login shell; flags `--skip-packages`, `--skip-nvim`.
- **cosmic-printers CI** (GitHub Actions, `.github/workflows/ci.yml`): a `cargo fmt` check, then a build-and-test matrix on **x86_64 and aarch64** runners that builds libcups3 from source, starts real **CUPS and Avahi** services and runs Clippy and the tests against them (setup in `ci/ci-setup.sh`).

## Target roles
All four, in this order:
1. Systems / Rust / Linux;
2. Embedded / firmware;
3. General SWE / Big Tech;
4. Backend / infrastructure.
