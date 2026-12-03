#pragma once

// PL0-PL7 sense #IRQ0-#IRQ7 by default. Set to 0 for the A16-A23 harness.
#ifndef FALKEN_MONITOR_IRQ
#define FALKEN_MONITOR_IRQ 1
#endif
#if FALKEN_MONITOR_IRQ != 0 && FALKEN_MONITOR_IRQ != 1
#error FALKEN_MONITOR_IRQ must be 0 (A16-A23) or 1 (IRQ0-IRQ7)
#endif
