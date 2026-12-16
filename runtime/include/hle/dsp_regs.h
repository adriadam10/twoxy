#pragma once

#include <cstdint>

// DSP_CONTROL_STATUS (DSPCSR), the one DSP register a game's code reads itself: JAudio2's interrupt
// handler acknowledges the DSP interrupt through it. Mailboxes go through the SDK's DSP functions,
// which the runtime replaces, so nothing else of the DSP is mapped.
inline constexpr uint32_t kDspControlStatus = 0xCC00500Au;

bool DspRegs_Read16(uint32_t address, uint16_t& value);
bool DspRegs_Write16(uint32_t address, uint16_t value);

// The DSP interrupt, raised by the HLE micro-code (JAudioDsp) and run on the guest thread at the next
// audio poll: handler is the guest function the game would have installed for interrupt 7.
void DspRegs_SetInterruptHandler(uint32_t handler);
void DspRegs_RaiseInterrupt();
void DspRegs_DeliverInterrupts();
