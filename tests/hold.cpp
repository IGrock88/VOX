// Exercise release logic without watching physical keys or opening a device.
#define VOX_KEY_TEST
#include "fixture.cpp"
#include <cassert>
#include <cstdio>
extern "C" { unsigned vox_parent=0, vox_hold=1, vox_device=WAVE_MAPPER; }
int main(){
    _set_error_mode(_OUT_TO_STDERR);
    app.panel.hwnd=CreateWindowW(L"STATIC",L"Vox QA",WS_POPUP,0,0,0,0,nullptr,nullptr,nullptr,nullptr);
    app.audio=CreateEventW(nullptr,FALSE,FALSE,nullptr);
    app.requested=0x320;
    const int modifiers[]={VK_LCONTROL,VK_RCONTROL,VK_LMENU,VK_RMENU,VK_LSHIFT,VK_RSHIFT,VK_LWIN,VK_RWIN};
    for(int mask=0;mask<256;++mask){
        for(int i=0;i<8;++i)keys[modifiers[i]]=(mask&(1<<i))!=0;
        std::vector<INPUT> events(1);
        events[0].ki.dwFlags=KEYEVENTF_UNICODE;
        releaseModifiers(events);
        // A physical release can occur after sampling, before SendInput.
        for(int released=mask;;released=(released-1)&mask){
            int down=mask & ~released,chars=0;
            for(auto& input:events){
                auto& k=input.ki;
                for(int i=0;i<8;++i)if(k.wVk==modifiers[i]){
                    assert(k.dwFlags&KEYEVENTF_KEYUP);
                    down &= ~(1<<i);
                }
                if(k.dwFlags&KEYEVENTF_UNICODE){assert(!down);++chars;}
            }
            assert(chars==1 && !down);
            if(!released)break;
        }
    }
    for(int key:modifiers)keys[key]=false;
    puts("OK: 6561 modifier press/release combinations, no synthetic modifier down");
    app.phase=Phase::recording;
    proc(app.panel.hwnd,WM_HOTKEY,Toggle,0);
    assert(app.phase==Phase::recording);
    keys[VK_SPACE]=true;app.tick();
    assert(app.phase==Phase::recording && checkedKey==VK_SPACE);
    keys[VK_SPACE]=false;app.tick();
    assert(app.phase==Phase::decoding && WaitForSingleObject(app.audio,0)==WAIT_OBJECT_0);
    app.tick();
    assert(WaitForSingleObject(app.audio,0)==WAIT_TIMEOUT);
    app.phase=Phase::recording;keys[VK_SPACE]=true;
    app.cancel();keys[VK_SPACE]=false;app.tick();
    assert(app.phase==Phase::idle && WaitForSingleObject(app.audio,0)==WAIT_TIMEOUT);
    app.phase=Phase::recording;app.testing=true;app.tick();
    assert(app.phase==Phase::recording);
    app.testing=false;vox_hold=0;app.tick();
    assert(app.phase==Phase::recording);
    proc(app.panel.hwnd,WM_HOTKEY,Toggle,0);
    assert(app.phase==Phase::decoding);
    keys[VK_LCONTROL]=keys[VK_LMENU]=true;
    app.receive({"QA",2,0});
    app.tick();
    assert(app.phase==Phase::idle && attempts==1 && app.notice.empty());
    keys[VK_LCONTROL]=keys[VK_LMENU]=false;
    app.tick();
    assert(attempts==1);
    for(int scenario=0;scenario<3;++scenario){
        app.phase=Phase::decoding;
        keys[VK_LMENU]=true;
        app.receive({"QA",2,0});
        if(scenario==0)app.cancel();
        if(scenario==1)fixtureWindow=(HWND)2;
        app.tick();
        assert(app.phase==Phase::idle && attempts==scenario+1);
        assert(app.last.empty()==(scenario==0));
    }
    puts("OK: immediate delivery with modifiers down, cancel, window switch, recovery");
    CloseHandle(app.audio);
    DestroyWindow(app.panel.hwnd);
    puts("OK: hold, modifier-independent release, single completion, escape, test and toggle");
}
