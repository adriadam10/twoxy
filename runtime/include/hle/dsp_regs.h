#pragma once

#include <cstdint>

// DSP_CONTROL_STATUS (DSPCSR), the one DSP register a game's code reads itself: JAudio2's interrupt
// handler acknowledges the DSP interrupt through it. Mailboxes go through the SDK's DSP functions,
// which the runtime replaces, so nothing else of the DSP is mapped.
inline constexpr uint32_t kDspControlStatus = 0xCC00500Au;

bool DspRegs_Read16(uint32_t address, uint16_t& value);
bool DspRegs_Write16(uint32_t address, uint16_t value);

// The DSP interrupt, raised by the HLE micro-code (JAudioDsp) and run on the guest thread at the next
// audio poll or thread switch: handler is the guest function the game would have installed for interrupt 7.
void DspRegs_SetInterruptHandler(uint32_t handler);
void DspRegs_RaiseInterrupt();
void DspRegs_DeliverInterrupts();
// At a thread switch (SelectThread), where the OS has interrupts off: the switching thread is giving up the CPU, so
// an interrupt the DSP raised while it ran is taken now, as the console would have taken it microseconds after the
// reply. JAudio2's sound thread waits for each subframe's reply; delivered only at the next audio poll, a subframe
// takes nearly a whole DMA period and JASDriver::updateDSP kills a playing channel ("kill DSP channel": the music).
void DspRegs_DeliverInterruptsAtSwitch();
