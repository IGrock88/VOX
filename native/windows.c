#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>
#include <conio.h>
#include <stdio.h>
#include <string.h>
#include "tinyasr.h"

uint64_t vox_now(void) {
    LARGE_INTEGER ticks, frequency;
    QueryPerformanceCounter(&ticks);
    QueryPerformanceFrequency(&frequency);
    return (uint64_t)(ticks.QuadPart * 1000.0 / frequency.QuadPart);
}

// C handles are opaque to Blood. The caller releases files before their model.
static char model_path[80] = ".local/en-ru-uk.tzf";
static char language[8] = "ru";
unsigned vox_device = WAVE_MAPPER;
unsigned vox_parent = 0, vox_hold = 0;

int vox_configure(const char *pack, size_t length, const char *lang, size_t count, unsigned device, unsigned parent, unsigned hold) {
    vox_hold = hold;
    if (length > 40 || count != 2) return 0;
    if (parent && GetFileType(GetStdHandle(STD_OUTPUT_HANDLE)) != FILE_TYPE_PIPE) return 0;
    sprintf_s(model_path, sizeof(model_path), ".local/%.*s.tzf", (int)length, pack);
    memcpy(language, lang, count);
    vox_device = device ? device - 1 : WAVE_MAPPER;
    vox_parent = parent;
    return 1;
}

tinyasr_models *vox_load(void) {
    tinyasr_models *model = tinyasr_load_file(model_path, ".local/silero_vad.onnx", NULL, 0);
    if (model) tinyasr_set_threads(model, 4);
    return model;
}

extern const char *vox_context(void);
tinyasr_file *vox_begin(tinyasr_models *model) {
    tinyasr_file *file=tinyasr_file_new(model, language, 0, NULL, 0);
    const char *terms=vox_context();
    if (file && terms && *terms) tinyasr_file_set_context(file,terms,NULL,NULL,0);
    return file;
}

void vox_push(tinyasr_file *file, const unsigned char *bytes, size_t n) {
    float samples[4096];
    while (n >= 2) {
        size_t count = n / 2 > 4096 ? 4096 : n / 2;
        for (size_t i = 0; i < count; i++) {
            int16_t sample;
            memcpy(&sample, bytes + 2*i, 2);
            samples[i] = sample / 32768.0f;
        }
        tinyasr_file_push(file, samples, count);
        bytes += count * 2;
        n -= count * 2;
    }
}

// Copy JSON before the next call invalidates the engine-owned string.
int vox_next(tinyasr_file *file, unsigned char *dst, size_t capacity) {
    const char *json = tinyasr_file_next(file);
    if (!json) return 0;
    size_t n = strlen(json);
    if (n > capacity) return -1;
    memcpy(dst, json, n);
    return (int)n;
}

int vox_key(void) {
    int key = _getch();
    if (key == 0 || key == 224) { _getch(); return 0; }
    return key;
}

// Synchronous, single-session console capture. No callback can outlive the buffer.
int vox_capture(unsigned char *pcm, size_t capacity, unsigned int device) {
    WAVEFORMATEX fmt = { WAVE_FORMAT_PCM, 1, 16000, 32000, 2, 16, 0 };
    HWAVEIN input;
    if (waveInOpen(&input, device, &fmt, 0, 0, CALLBACK_NULL)) return -1;
    WAVEHDR header = {0};
    header.lpData = (char *)pcm;
    header.dwBufferLength = (DWORD)capacity;
    int result = -1;
    if (waveInPrepareHeader(input, &header, sizeof header)) goto close_input;
    if (waveInAddBuffer(input, &header, sizeof header)) goto unprepare;
    if (!waveInStart(input)) {
        int cancel = 0;
        ULONGLONG deadline = GetTickCount64() + capacity / 32 + 1000;
        while (!(header.dwFlags & WHDR_DONE) && GetTickCount64() < deadline) {
            if (_kbhit()) {
                int key = vox_key();
                if (key == 27) { cancel = 1; break; }
                if (key == 13) break;
            }
            Sleep(10);
        }
        result = cancel ? -2 : 0;
    }
    if (waveInReset(input)) result = -1;
    if (!result) result = (int)header.dwBytesRecorded;
unprepare:
    if (waveInUnprepareHeader(input, &header, sizeof header)) result = -1;
close_input:
    if (waveInClose(input)) result = -1;
    return result;
}
