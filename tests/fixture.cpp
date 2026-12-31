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
static int checkedKey,attempts;
static SHORT mockKey(int key){
    checkedKey=key;
    return keys[key] ? (SHORT)0x8000 : 0;
}
#define GetAsyncKeyState mockKey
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
#define VoxCapture Fixture
#define insertText noExternalInput
#include "../native/desktop.cpp"
