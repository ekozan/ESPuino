#pragma once

#ifdef INVERT_POWER
	#define POWER_ON  LOW
	#define POWER_OFF HIGH
#else
	#define POWER_ON  HIGH
	#define POWER_OFF LOW
#endif

void Power_Init(void);
void Power_PeripheralOn(void);
void Power_PeripheralOff(void);

// Power latch (POWER_LATCH): the ESP keeps the regulator enabled through POWER.
void Power_LatchHold(void); // first thing in setup(): take over from the button as soon as possible
void Power_LatchKeepThroughRestart(void); // right before ESP.restart(): keep POWER high across the reset
void Power_LatchRelease(void); // right before deep sleep: let go and wait for the power to vanish
