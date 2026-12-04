// SPDX-License-Identifier: GPL-3.0-or-later
//
// The sound device's outputs (drivers/sound.h), both Circle's, started at
// boot; they play the sound device's mix, silence until a program writes
// or plays a note.
//
// The audio jack: Circle's PWM sound (both PWM channels on GPIO 40 and 41,
// fed by a DMA channel from two buffers in turn). Each time the DMA has
// moved a buffer, Circle's "need data" callback asks for the next frames of
// the mix (sound_fill), which Circle's queue holds, converted to the PWM's
// range, until a buffer takes them: one buffer's worth ahead. The jack
// leads the mix.
//
// HDMI: Circle's HDMI sound (the HDMI block's audio FIFO, fed by a DMA
// channel in IEC958 frames), when the display takes sound: the firmware has
// the HDMI in HDMI mode (not DVI) with audio packets on. It follows the
// jack: the frames mixed for the jack go to its queue too, a frame repeated
// or dropped now and then since its clock is not the jack's
// (drivers/sound_follow.h). On a Pi 4, HDMI0 only.

#include <circle/interrupt.h>
#include <circle/sound/hdmisoundbasedevice.h>
#include <circle/sound/pwmsoundbasedevice.h>

#include "circle_env.h"

extern "C" {
#include "drivers/sound.h"
}

extern "C" void tfp_printf(const char *fmt, ...);

namespace {

// Words (one a channel) the jack's DMA moves between interrupts: 1024
// frames, 21 ms.
constexpr unsigned SOUND_CHUNK = 2048;

// HDMI's DMA moves whole IEC958 blocks (192 frames, 384 words): five of
// them, 960 frames, 20 ms. Its queue is twice the jack's, room for the level
// it is held at (HDMI_AHEAD) as the jack's fills and its DMA take turns.
constexpr unsigned HDMI_CHUNK = 384 * 5;
constexpr unsigned HDMI_QUEUE_MS = 2 * SOUND_QUEUE_MS;
constexpr unsigned HDMI_AHEAD = 2048;

constexpr size_t FRAME_BYTES = SOUND_CHANNELS * sizeof(int16_t);

CPWMSoundBaseDevice *jack;
CHDMISoundBaseDevice *hdmi;

size_t written(int bytes) {
    return bytes > 0 ? (size_t)bytes / FRAME_BYTES : 0;
}

size_t jack_write(const int16_t *frames, size_t count) {
    return written(jack->Write(frames, count * FRAME_BYTES));
}

uint32_t jack_queued(void) {
    return jack->GetQueueFramesAvail();
}

bool jack_active(void) {
    return jack->IsActive();
}

size_t hdmi_write(const int16_t *frames, size_t count) {
    return written(hdmi->Write(frames, count * FRAME_BYTES));
}

uint32_t hdmi_queued(void) {
    return hdmi->GetQueueFramesAvail();
}

bool hdmi_active(void) {
    return hdmi->IsActive();
}

struct sound_backend jack_backend = {
    SOUND_OUTPUT_JACK, SOUND_CHUNK / SOUND_CHANNELS, jack_write, jack_queued, jack_active,
};

struct sound_backend hdmi_backend = {
    SOUND_OUTPUT_HDMI, HDMI_AHEAD, hdmi_write, hdmi_queued, hdmi_active,
};

// Each output's interrupt: the one leading mixes, the other returns (it
// would lead if the jack's DMA failed).
void need_data(void *backend) {
    sound_fill(static_cast<const struct sound_backend *>(backend));
}

bool jack_start(void) {
    static CPWMSoundBaseDevice Sound(CInterruptSystem::Get(), SOUND_RATE, SOUND_CHUNK);
    if (!Sound.AllocateQueue(SOUND_QUEUE_MS)) {
        tfp_printf("sound: no memory for the jack's queue\n");
        return false;
    }
    Sound.SetWriteFormat(SoundFormatSigned16, SOUND_CHANNELS);
    Sound.RegisterNeedDataCallback(need_data, &jack_backend);
    if (!Sound.Start()) {
        tfp_printf("sound: the audio jack did not start\n");
        return false;
    }
    jack = &Sound;
    sound_register(&jack_backend);
    return true;
}

bool hdmi_start(void) {
    static CHDMISoundBaseDevice Sound(CInterruptSystem::Get(), SOUND_RATE, HDMI_CHUNK);
    if (!Sound.AllocateQueue(HDMI_QUEUE_MS)) {
        tfp_printf("sound: no memory for HDMI's queue\n");
        return false;
    }
    Sound.SetWriteFormat(SoundFormatSigned16, SOUND_CHANNELS);
    Sound.RegisterNeedDataCallback(need_data, &hdmi_backend);
    // Refused when the display takes no sound (DVI, or no display): Circle
    // says why on the log.
    if (!Sound.Start()) {
        return false;
    }
    hdmi = &Sound;
    sound_register(&hdmi_backend);
    return true;
}

}  // namespace

void circle_sound_init(void) {
    bool has_jack = jack_start();
    bool has_hdmi = hdmi_start();
    if (has_jack || has_hdmi) {
        tfp_printf("sound: %s%s%s, %u Hz, %u voices\n", has_jack ? "audio jack" : "",
                   has_jack && has_hdmi ? " and " : "", has_hdmi ? "HDMI" : "", SOUND_RATE,
                   SOUND_VOICES);
    }
}
