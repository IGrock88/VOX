#define NOMINMAX

#define UNICODE
#include <windows.h>
#include <algorithm>
#include <atomic>
#include "target.h"
#include "paste.h"
#include "microphone.h"
#include "overlay.h"
#include "inputs.h"
#include "tools.h"
#include "noise.h"

// One UI thread owns all HWNDs, COM objects and WinMM buffers. Blood runs
// inference on the caller thread. No new capture until that result is consumed.
enum class Phase { idle, recording, decoding, settling, cancelled };
enum { Toggle = 1, Cancel, Copy, Quit };

struct Result { const char *bytes; size_t size; int error; };

extern "C" unsigned vox_parent, vox_device, vox_hold;
static HANDLE owner;
// Only the window thread reads or changes the presentation language.
static bool english=false;
static const wchar_t* localized(const wchar_t* en,const wchar_t* ru){
    return english ? en : ru;
}
static void emitEvent(const std::string &line) {
    if (!vox_parent) return;
    std::string msg=line+"\n";
    DWORD written;
    WriteFile(GetStdHandle(STD_OUTPUT_HANDLE),msg.data(),(DWORD)msg.size(),&written,nullptr);
}

// Only fixed event names and numeric timing metadata cross the diagnostic channel.
static std::atomic<bool> diagnostics{false};
template<size_t N>
static void traceEvent(uint64_t session,const char (&name)[N],ULONGLONG ms=0){
    if(!diagnostics.load()) return;
    SYSTEMTIME t;
    GetLocalTime(&t);
    char line[192];
    sprintf_s(line,"diag %04u-%02u-%02u %02u:%02u:%02u.%03u pid=%lu session=%llu %s ms=%llu",
        t.wYear,t.wMonth,t.wDay,t.wHour,t.wMinute,t.wSecond,t.wMilliseconds,
        GetCurrentProcessId(),(unsigned long long)session,name,ms);
    emitEvent(line);
}

static char command() {
    HANDLE in=GetStdHandle(STD_INPUT_HANDLE);
    DWORD available,read;
    char c=0;
    if (PeekNamedPipe(in,nullptr,0,nullptr,&available,nullptr) && available)
        ReadFile(in,&c,1,&read,nullptr);
    return c;
}

extern "C" int vox_meter() {
    if (GetFileType(GetStdHandle(STD_INPUT_HANDLE))!=FILE_TYPE_PIPE ||
        GetFileType(GetStdHandle(STD_OUTPUT_HANDLE))!=FILE_TYPE_PIPE) return 1;
    VoxCapture mic;
    if (!mic.start(Inputs::selected())) return 2;
    ULONGLONG end=GetTickCount64()+10000;
    int code=0;
    while (GetTickCount64()<end && !command()) {
        Sleep(45);
        if (!mic.collect(true) || GetTickCount64()-mic.lastData>2000) {code=2;break;}
        mic.pcm.clear();
        auto line=std::to_string(mic.peaks[15])+"\n";
        DWORD n;
        if (!WriteFile(GetStdHandle(STD_OUTPUT_HANDLE),line.data(),(DWORD)line.size(),&n,nullptr)) break;
    }
    mic.stop(false);
    return code;
}

struct Session {
    PauseDetector pause;
    unsigned pauseMs=0;
    std::wstring dictionary;
    std::string context;
    Overlay panel;
    PasteBuffer buffer;
    bool paste=false,keep=false;
    VoxCapture mic;
    std::wstring last, notice;
    std::string original;
    Phase phase = Phase::idle;
    ULONGLONG until{};
    HANDLE ready{}, audio{}, decoded{}, thread{}, changed{};
    std::atomic<uint64_t> active{0};
    uint64_t serial=0;
    std::string completed;
    int decodeError{};
    unsigned requested{}, fallback{};
    int registration{};
    bool quit{}, testing{}, learning{}, noticeOnly{};

    bool watchingRelease=false;

    ULONGLONG releasedAt=0,nextReport=0;

    static unsigned modifierFlag(USHORT vk){
        switch(vk){
            case VK_CONTROL: case VK_LCONTROL: case VK_RCONTROL: return MOD_CONTROL;
            case VK_MENU: case VK_LMENU: case VK_RMENU: return MOD_ALT;
            case VK_SHIFT: case VK_LSHIFT: case VK_RSHIFT: return MOD_SHIFT;
            case VK_LWIN: case VK_RWIN: return MOD_WIN;
            default: return 0;
        }
    }

