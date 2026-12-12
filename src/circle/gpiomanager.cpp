// SPDX-License-Identifier: GPL-3.0-or-later
//
// Circle's GPIO pins (third_party/circle/lib/gpiopin.cpp, for the audio
// jack's pins) can raise interrupts through a CGPIOManager. KoraOS has no
// GPIO manager and asks for no pin interrupts (its GPIO is a program's,
// KoraCLI's python/gpio.py), so these are never called: they only link the pins.

#include <circle/gpiomanager.h>

void CGPIOManager::ConnectInterrupt(CGPIOPin *) {}

void CGPIOManager::DisconnectInterrupt(CGPIOPin *) {}
