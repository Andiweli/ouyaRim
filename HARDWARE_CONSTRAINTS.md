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