    void finishHold() {
        releasedAt=GetTickCount64();
        nextReport=releasedAt+250;
        toggle();
    }

    void watchRelease() {
        if(!vox_hold || testing) return;
        // Observe only during a hold. Keep normal keyboard delivery intact.
        RAWINPUTDEVICE keyboard{1,6,RIDEV_INPUTSINK,panel.hwnd};
        watchingRelease=RegisterRawInputDevices(&keyboard,1,sizeof(keyboard))!=FALSE;
    }

    void stopWatching() {
        if(!watchingRelease) return;
        RAWINPUTDEVICE keyboard{1,6,RIDEV_REMOVE,nullptr};
        RegisterRawInputDevices(&keyboard,1,sizeof(keyboard));
        watchingRelease=false;
    }

    void rawInput(HRAWINPUT handle) {
        if(!watchingRelease || phase!=Phase::recording) return;
        RAWINPUT input{};
        UINT bytes=sizeof(input);
        if(GetRawInputData(handle,RID_INPUT,&input,&bytes,sizeof(RAWINPUTHEADER))==UINT(-1)
           || input.header.dwType!=RIM_TYPEKEYBOARD) return;
        const auto& key=input.data.keyboard;
        if(!(key.Flags & RI_KEY_BREAK)) return;
        if(key.VKey==(requested & 255))
            traceEvent(serial,"key_up_raw",GetTickCount()-(DWORD)GetMessageTime());
        else if(modifierFlag(key.VKey) & (requested>>8))
            traceEvent(serial,"modifier_up",GetTickCount()-(DWORD)GetMessageTime());
        else return;
        finishHold();
    }

    bool released() {
        if(!vox_hold || testing) return false;
        auto down=[](int key){return (GetAsyncKeyState(key)&0x8000)!=0;};
        const unsigned mods=requested>>8;
        return !down(requested & 255)
            || ((mods & MOD_CONTROL) && !down(VK_CONTROL))
            || ((mods & MOD_ALT) && !down(VK_MENU))
            || ((mods & MOD_SHIFT) && !down(VK_SHIFT))
            || ((mods & MOD_WIN) && !down(VK_LWIN) && !down(VK_RWIN));
    }

    void showNotice(unsigned duration){
        panel.position(notice.c_str());
        until=GetTickCount64()+duration;
        InvalidateRect(panel.hwnd,nullptr,FALSE);
    }

    void resultNotice(char code) {
        if (phase!=Phase::idle || last.empty()) return;
        if (code=='H') notice=localized(L"✓ Text available in the tray and history",L"✓ Распознано · Текст доступен в трее и истории");
        else if (code=='N') notice=localized(L"✓ Text available in the tray",L"✓ Распознано · Текст доступен в трее");
        else if (code=='F') notice=localized(L"Paste failed · Copy from tray",L"Вставка не удалась · Скопируйте из трея");
        else return;
        showNotice(code=='F'?3300:2000);
    }

    void idle(const wchar_t *message = L"") {
        stopWatching();
        UnregisterHotKey(panel.hwnd,Cancel);
        phase = Phase::idle;
        notice = message;
        testing=false;
        std::vector<short>().swap(mic.pcm);
        if(active) traceEvent(serial,"idle");
        active=0;
        if(changed) SetEvent(changed);
        emitEvent("idle");
        until = GetTickCount64()+3300;
        if (notice.empty()) ShowWindow(panel.hwnd,SW_HIDE);
        else { panel.position(notice.c_str()); InvalidateRect(panel.hwnd,nullptr,FALSE); }
    }

    void cancel() {
        if (phase == Phase::idle) return;
        traceEvent(serial,"cancel");
        last.clear();
        if (phase == Phase::recording) mic.stop(false);
        if (phase == Phase::decoding || phase == Phase::cancelled) {
            phase = Phase::cancelled;
            ShowWindow(panel.hwnd,SW_HIDE);
            UnregisterHotKey(panel.hwnd,Cancel);
        } else idle();
    }

