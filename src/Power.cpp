#include <Arduino.h>
#include "settings.h"

#include "Power.h"

#include "Port.h"

#ifdef POWER_LATCH
	#include <driver/gpio.h>
#endif

void Power_Init(void) {
#ifdef POWER
	#if (POWER >= 0 && POWER <= MAX_GPIO)
	pinMode(POWER, OUTPUT); // Only necessary for GPIO. For port-expander it's done (previously) via Port_init()
	#endif
#endif
}

// Switch on peripherals. Please note: meaning of POWER_ON is HIGH per default. But is LOW in case of INVERT_POWER is enabled.
void Power_PeripheralOn(void) {
#ifdef POWER
	Port_Write(POWER, POWER_ON, false);
	#ifdef BUTTONS_LED
	Port_Write(BUTTONS_LED, HIGH, false);
	#endif
	delay(50); // Give peripherals some time to settle down
#endif
}

// Switch off peripherals. Please note: meaning of POWER_OFF is LOW per default. But is HIGH in case of INVERT_POWER is enabled.
void Power_PeripheralOff(void) {
#ifdef POWER
	Port_Write(POWER, POWER_OFF, false);
	#ifdef BUTTONS_LED
	Port_Write(BUTTONS_LED, LOW, false);
	#endif
#endif
}

void Power_LatchHold(void) {
#ifdef POWER_LATCH
	gpio_hold_dis((gpio_num_t) POWER); // set before a software restart
	pinMode(POWER, OUTPUT);
	digitalWrite(POWER, HIGH);
#endif
}

void Power_LatchKeepThroughRestart(void) {
#ifdef POWER_LATCH
	digitalWrite(POWER, HIGH);
	gpio_hold_en((gpio_num_t) POWER); // pads keep their level through a software reset
#endif
}

void Power_LatchRelease(void) {
#ifdef POWER_LATCH
	gpio_hold_dis((gpio_num_t) POWER);
	digitalWrite(POWER, LOW);
	// A held Play button still keeps the regulator on (that is how a long press ends): wait for its
	// release, otherwise the deep-sleep fallback below would wake up again at once.
	#if (PAUSEPLAY_BUTTON >= 0 && PAUSEPLAY_BUTTON <= MAX_GPIO)
	pinMode(PAUSEPLAY_BUTTON, INPUT_PULLUP);
	const uint32_t start = millis();
	while (digitalRead(PAUSEPLAY_BUTTON) == LOW && (millis() - start) < 30000u) {
		delay(10);
	}
	#endif
	Serial.println(F("power latch released"));
	Serial.flush();
	delay(4000); // the 22 uF on EN keeps the regulator on for ~2 s; the power is gone before this ends
	// Still running: the FORCE jumper is fitted. Fall through to deep sleep.
	Serial.println(F("still powered (FORCE jumper?): deep sleep instead"));
	Serial.flush();
#endif
}
