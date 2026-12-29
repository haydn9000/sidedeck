#pragma once
namespace power {
void poll();
float volts();
#if SIDEDECK_DEV
void journal(const char* what, unsigned n);
int backlightNow();  // percent
const char* journal();  // what the button and the screen did, to find out later what happened on battery
#endif
#if SIDEDECK_DEV
void testBattery(bool unplugged, int milliVolts);  // as if no computer were there; 0 = the real voltage
void testNap(int minutes);  // automatic sleep after so long, and up again 15 s later
void testButton(bool held);  // as if BOOT were held
#endif
#if SIDEDECK_DEV
void testSleep(int seconds, int milliVoltsBefore, int milliVoltsAfter);  // as if it had slept
#endif
void testOff(int seconds);  // turn off and wake again by itself; used by the test link
}  // namespace power