    void toggle(bool test=false) {
        if (learning || (phase!=Phase::idle && test!=testing)) return;
        if(noticeOnly){
            notice=localized(L"Install a language pack in Vox → Languages",
                             L"Установите языковой пакет в Vox → Яз. пакеты");
            showNotice(3300);
            traceEvent(0,"missing_pack");
            return;
        }
        if (phase == Phase::recording) {
            stopWatching();
            if (!mic.stop(true)) {
                traceEvent(serial,"stop_error");
                return idle(localized(L"Microphone error",L"Ошибка микрофона"));
            }
            traceEvent(serial,"mic_stopped",releasedAt ? GetTickCount64()-releasedAt : 0);
            phase = Phase::decoding;
            emitEvent("decode");
            SetEvent(audio);
        } else if (phase == Phase::idle) {
            if (!RegisterHotKey(panel.hwnd,Cancel,MOD_NOREPEAT,VK_ESCAPE))
                return idle(localized(L"Esc is in use",L"Клавиша Esc занята"));
            last.clear();
            testing=test;
            ++serial;
            releasedAt=0;
            nextReport=GetTickCount64()+1000;
            if(test) traceEvent(serial,"test_start");
            else if(vox_hold) traceEvent(serial,"hold_start");
            else traceEvent(serial,"toggle_start");
            watchRelease();
            if(vox_hold && !test && !watchingRelease) traceEvent(serial,"poll_only");
            pause={};
            context=dictionary.empty() ? "" : termsFor(dictionary,activeExe());
            if (!mic.start(vox_parent ? Inputs::selected() : vox_device)) return idle(localized(L"Microphone unavailable",L"Микрофон недоступен"));
            phase = Phase::recording;
            traceEvent(serial,"mic_started");
            active=serial;
            if(changed) SetEvent(changed);
            emitEvent(test ? "test" : "record");
            panel.position();
        }
        InvalidateRect(panel.hwnd,nullptr,FALSE);
    }

