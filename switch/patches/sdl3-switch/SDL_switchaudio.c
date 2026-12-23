/*
  Simple DirectMedia Layer
  Copyright (C) 1997-2026 Sam Lantinga <slouken@libsdl.org>

  This software is provided 'as-is', without any express or implied
  warranty.  In no event will the authors be held liable for any damages
  arising from the use of this software.

  Permission is granted to anyone to use this software for any purpose,
  including commercial applications, and to alter it and redistribute it
  freely, subject to the following restrictions:

  1. The origin of this software must not be misrepresented; you must not
     claim that you wrote the original software. If you use this software
     in a product, an acknowledgment in the product documentation would be
     appreciated but is not required.
  2. Altered source versions must be plainly marked as such, and must not be
     misrepresented as being the original software.
  3. This notice may not be removed or altered from any source distribution.
*/
#include "SDL_internal.h"

#ifdef SDL_AUDIO_DRIVER_SWITCH

#include "../SDL_sysaudio.h"
#include "SDL_switchaudio.h"

#include <malloc.h> // memalign
#include <switch.h>

#define SWITCHAUDIO_DRIVER_NAME "switch"

// libnx AUDOUT requires 0x1000-aligned buffers and sizes.
#define SWITCH_AUDIO_ALIGN 0x1000
#define ALIGN_UP(x, a) (((x) + ((a) - 1)) & ~((u64)(a) - 1))

static bool SWITCHAUDIO_OpenDevice(SDL_AudioDevice *device)
{
    bool audout_inited = false;
    bool audout_started = false;
    u64 aligned;
    int i;

    device->hidden = (struct SDL_PrivateAudioData *)SDL_calloc(1, sizeof(*device->hidden));
    if (!device->hidden) {
        return false;
    }

    // AUDOUT is fixed at 48000 Hz, 2 channels, signed 16-bit little-endian.
    device->spec.freq = 48000;
    device->spec.channels = 2;
    device->spec.format = SDL_AUDIO_S16LE;
    SDL_UpdatedAudioDeviceFormat(device);

    if (R_FAILED(audoutInitialize())) {
        SDL_SetError("audoutInitialize() failed");
        goto failed;
    }
    audout_inited = true;

    if (R_FAILED(audoutStartAudioOut())) {
        SDL_SetError("audoutStartAudioOut() failed");
        goto failed;
    }
    audout_started = true;

    aligned = ALIGN_UP((u64)device->buffer_size, SWITCH_AUDIO_ALIGN);
    for (i = 0; i < NUM_AUDIO_BUFFERS; i++) {
        void *mem = memalign(SWITCH_AUDIO_ALIGN, aligned);
        if (!mem) {
            SDL_SetError("Out of memory allocating AUDOUT buffer");
            goto failed;
        }
        SDL_memset(mem, 0, aligned);
        device->hidden->buffers[i].next = NULL;
        device->hidden->buffers[i].buffer = mem;
        device->hidden->buffers[i].buffer_size = aligned;
        device->hidden->buffers[i].data_size = device->buffer_size;
        device->hidden->buffers[i].data_offset = 0;
    }

    device->hidden->mixbuf = (Uint8 *)SDL_malloc(device->buffer_size);
    if (!device->hidden->mixbuf) {
        goto failed;
    }
    SDL_memset(device->hidden->mixbuf, device->silence_value, device->buffer_size);
    device->hidden->next = 0;
    device->hidden->queued = 0;

    return true;

failed:
    // Unwind any partial initialization so the device can be reopened cleanly.
    for (i = 0; i < NUM_AUDIO_BUFFERS; i++) {
        if (device->hidden->buffers[i].buffer) {
            free(device->hidden->buffers[i].buffer); // memalign() pairs with free()
            device->hidden->buffers[i].buffer = NULL;
        }
    }
    if (device->hidden->mixbuf) {
        SDL_free(device->hidden->mixbuf);
        device->hidden->mixbuf = NULL;
    }
    if (audout_started) {
        audoutStopAudioOut();
    }
    if (audout_inited) {
        audoutExit();
    }
    SDL_free(device->hidden);
    device->hidden = NULL;
    return false;
}

static Uint8 *SWITCHAUDIO_GetDeviceBuf(SDL_AudioDevice *device, int *buffer_size)
{
    (void)buffer_size;
    return device->hidden->mixbuf;
}

static bool SWITCHAUDIO_PlayDevice(SDL_AudioDevice *device, const Uint8 *buffer, int buflen)
{
    AudioOutBuffer *b = &device->hidden->buffers[device->hidden->next];

    SDL_memcpy(b->buffer, buffer, buflen);
    b->data_size = (u64)buflen;
    device->hidden->next = (device->hidden->next + 1) % NUM_AUDIO_BUFFERS;

    if (R_FAILED(audoutAppendAudioOutBuffer(b))) {
        return SDL_SetError("audoutAppendAudioOutBuffer() failed");
    }
    device->hidden->queued++;
    return true;
}

static bool SWITCHAUDIO_WaitDevice(SDL_AudioDevice *device)
{
    AudioOutBuffer *released = NULL;
    u32 released_count = 0;
    if (device->hidden->queued < NUM_AUDIO_BUFFERS) {
        return true;
    }
    if (R_FAILED(audoutWaitPlayFinish(&released, &released_count, UINT64_MAX))) {
        return SDL_SetError("audoutWaitPlayFinish() failed");
    }
    if (released_count > 0) {
        device->hidden->queued -= (int)released_count;
        if (device->hidden->queued < 0) {
            device->hidden->queued = 0;
        }
    }
    return true;
}

static void SWITCHAUDIO_CloseDevice(SDL_AudioDevice *device)
{
    if (!device->hidden) {
        return;
    }

    audoutStopAudioOut();
    audoutExit();

    for (int i = 0; i < NUM_AUDIO_BUFFERS; i++) {
        if (device->hidden->buffers[i].buffer) {
            free(device->hidden->buffers[i].buffer); // memalign() pairs with free()
            device->hidden->buffers[i].buffer = NULL;
        }
    }
    if (device->hidden->mixbuf) {
        SDL_free(device->hidden->mixbuf);
        device->hidden->mixbuf = NULL;
    }
    SDL_free(device->hidden);
    device->hidden = NULL;
}

static bool SWITCHAUDIO_Init(SDL_AudioDriverImpl *impl)
{
    impl->OpenDevice = SWITCHAUDIO_OpenDevice;
    impl->GetDeviceBuf = SWITCHAUDIO_GetDeviceBuf;
    impl->PlayDevice = SWITCHAUDIO_PlayDevice;
    impl->WaitDevice = SWITCHAUDIO_WaitDevice;
    impl->CloseDevice = SWITCHAUDIO_CloseDevice;
    impl->OnlyHasDefaultPlaybackDevice = true;
    impl->HasRecordingSupport = false;
    return true;
}

AudioBootStrap SWITCHAUDIO_bootstrap = {
    SWITCHAUDIO_DRIVER_NAME,
    "SDL Nintendo Switch (libnx AUDOUT) audio driver",
    SWITCHAUDIO_Init,
    false,
    false
};

#endif // SDL_AUDIO_DRIVER_SWITCH
