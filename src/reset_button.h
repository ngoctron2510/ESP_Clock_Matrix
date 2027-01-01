#ifndef RESET_BUTTON_H
#define RESET_BUTTON_H

#include <Arduino.h>
#include "pins.h"

// Reset button configuration
#define LONG_PRESS_TIME 3000 // 3 seconds in milliseconds

// Reset button functions
void setupResetButton();
void checkResetButton(); // Call this in loop()

#endif // RESET_BUTTON_H