    void receive(const Result &result) {
        if (phase == Phase::cancelled) return idle();
        if (phase != Phase::decoding) return;
        if (result.error) return idle(localized(L"Transcription failed",L"Ошибка распознавания"));
        if (!result.size) return idle(localized(L"No speech detected",L"Речь не обнаружена"));
        // Blood separates the optional original from formatted text with a tab.
        // Avoid CR/LF inside the single-line pipe protocol.
        std::string text(result.bytes,result.size);
        auto sep=text.find('\t');
        original.clear();
        if (sep!=std::string::npos) {
            original=text.substr(0,sep);
            text.erase(0,sep+1);
        }
        if (testing) {
            std::replace(text.begin(),text.end(),'\n','\x1e');
            emitEvent("sample "+text);
            return idle();
        }
        int n = MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,text.data(),(int)text.size(),nullptr,0);
        if (!n) return idle(localized(L"Text conversion failed",L"Ошибка текста"));
        last.resize(n);
        MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,text.data(),(int)text.size(),last.data(),n);
        phase = Phase::settling;
    }

    static HWND focusedControl(HWND window) {
        GUITHREADINFO gui{sizeof(gui)};
        DWORD tid=GetWindowThreadProcessId(window,nullptr);
        if (!tid || !GetGUIThreadInfo(tid,&gui) || !gui.hwndFocus) return nullptr;
        return gui.hwndFocus==window || IsChild(window,gui.hwndFocus) ? gui.hwndFocus : nullptr;
    }

    static bool acceptsPaste(HWND control) {
        wchar_t name[128]{};
        if (!control || !GetClassNameW(control,name,128)) return false;
        for (auto known : {L"Edit",L"RichEdit",L"RichEdit20A",L"RichEdit20W",
                           L"RichEdit50W",L"Scintilla"})
            if (!_wcsicmp(name,known)) return true;
        return false;
    }

    bool pasteOnce() {
        HWND window=GetForegroundWindow();
        if (!window || !buffer.current()) return false;
        HWND control=focusedControl(window);
        if (acceptsPaste(control)) {
            // Give clipboard listeners a turn before a synchronous paste.
            Sleep(5);
            // A timeout is ambiguous. Never issue a second insertion.
            DWORD_PTR result=0;
            return GetForegroundWindow()==window && focusedControl(window)==control &&
                buffer.current() && SendMessageTimeoutW(control,WM_PASTE,0,0,
                    SMTO_ABORTIFHUNG|SMTO_BLOCK|SMTO_ERRORONEXIT,250,&result)!=0;
        }
        auto events=pasteKeys();
        return buffer.current() && GetForegroundWindow() &&
            SendInput((UINT)events.size(),events.data(),sizeof(INPUT))==events.size();
    }

    bool deliver() {
        // A registered Ctrl+V would intercept our own paste and start another recording.
        unsigned active=registration==2 ? fallback : requested;
        if (!GetForegroundWindow() || last.empty() || last.size()>32000) return false;
        if (!paste || active==((MOD_CONTROL<<8)|'V') || !buffer.stage(panel.hwnd,last,keep)) {
            auto singleLine=last;
            std::replace(singleLine.begin(),singleLine.end(),L'\n',L' ');
            return insertText(singleLine);
        }
        bool sent=pasteOnce();
        buffer.finish(sent,keep);
        return sent;
    }

    void tick() {
        if (!buffer.restore(GetTickCount64())) emitEvent("restore-failed");
        if (owner && WaitForSingleObject(owner,0)!=WAIT_TIMEOUT) { quit=true; return; }
        if (vox_parent) {
            char c=command();
            if (c=='E' || c=='U') english=c=='E';
            if (c=='L') { diagnostics=true; traceEvent(active.load(),"enabled"); }
            if (c=='D') diagnostics=false;
            if (c=='H' || c=='N' || c=='F') resultNotice(c);
            if (c=='P' && phase==Phase::idle && !learning) {
                learning=UnregisterHotKey(panel.hwnd,Toggle)!=0;
            }
            if (c=='R' && learning) {
                learning=false;
                if (!bind(requested)) emitEvent("conflict");
            }
            if (c=='T') toggle(true);
            if (c=='X' && testing) cancel();
        }
        if (decoded && WaitForSingleObject(decoded,0)==WAIT_OBJECT_0) {
            receive({completed.data(),completed.size(),decodeError});
            completed.clear();
            if (phase!=Phase::settling) return;
        }
        auto now = GetTickCount64();
        if (phase == Phase::idle) {
            if (until && now>=until) { ShowWindow(panel.hwnd,SW_HIDE); until=0; }
            return;
        }
        if (phase == Phase::cancelled) return;
        if(diagnostics && now>=nextReport){
            if(phase==Phase::recording && vox_hold && !testing) traceEvent(serial,"still_recording");
            if(phase==Phase::decoding && releasedAt) traceEvent(serial,"pending_after_release",now-releasedAt);
            nextReport=now+1000;
        }
        if (phase == Phase::recording) {
            if (!mic.collect(true) || GetTickCount64()-mic.lastData > 2000) {
                mic.stop(false);
                return idle(localized(L"Microphone unavailable",L"Микрофон недоступен"));
            }
            if (testing) emitEvent("level "+std::to_string(mic.peaks[15]));
            bool silent=!vox_hold && !testing && pause.finished(mic.pcm,pauseMs);
            if(released()){
                traceEvent(serial,"key_up_poll");
                finishHold();
            } else if(silent || mic.pcm.size() >= VoxCapture::capacity) toggle(testing);
        }
        if (phase == Phase::settling) {
            bool sent = deliver();
            if(sent) traceEvent(serial,"sent");
            else traceEvent(serial,"manual");
            if (vox_parent) {
                int n=WideCharToMultiByte(CP_UTF8,0,last.data(),(int)last.size(),nullptr,0,nullptr,nullptr);
                std::string utf8(n,0);
                WideCharToMultiByte(CP_UTF8,0,last.data(),(int)last.size(),utf8.data(),n,nullptr,nullptr);
                std::replace(utf8.begin(),utf8.end(),'\n','\x1e');
                emitEvent(std::string(sent ? "sent " : "manual ")+std::to_string(mic.pcm.size()/16)+" "+
                          (original.empty()?utf8:original+"\t"+utf8));
                original.clear();
            }
            return idle(sent || vox_parent ? L"" : localized(L"Vox in tray → Copy",L"Vox в трее → Скопировать"));
        }
        InvalidateRect(panel.hwnd,nullptr,FALSE);
    }

    void paint() {
        if (phase == Phase::recording) {
            unsigned seconds = (unsigned)mic.pcm.size()/16000;
            wchar_t label[40];
            swprintf_s(label,localized(L"Recording    %02u:%02u",L"Запись    %02u:%02u"),seconds/60,seconds%60);
            panel.paint(label,mic.peaks,false);
        } else if (phase == Phase::idle) panel.paint(notice.c_str(),nullptr,false);
        else panel.paint(localized(L"Transcribing…",L"Распознавание…"),nullptr,true);
    }

    void menu() {
        HMENU menu = CreatePopupMenu();
        AppendMenuW(menu,MF_STRING | (last.empty() || phase!=Phase::idle ? MF_GRAYED:0),
                    Copy,localized(L"Copy text",L"Скопировать текст"));
        AppendMenuW(menu,MF_STRING,Quit,localized(L"Quit Vox",L"Выйти из Vox"));
        POINT p; GetCursorPos(&p);
        SetForegroundWindow(panel.hwnd);
        auto command = TrackPopupMenu(menu,TPM_RETURNCMD|TPM_RIGHTBUTTON,p.x,p.y,0,panel.hwnd,nullptr);
        DestroyMenu(menu);
        PostMessageW(panel.hwnd,WM_NULL,0,0);
        if (command==Quit) quit=true;
        if (command==Copy && phase==Phase::idle)
            idle(copyText(panel.hwnd,last) ? localized(L"Text copied",L"Текст скопирован") : localized(L"Clipboard busy",L"Буфер обмена занят"));
    }

    bool bind(unsigned key) {
        return key && RegisterHotKey(panel.hwnd,Toggle,MOD_NOREPEAT|(key>>8),key&255);
    }
};
static Session app;

