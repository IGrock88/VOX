#pragma once
#include <mmsystem.h>
#include <vector>

struct VoxCapture {
    static constexpr DWORD capacity = 10 * 60 * 16000;
    static constexpr int frames = 640;
    HWAVEIN handle{};
    WAVEHDR headers[8]{};
    short buffers[8][frames]{};
    std::vector<short> pcm;
    int peaks[16]{};
    ULONGLONG lastData{};

    bool start(UINT device = WAVE_MAPPER) {
        pcm.clear();
        pcm.reserve(4 * 16000);
        ZeroMemory(peaks, sizeof(peaks));
        WAVEFORMATEX format = {WAVE_FORMAT_PCM,1,16000,32000,2,16,0};
        if (waveInOpen(&handle,device,&format,0,0,CALLBACK_NULL)) return false;
        for (int i=0; i<8; ++i) {
            auto &h = headers[i];
            h = {};
            h.lpData = reinterpret_cast<char*>(buffers[i]);
            h.dwBufferLength = sizeof(buffers[i]);
            if (waveInPrepareHeader(handle,&h,sizeof(h)) || waveInAddBuffer(handle,&h,sizeof(h))) {
                stop(false);
                return false;
            }
        }
        lastData = GetTickCount64();
        if (!waveInStart(handle)) return true;
        stop(false);
        return false;
    }

    // Consume in queue order, including the final partial buffer after reset.
    unsigned head = 0;
    bool collect(bool recycle) {
        for (int i=0; i<8; ++i) {
            WAVEHDR &h = headers[head];
            if (!(h.dwFlags & WHDR_DONE)) break;
            short *samples = buffers[head];
            size_t n = std::min((size_t)h.dwBytesRecorded / 2, capacity - pcm.size());
            if (n) {
                pcm.insert(pcm.end(),samples,samples+n);
                int peak = 0;
                for (size_t j=0;j<n;j++) peak = std::max(peak,abs((int)samples[j]));
                memmove(peaks,peaks+1,sizeof(peaks)-sizeof(int));
                peaks[15] = peak;
                lastData = GetTickCount64();
            }
            head = (head+1)%8;
            if (recycle && waveInAddBuffer(handle,&h,sizeof(h))) return false;
        }
        return true;
    }

    bool stop(bool keep) {
        if (!handle) return true;
        bool ok = !waveInReset(handle);
        if (ok && keep) collect(false);
        for (auto &h : headers)
            if ((h.dwFlags & WHDR_PREPARED) && waveInUnprepareHeader(handle,&h,sizeof(h))) ok = false;
        if (waveInClose(handle)) ok = false;
        handle = nullptr;
        head = 0;
        if (!keep || !ok) pcm.clear();
        return ok;
    }
};
