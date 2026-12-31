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
    keys[VK_CONTROL]=keys[VK_MENU]=true;
    for(int hz:{0,50,1000}){
        std::vector<short> source(16000),filtered(source.size());
        for(int i=0;i<16000;i++)source[i]=(short)(10000*sin(6.2831853*hz*i/16000));
        auto dst=reinterpret_cast<unsigned char*>(filtered.data());
        copyAudio(dst,source.data(),source.size(),false);
        assert(source==filtered);
        copyAudio(dst,source.data(),source.size(),true);
        double energy=0;
        for(short v:filtered)energy+=double(v)*v;
        double rms=sqrt(energy/filtered.size());
        assert(hz==0 ? rms==0 : hz==50 ? rms<3500 : rms>6800);
    }
    puts("OK: silence, rumble attenuation, speech band and exact bypass");
    assert(vox_audio_bytes()==600*16000*2);
    app.phase=Phase::recording;
    keys[VK_SPACE]=true;
    app.mic.pcm.resize(120*16000);
    app.tick();
    assert(app.phase==Phase::recording);
    app.mic.pcm.resize(600*16000);
    app.tick();
    assert(app.phase==Phase::decoding && WaitForSingleObject(app.audio,0)==WAIT_OBJECT_0);
    app.tick();
    assert(WaitForSingleObject(app.audio,0)==WAIT_TIMEOUT);
    puts("OK: continues past two minutes, one decode at ten minutes");
    PauseDetector detector;
    std::vector<short> pcm(32000,0);
    assert(!detector.finished(pcm,1000));
    pcm.insert(pcm.end(),3200,1200);
    pcm.insert(pcm.end(),15680,0);
    assert(!detector.finished(pcm,1000));
    pcm.insert(pcm.end(),3200,1200);
    pcm.insert(pcm.end(),16000,0);
    assert(detector.finished(pcm,1000));
    assert(!PauseDetector{}.finished(pcm,0));
    auto terms=L"Vox\nchrome.exe=OpenSpec\ncode.exe=Blood";
    assert(termsFor(terms,L"CHROME.EXE")=="Vox OpenSpec ");
    assert(termsFor(terms,L"code.exe")=="Vox Blood ");
    assert(termsFor(terms,L"")=="Vox ");
    puts("OK: pause after speech, silence, reset, disabled, exe dictionaries");
    app.pauseMs=1000;
    app.mic.pcm=pcm;
    app.phase=Phase::recording;
    keys[VK_SPACE]=true;
    app.tick();
    assert(app.phase==Phase::recording);
    vox_hold=0;
    app.testing=true;
    app.tick();
    assert(app.phase==Phase::recording);
    app.testing=false;
    app.tick();
    assert(app.phase==Phase::decoding && WaitForSingleObject(app.audio,0)==WAIT_OBJECT_0);
    app.tick();
    assert(WaitForSingleObject(app.audio,0)==WAIT_TIMEOUT);
    app.pauseMs=0;
    vox_hold=1;
    keys[VK_SPACE]=false;
    puts("OK: auto-stop once, hold and sample bypass");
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
    spaceChecks=0;keys[VK_SPACE]=true;app.tick();
    assert(app.phase==Phase::recording && spaceChecks==1);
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
    // A release between polls is invisible to GetAsyncKeyState.
    vox_hold=1;
    keys[VK_LMENU]=false;
    auto keyEvent=[](USHORT key,USHORT flags){
        rawKey.header.dwType=RIM_TYPEKEYBOARD;
        rawKey.data.keyboard.VKey=key;
        rawKey.data.keyboard.Flags=flags;
        proc(app.panel.hwnd,WM_INPUT,RIM_INPUTSINK,1);
    };
    ResetEvent(app.audio);
    int chord[]={VK_CONTROL,VK_MENU,VK_SPACE};
    do {
        keys[VK_CONTROL]=keys[VK_MENU]=keys[VK_SPACE]=true;
        proc(app.panel.hwnd,WM_HOTKEY,Toggle,0);
        assert(app.phase==Phase::recording && rawBound);
        keyEvent(VK_SHIFT,RI_KEY_BREAK);
        keyEvent(VK_SPACE,RI_KEY_MAKE);
        proc(app.panel.hwnd,WM_HOTKEY,Toggle,0);
        app.tick();
        assert(app.phase==Phase::recording);
        keyEvent(chord[0],RI_KEY_BREAK);
        assert(app.phase==Phase::decoding && !rawBound);
        assert(WaitForSingleObject(app.audio,0)==WAIT_OBJECT_0);
        keyEvent(chord[1],RI_KEY_BREAK);
        keyEvent(chord[2],RI_KEY_BREAK);
        app.tick();
        assert(WaitForSingleObject(app.audio,0)==WAIT_TIMEOUT);
        app.receive({"",0,0});
        proc(app.panel.hwnd,WM_HOTKEY,Toggle,0);
        keys[chord[0]]=false;
        app.tick();
        assert(app.phase==Phase::decoding && WaitForSingleObject(app.audio,0)==WAIT_OBJECT_0);
        app.receive({"",0,0});
    } while(std::next_permutation(chord,chord+3));
    keys[VK_CONTROL]=keys[VK_MENU]=keys[VK_SPACE]=true;
    puts("OK: all six release orders, first raw break or poll stops exactly once");
    proc(app.panel.hwnd,WM_HOTKEY,Toggle,0);
    assert(rawBound);
    proc(app.panel.hwnd,WM_HOTKEY,Cancel,0);
    keyEvent(VK_SPACE,RI_KEY_BREAK);
    assert(!rawBound && app.phase==Phase::idle);
    proc(app.panel.hwnd,WM_HOTKEY,Toggle,0);
    keys[VK_SPACE]=false;
    app.tick();
    assert(!rawBound && app.phase==Phase::decoding && WaitForSingleObject(app.audio,0)==WAIT_OBJECT_0);
    app.receive({"",0,0});
    app.toggle(true);
    keyEvent(VK_SPACE,RI_KEY_BREAK);
    assert(!rawBound && app.phase==Phase::recording);
    app.cancel();
    vox_hold=0;
    do {
        keys[VK_CONTROL]=keys[VK_MENU]=keys[VK_SPACE]=true;
        proc(app.panel.hwnd,WM_HOTKEY,Toggle,0);
        for(int key:chord){
            keys[key]=false;
            keyEvent(key,RI_KEY_BREAK);
            app.tick();
            assert(!rawBound && app.phase==Phase::recording);
            assert(WaitForSingleObject(app.audio,0)==WAIT_TIMEOUT);
        }
        proc(app.panel.hwnd,WM_HOTKEY,Toggle,0);
        assert(app.phase==Phase::decoding && WaitForSingleObject(app.audio,0)==WAIT_OBJECT_0);
        app.receive({"",0,0});
    } while(std::next_permutation(chord,chord+3));
    puts("OK: toggle ignores all six release orders until second hotkey");
    vox_hold=1;
    keys[VK_CONTROL]=keys[VK_MENU]=false;
    keys[VK_SPACE]=true;
    app.requested=VK_SPACE;
    proc(app.panel.hwnd,WM_HOTKEY,Toggle,0);
    keyEvent(VK_CONTROL,RI_KEY_BREAK);app.tick();
    assert(app.phase==Phase::recording);
    app.cancel();
    app.requested=0x320;
    puts("OK: unrelated modifier ignored for single-key hold");
    rawAvailable=false;
    proc(app.panel.hwnd,WM_HOTKEY,Toggle,0);
    keys[VK_SPACE]=false;
    app.tick();app.tick();
    assert(app.phase==Phase::decoding && WaitForSingleObject(app.audio,0)==WAIT_OBJECT_0);
    app.receive({"",0,0});
    assert(!rawBound);
    puts("OK: missed release, repeat, cancellation, duplicate key-up, polling fallback");
    app.noticeOnly=true;
    for(unsigned mode:{0u,1u}){
        vox_hold=mode;
        english=mode==1;
        auto focus=GetForegroundWindow();
        proc(app.panel.hwnd,WM_HOTKEY,Toggle,0);
        assert(app.phase==Phase::idle && !app.active && !rawBound);
        assert(app.notice.find(english?L"Install a language pack":L"Установите языковой пакет")!=std::wstring::npos);
        assert(WaitForSingleObject(app.audio,0)==WAIT_TIMEOUT);
        assert(IsWindowVisible(app.panel.hwnd) && GetForegroundWindow()==focus);
        app.until=1;
        app.tick();
        assert(!IsWindowVisible(app.panel.hwnd));
    }
    puts("OK: missing pack notice, both languages, no recording or focus change");
    CloseHandle(app.audio);
    DestroyWindow(app.panel.hwnd);
    puts("OK: hold, first key release, single completion, escape, test and toggle");
}
