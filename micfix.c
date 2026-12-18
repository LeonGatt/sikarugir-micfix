// micfix - microphone capture fix for Sikarugir Wine 10/11 engines on macOS.
//
// Bug: the Wine engines shipped with Sikarugir create capture streams on an
// AudioUnit of subtype kAudioUnitSubType_DefaultOutput. That unit cannot
// record, so kAudioOutputUnitProperty_EnableIO on input element 1 fails with
// kAudioUnitErr_InvalidProperty (-10879) and no app gets microphone input.
// Upstream Wine uses kAudioUnitSubType_HALOutput, which can record.
//
// Fix: this library is loaded into Wine with DYLD_INSERT_LIBRARIES. When Wine
// enables input on a DefaultOutput unit, it creates a HALOutput unit and
// transparently redirects every later call made on Wine's unit handle to it.
// Render (playback) units are left untouched.
//
// Optional logging: set MICFIX_LOG=/path/to/micfix.log in the environment.
//
// SPDX-License-Identifier: MIT

#include <AudioToolbox/AudioToolbox.h>
#include <AudioUnit/AudioUnit.h>
#include <libproc.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#define MAXMAP 64
static struct { AudioUnit wine, real; } map[MAXMAP];
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static const char *logpath;

static void lg(const char *fmt, ...) {
    if (!logpath) return;
    FILE *f = fopen(logpath, "a");
    if (!f) return;
    char n[256] = "?";
    proc_name(getpid(), n, sizeof n);
    fprintf(f, "[%d %s] ", getpid(), n);
    va_list ap;
    va_start(ap, fmt);
    vfprintf(f, fmt, ap);
    va_end(ap);
    fclose(f);
}

__attribute__((constructor)) static void init(void) {
    logpath = getenv("MICFIX_LOG");
}

/* Lock-free lookup, safe on the realtime IO thread. */
static AudioUnit real_of(AudioUnit u) {
    for (int i = 0; i < MAXMAP; i++)
        if (__atomic_load_n(&map[i].wine, __ATOMIC_ACQUIRE) == u) return map[i].real;
    return u;
}

static int is_default_output(AudioUnit u) {
    AudioComponentDescription d = {0};
    AudioComponentGetDescription(AudioComponentInstanceGetComponent(u), &d);
    return d.componentSubType == kAudioUnitSubType_DefaultOutput;
}

static AudioUnit make_hal_for(AudioUnit u) {
    AudioComponentDescription want = {kAudioUnitType_Output, kAudioUnitSubType_HALOutput,
                                      kAudioUnitManufacturer_Apple, 0, 0};
    AudioComponent c = AudioComponentFindNext(NULL, &want);
    AudioComponentInstance h = NULL;
    if (!c || AudioComponentInstanceNew(c, &h)) {
        lg("could not create HALOutput unit\n");
        return u;
    }
    pthread_mutex_lock(&lock);
    for (int i = 0; i < MAXMAP; i++) {
        if (!map[i].wine) {
            map[i].real = h;
            __atomic_store_n(&map[i].wine, u, __ATOMIC_RELEASE);
            pthread_mutex_unlock(&lock);
            lg("capture unit %p -> HALOutput %p\n", (void *)u, (void *)h);
            return h;
        }
    }
    pthread_mutex_unlock(&lock);
    AudioComponentInstanceDispose(h);
    lg("mapping table full\n");
    return u;
}

static OSStatus my_SetProperty(AudioUnit u, AudioUnitPropertyID id, AudioUnitScope s,
                               AudioUnitElement e, const void *d, UInt32 sz) {
    AudioUnit r = real_of(u);
    if (r == u && id == kAudioOutputUnitProperty_EnableIO && s == kAudioUnitScope_Input &&
        e == 1 && is_default_output(u))
        r = make_hal_for(u);
    OSStatus st = AudioUnitSetProperty(r, id, s, e, d, sz);
    if (st && r != u)
        lg("SetProperty id=%u scope=%u el=%u -> %d\n", (unsigned)id, (unsigned)s, (unsigned)e, (int)st);
    return st;
}

static OSStatus my_GetProperty(AudioUnit u, AudioUnitPropertyID id, AudioUnitScope s,
                               AudioUnitElement e, void *d, UInt32 *sz) {
    return AudioUnitGetProperty(real_of(u), id, s, e, d, sz);
}

static OSStatus my_Initialize(AudioUnit u) { return AudioUnitInitialize(real_of(u)); }
static OSStatus my_Uninitialize(AudioUnit u) { return AudioUnitUninitialize(real_of(u)); }

static OSStatus my_Start(AudioUnit u) {
    AudioUnit r = real_of(u);
    OSStatus st = AudioOutputUnitStart(r);
    if (r != u) lg("capture start -> %d\n", (int)st);
    return st;
}

static OSStatus my_Stop(AudioUnit u) { return AudioOutputUnitStop(real_of(u)); }

static OSStatus my_Render(AudioUnit u, AudioUnitRenderActionFlags *f, const AudioTimeStamp *ts,
                          UInt32 bus, UInt32 frames, AudioBufferList *bl) {
    return AudioUnitRender(real_of(u), f, ts, bus, frames, bl);
}

static OSStatus my_Dispose(AudioComponentInstance u) {
    pthread_mutex_lock(&lock);
    for (int i = 0; i < MAXMAP; i++) {
        if (map[i].wine == u) {
            AudioUnit h = map[i].real;
            __atomic_store_n(&map[i].wine, NULL, __ATOMIC_RELEASE);
            map[i].real = NULL;
            pthread_mutex_unlock(&lock);
            AudioComponentInstanceDispose(h);
            return AudioComponentInstanceDispose(u);
        }
    }
    pthread_mutex_unlock(&lock);
    return AudioComponentInstanceDispose(u);
}

#define INTERPOSE(rep, orig)                                                        \
    __attribute__((used)) static const struct { const void *r; const void *o; }  \
        _ip_##orig __attribute__((section("__DATA,__interpose"))) = {              \
            (const void *)rep, (const void *)orig};

INTERPOSE(my_SetProperty, AudioUnitSetProperty)
INTERPOSE(my_GetProperty, AudioUnitGetProperty)
INTERPOSE(my_Initialize, AudioUnitInitialize)
INTERPOSE(my_Uninitialize, AudioUnitUninitialize)
INTERPOSE(my_Start, AudioOutputUnitStart)
INTERPOSE(my_Stop, AudioOutputUnitStop)
INTERPOSE(my_Render, AudioUnitRender)
INTERPOSE(my_Dispose, AudioComponentInstanceDispose)
