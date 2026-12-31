// Separate QA build only. No WinMM capture and no input injection.
#define NOMINMAX
#define VOX_FIXTURE
#define UNICODE
#include <windows.h>
#include <algorithm>
#include <fstream>
#include "../native/microphone.h"
#ifdef VOX_KEY_TEST
static bool keys[256];
static int spaceChecks,attempts;
static SHORT mockKey(int key){
    if(key==VK_SPACE)++spaceChecks;
    return keys[key] ? (SHORT)0x8000 : 0;
}
#define GetAsyncKeyState mockKey
static RAWINPUT rawKey{};
static bool rawBound=false,rawAvailable=true;
static BOOL mockRegister(PCRAWINPUTDEVICE devices,UINT,UINT){
    rawBound=rawAvailable && devices->dwFlags==RIDEV_INPUTSINK;
    return rawAvailable;
}
static UINT mockInput(HRAWINPUT,UINT,LPVOID dst,PUINT,UINT){
    memcpy(dst,&rawKey,sizeof(rawKey));
    return sizeof(rawKey);
}
#define RegisterRawInputDevices mockRegister
#define GetRawInputData mockInput
#else
// The WAV worker has no physical hotkey. Exercise the polling fallback.
#define RegisterRawInputDevices(...) FALSE
#endif
#include "../native/target.h"

struct Fixture {
    static constexpr DWORD capacity=VoxCapture::capacity;
    ULONGLONG lastData=0;
    std::vector<short> pcm;
    int peaks[16]{};
    bool start(UINT){
        lastData=GetTickCount64();
        pcm.clear();
        return true;
    }
    bool collect(bool){
        lastData=GetTickCount64();
        peaks[15]=((lastData/100)%2)?500:12000;
        return true;
    }
    bool stop(bool keep){
        if(!keep) return true;
        std::ifstream f("fixture.wav",std::ios::binary);
        if(!f) return false;
        std::vector<char> b((std::istreambuf_iterator<char>(f)),{});
        for(size_t off=12;off+8<=b.size();){
            unsigned n;
            memcpy(&n,b.data()+off+4,4);
            if(n>b.size()-off-8 || n>capacity*2) return false;
            if(!memcmp(b.data()+off,"data",4)){
                pcm.resize(n/2);
                memcpy(pcm.data(),b.data()+off+8,pcm.size()*2);
                return true;
            }
            off+=8+n+(n&1);
        }
        return false;
    }
};
#ifdef VOX_KEY_TEST
static HWND fixtureWindow=(HWND)1;
#define GetForegroundWindow() fixtureWindow
static bool noExternalInput(const std::wstring& text){
    if(text.empty())return false;
    ++attempts;
    return true;
}
#else
static bool noExternalInput(const std::wstring&){return false;}
#endif
// Scripted cancellation goes through WM_HOTKEY. Never reserve the user's Esc.
static BOOL fixtureBind(HWND w,int id,UINT mods,UINT vk){
    return vk==VK_ESCAPE ? TRUE : RegisterHotKey(w,id,mods,vk);
}
#define RegisterHotKey fixtureBind
#define VoxCapture Fixture
#define insertText noExternalInput
#include "../native/desktop.cpp"
