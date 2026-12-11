/* OSK link: drives the game from a computer over the USB cable (docs/VITA_AUTOMATION.md, "Over the cable").
 * The syscalls of osk_link_k.skprx, for osk_link.suprx. */
#pragma once

/* Frees the USB port for the serial port: content manager mode (MTP) lets go of it and does not take it back. */
int oskLinkUsbTake(void);
/* Content manager mode works again from the next time the cable is put in. */
int oskLinkUsbGiveBack(void);
/* The process id of the system shell. */
int oskLinkShellPid(void);
