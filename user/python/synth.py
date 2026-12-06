# SPDX-License-Identifier: GPL-3.0-or-later
#
# Sound from Python (KoraCLI step 5h, spec §10): the synthesizer's voices,
# which both BASICs' SOUND wraps (step 5i). The kernel's synthesizer has
# four voices, mixed together on the sound device (the Pi's audio jack,
# and HDMI when the display takes sound);
# each plays the notes queued on it one after the other, so sound() returns
# at once and the program carries on while they play. KoraCLI puts sound()
# and quiet() in its namespace, and this module as `synth`:
#
#   sound(pitch[, length][, volume=15][, voice=0][, wave="square"]
#         [, flush=False][, sync=0])
#                       a note queued on a voice: pitch in hertz (0 to
#                       24000), length in seconds (a quarter of a second
#                       by default; None plays until the voice is quieted),
#                       volume 0 (a rest: silence for its length) to 15,
#                       2 dB a step; wave "square" or "noise" (a new
#                       random value `pitch` times a second). With
#                       flush=True the voice's queue is emptied and the note
#                       plays at once. With sync=n (1 to 3) it waits at
#                       the front of its voice until n other voices wait
#                       with a note of the same sync, and they start
#                       together: a chord. When the voice's queue is full
#                       (NOTES waiting) sound() waits for room.
#   rest(length[, voice=0])  silence on a voice for a time
#   quiet([voice])      a voice, or all of them, silenced and emptied
#   notes([voice=0])    the notes on a voice, the one playing among them
#   info()              the device: a dict of its rate, voices, notes and
#                       outputs, or None without one
#
# Without a sound device (QEMU, virt) the notes are checked and dropped, so a
# program plays silently. KoraCLI quiets every voice on Ctrl+C.

try:
    import _kora
except ImportError:  # on the host (tests/micropython): a stand-in is set
    _kora = None

VOICES = 4
NOTES = 16
VOLUME_MAX = 15
PITCH_MAX = 24000
WAVES = {"square": 0, "noise": 1}

_FLUSH = 1
_FOREVER = 0xFFFFFFFF
_device = False  # not asked yet; then None or _kora.sound_info()'s answer


def _info():
    global _device
    if _device is False:
        _device = _kora.sound_info() if _kora is not None else None
    return _device


def _voice(voice):
    voice = int(voice)
    if not 0 <= voice < VOICES:
        raise ValueError("voice %d: not from 0 to %d" % (voice, VOICES - 1))
    return voice


def _ms(length):
    if length is None:
        return _FOREVER
    ms = int(length * 1000 + 0.5)
    if not 0 <= ms < _FOREVER:
        raise ValueError("length %s: not from 0 to 4294967 seconds" % length)
    return ms


def _play(voice, wave, pitch, volume, ms, flags, sync=0):
    if _info() is not None:
        if sync:
            _kora.sound_play(voice, wave, pitch, volume, ms, flags, sync)
        else:
            _kora.sound_play(voice, wave, pitch, volume, ms, flags)


def sound(pitch, length=0.25, volume=VOLUME_MAX, voice=0, wave="square", flush=False, sync=0):
    """Queue a note on a voice: pitch in hertz, length in seconds (None:
    until quieted), volume 0 to 15, wave "square" or "noise", sync the
    other voices (1 to 3) it starts with."""
    if not 0 <= pitch <= PITCH_MAX:
        raise ValueError("pitch %s: not from 0 to %d Hz" % (pitch, PITCH_MAX))
    volume = int(volume)
    if not 0 <= volume <= VOLUME_MAX:
        raise ValueError("volume %d: not from 0 to %d" % (volume, VOLUME_MAX))
    if wave not in WAVES:
        raise ValueError("wave %r: not 'square' or 'noise'" % (wave,))
    sync = int(sync)
    if not 0 <= sync < VOICES:
        raise ValueError("sync %d: not from 0 to %d" % (sync, VOICES - 1))
    _play(_voice(voice), WAVES[wave], int(pitch * 1000 + 0.5), volume, _ms(length),
          _FLUSH if flush else 0, sync)


def rest(length, voice=0):
    """Silence on a voice for `length` seconds, after its notes."""
    _play(_voice(voice), 0, 0, 0, _ms(length), 0)


def quiet(voice=None):
    """A voice silenced and its queue emptied; all of them with no voice."""
    voices = range(VOICES) if voice is None else (_voice(voice),)
    for v in voices:
        _play(v, 0, 0, 0, 0, _FLUSH)


def notes(voice=0):
    """The notes on a voice: those waiting and the one playing."""
    voice = _voice(voice)
    if _info() is None:
        return 0
    return _kora.sound_voice(voice)


def info():
    """The sound device, or None: {"rate", "voices", "notes", "outputs"}."""
    i = _info()
    if i is None:
        return None
    rate, voices, notes_, outputs = i
    names = []
    if outputs & 1:
        names.append("audio jack")
    if outputs & 2:
        names.append("HDMI")
    return {"rate": rate, "voices": voices, "notes": notes_, "outputs": names}
