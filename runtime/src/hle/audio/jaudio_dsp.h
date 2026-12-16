#pragma once

// JAudio2's DSP micro-code (jaudio_dsp.cpp), driven by AxDspHle when the booted DSP task is JAudio's.

#include <cstdint>

namespace JAudioDsp {

// The task's micro-code at this guest address is JAudio's: it holds 0xF355, the high half of its replies.
bool IsUcode(uint32_t code, uint32_t bytes);
// Resets the micro-code and sends its boot mails. send posts a mail to the CPU and, with irq, raises the DSP
// interrupt; it is called with AxDspHle's mail lock held.
void Start(void (*send)(uint32_t mail, bool irq));
// A mail from the CPU; a whole command runs at once, mixing a subframe when the driver says its voices are ready.
void Receive(uint32_t mail);
// Subframes (80 samples) mixed since boot: the clock of the TWOXY_JAUDIO_VOICES log.
uint32_t MixedSubframes();

} // namespace JAudioDsp