extern "C" const char* vox_context(){
    static const auto cli=termsFor(toolSetting(L"VOX_TERMS"),L"");
    return vox_parent ? app.context.c_str() : cli.c_str();
}

extern "C" int vox_rules(unsigned char* dst,size_t capacity){
    auto value=utf8Setting(toolSetting(L"VOX_RULES"));
    if(value.size()>capacity)return 0;
    memcpy(dst,value.data(),value.size());
    return (int)value.size();
}

static LRESULT CALLBACK proc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    static const UINT explorerRestart = RegisterWindowMessageW(L"TaskbarCreated");
    if (msg==explorerRestart && !vox_parent && app.registration) { app.panel.addIcon(); return 0; }
    switch(msg) {
        case WM_APP+2:
            if (wp && wp==app.active.load()) {
                if(app.phase==Phase::recording) app.mic.stop(false);
                ResetEvent(app.audio);
                if(app.phase==Phase::cancelled) app.idle();
                else {
                    emitEvent("model-error");
                    app.idle(localized(L"Model unavailable. Check language pack.",L"Не удалось загрузить модель. Проверьте пакет."));
                }
            }
            return 0;
        case WM_NCHITTEST: return HTTRANSPARENT;
        case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
        case WM_ERASEBKGND: return 1;
        case WM_INPUT:
            app.rawInput((HRAWINPUT)lp);
            return wp==RIM_INPUT ? DefWindowProcW(w,msg,wp,lp) : 0;
        case WM_HOTKEY:
            if (wp==Toggle && (!vox_hold || app.phase==Phase::idle)) app.toggle();
            else if(wp==Toggle) traceEvent(app.serial,"hotkey_ignored");
            if (wp==Cancel) app.cancel();
            return 0;
        case WM_TIMER: app.tick(); return 0;
        case WM_PAINT: app.paint(); return 0;

        case Overlay::tray:
            if (lp==WM_RBUTTONUP || lp==WM_LBUTTONUP) app.menu();
            return 0;
        case WM_CLOSE: app.quit=true; return 0;
    }
    return DefWindowProcW(w,msg,wp,lp);
}

static DWORD WINAPI uiThread(void*) {
    english=vox_parent && toolSetting(L"VOX_UI_LANGUAGE")!=L"ru";
    app.dictionary=toolSetting(L"VOX_TERMS");
    unsigned ms=_wtoi(toolSetting(L"VOX_PAUSE_MS").c_str());
    if(ms>=500 && ms<=10000)app.pauseMs=ms;
#ifndef VOX_FIXTURE
    wchar_t output[16]{};
    if (vox_parent && GetEnvironmentVariableW(L"VOX_OUTPUT",output,16)<16) {
        app.keep=!wcscmp(output,L"keep");
        app.paste=app.keep || !wcscmp(output,L"restore");
    }
#endif
    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    HRESULT com = CoInitializeEx(nullptr,COINIT_MULTITHREADED);
    WNDCLASSW wc{};
    wc.lpfnWndProc=proc;
    wc.hInstance=GetModuleHandleW(nullptr);
    wc.lpszClassName=L"VoxIndicator";
    RegisterClassW(&wc);
    HWND w=CreateWindowExW(WS_EX_TOPMOST|WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE|WS_EX_LAYERED|WS_EX_TRANSPARENT,
        wc.lpszClassName,L"Vox",WS_POPUP,0,0,0,0,nullptr,nullptr,wc.hInstance,nullptr);
    app.panel.hwnd=w;
    if (w && SetLayeredWindowAttributes(w,0,249,LWA_ALPHA) && SetTimer(w,1,30,nullptr)) {
        app.registration=app.bind(app.requested)?1:app.bind(app.fallback)?2:0;
        if (app.registration && !vox_parent && !app.panel.addIcon()) app.registration=0;
    }
    if (app.registration) emitEvent("ready "+std::to_string((uintptr_t)w));
    diagnostics=vox_parent && toolSetting(L"VOX_DIAGNOSTICS")==L"1";
    traceEvent(0,"ready");
    SetEvent(app.ready);
    MSG msg;
    while (app.registration && !app.quit && GetMessageW(&msg,nullptr,0,0)>0) {
        DispatchMessageW(&msg);
    }
    app.stopWatching();
    app.buffer.shutdown();
    app.mic.stop(false);
    if (w) {
        UnregisterHotKey(w,Toggle);
        UnregisterHotKey(w,Cancel);
        KillTimer(w,1);
        app.panel.close();
    }
    if (SUCCEEDED(com)) CoUninitialize();
    return 0;
}

