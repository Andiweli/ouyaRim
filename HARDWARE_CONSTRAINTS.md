# PS Vita hardware constraints

Status: skeleton. Owners: research agent (G) + platform agent (C). Every number must say whether it is
(a) documented/sourced, (b) measured on Vita3K (correctness only), or (c) measured on real hardware.

| Item | Value | Source / status |
|---|---|---|
| CPU | ARM Cortex-A9 MPCore ×4 @ up to 444 MHz (homebrew can set), 3 usable by apps | documented, to verify |
| GPU | PowerVR SGX543MP4+ @ up to 222 MHz (TBDR) | documented |
| Main RAM | 512 MB; app-accessible depends on mode | to measure |
| CDRAM (VRAM) | 128 MB; app-allocatable portion | to measure |
| Display | 960×544 | documented |

## Agent C measurements (Vita3K = EMULATOR; R = retail 3.65 results from ~/MoreMem-Vita, not re-run)
| Item | Documented/reported | Vita3K (EMULATOR) |
|---|---|---|
| User memory, ATTRIBUTE2=0 | 256 MiB (R) | 254 MiB |
| User memory, ATTRIBUTE2=12 | ~365 MiB (D) | 363 MiB |
| CDRAM for game | 112 of 128 MiB (R) | 112 MiB reported, limit not enforced |
| Phycont | 26 MiB (R) | 26 MiB reported, not enforced |
| Core 3 | OS-reserved (D) | thread create refused 0x80028025 |
| Cores 0-2 | usable (D) | OK |
| Clocks CPU/GPU/bus/xbar | 444/222/222/166 MHz (D) | read back same |
Probe: bench/platform (osk_probe.vpk). Real-hardware run outstanding.
