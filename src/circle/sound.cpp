// SPDX-License-Identifier: GPL-3.0-or-later
//
// The Pi's audio jack: Circle's PWM sound (both PWM channels on GPIO 40 and
// 41, fed by a DMA channel from two buffers in turn) as the sound device's
// output (drivers/sound.h). It starts at boot and plays the sound device's
// mix, silence until a program writes or plays a note. Each time the DMA
// has moved a buffer, Circle's "need data" callback asks for the next
// frames of the mix (sound_fill), which Circle's queue holds, converted to
// the PWM's range, until a buffer takes them: one buffer's worth ahead.

#include <circle/interrupt.h>
#include <circle/sound/pwmsoundbasedevice.h>

#include "circle_env.h"

extern "C" {
#include "drivers/sound.h"
}

extern "C" void tfp_printf(const char *fmt, ...);

namespace {

// Words (one a channel) the DMA moves between interrupts: 1024 frames, 21 ms.
constexpr unsigned SOUND_CHUNK = 2048;

CPWMSoundBaseDevice *jack;

size_t jack_write(const int16_t *frames, size_t count) {
    const size_t frame = SOUND_CHANNELS * sizeof(int16_t);
    int bytes = jack->Write(frames, count * frame);
    return bytes > 0 ? (size_t)bytes / frame : 0;
}

uint32_t jack_queued(void) {
    return jack->GetQueueFramesAvail();
}

bool jack_active(void) {
    return jack->IsActive();
}

void jack_need_data(void *) {
    sound_fill();
}

struct sound_backend jack_backend = {
    SOUND_OUTPUT_JACK, SOUND_CHUNK / SOUND_CHANNELS, jack_write, jack_queued, jack_active,
};

}  // namespace

void circle_sound_init(void) {
    static CPWMSoundBaseDevice Sound(CInterruptSystem::Get(), SOUND_RATE, SOUND_CHUNK);
    if (!Sound.AllocateQueue(SOUND_QUEUE_MS)) {
        tfp_printf("sound: no memory for the queue\n");
        return;
    }
    Sound.SetWriteFormat(SoundFormatSigned16, SOUND_CHANNELS);
    Sound.RegisterNeedDataCallback(jack_need_data, 0);
    if (!Sound.Start()) {
        tfp_printf("sound: the audio jack did not start\n");
        return;
    }
    jack = &Sound;
    sound_register(&jack_backend);
    tfp_printf("sound: audio jack, %u Hz, %u voices\n", SOUND_RATE, SOUND_VOICES);
}