extern "C" void vox_shutdown() {
    if (app.thread) {
        WaitForSingleObject(app.thread,INFINITE);
        CloseHandle(app.thread);
    }
    if (owner) CloseHandle(owner);
    if (app.ready) CloseHandle(app.ready);
    if (app.changed) CloseHandle(app.changed);
    if (app.audio) CloseHandle(app.audio);
    if (app.decoded) CloseHandle(app.decoded);
}

extern "C" int vox_start(unsigned requested,unsigned fallback,unsigned noticeOnly) {
    if (vox_parent && !(owner=OpenProcess(SYNCHRONIZE,FALSE,vox_parent))) return 0;
    app.requested=requested;
    app.noticeOnly=noticeOnly!=0;
    app.fallback=fallback;
    app.ready=CreateEventW(nullptr,FALSE,FALSE,nullptr);
    app.audio=CreateEventW(nullptr,FALSE,FALSE,nullptr);
    app.decoded=CreateEventW(nullptr,FALSE,FALSE,nullptr);
    app.changed=CreateEventW(nullptr,FALSE,FALSE,nullptr);
    if (app.changed && app.ready && app.audio && app.decoded) app.thread=CreateThread(nullptr,0,uiThread,nullptr,0,nullptr);
    if (app.thread) WaitForSingleObject(app.ready,INFINITE);
    if (!app.registration) vox_shutdown();
    return app.registration;
}

extern "C" uint64_t vox_audio_bytes() {
    return VoxCapture::capacity * sizeof(short);
}

extern "C" unsigned vox_minutes() { return _wtoi(toolSetting(L"VOX_IDLE_MINUTES").c_str()); }
extern "C" uint64_t vox_active() { return app.active.load(); }
extern "C" void vox_trace(uint64_t id,unsigned step) {
    switch(step){
        case 0: traceEvent(id,"unloaded"); break;
        case 1: traceEvent(id,"reload_start"); break;
        case 2: traceEvent(id,"reload_done"); break;
        case 3: traceEvent(id,"decode_start"); break;
    }
}
extern "C" void vox_failed(uint64_t id) {
    traceEvent(id,"reload_error");
    SendMessageW(app.panel.hwnd,WM_APP+2,(WPARAM)id,0);
}
extern "C" int vox_wait(unsigned timeout) {
    HANDLE handles[]={app.thread,app.audio,app.changed};
#ifdef VOX_FIXTURE
    if(timeout!=INFINITE && toolSetting(L"VOX_QA_FAST")==L"1") timeout=300;
#endif
    switch(WaitForMultipleObjects(3,handles,FALSE,timeout)){
        case WAIT_TIMEOUT: return 0;
        case WAIT_OBJECT_0+1: return 2;
        case WAIT_OBJECT_0+2: return 1;
        default: return -1;
    }
}
// Only read after audio is signalled. UI retains PCM until decoded is consumed.
extern "C" uint64_t vox_bytes() { return app.mic.pcm.size()*2; }
extern "C" int vox_copy(unsigned char *out,size_t capacity) {
    size_t bytes=app.mic.pcm.size()*2;
    if (bytes>capacity) { PostMessageW(app.panel.hwnd,WM_CLOSE,0,0); return -1; }
    copyAudio(out,app.mic.pcm.data(),app.mic.pcm.size(),toolSetting(L"VOX_DENOISE")==L"1");
    return (int)bytes;
}

extern "C" void vox_deliver(const char *text,size_t size,int status) {
    app.completed.assign(size ? text : "",size);
    if(status) traceEvent(app.active.load(),"decode_error");
    else traceEvent(app.active.load(),"decode_done");
    app.decodeError=status;
    SetEvent(app.decoded);
}
