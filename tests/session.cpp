// Exercises the production session without opening a microphone or injecting text.
#define NOMINMAX
#define UNICODE
#include <windows.h>
#define GetForegroundWindow() nullptr
#include "../native/desktop.cpp"
extern "C" { unsigned vox_parent=0, vox_hold=0, vox_device=WAVE_MAPPER; }
#include <cassert>
#include <cstdio>
int main() {
    _set_error_mode(_OUT_TO_STDERR);
    HWND w=CreateWindowW(L"STATIC",L"Vox QA",WS_POPUP,0,0,0,0,nullptr,nullptr,nullptr,nullptr);
    assert(w);
    app.panel.hwnd=w;
    // Reserve Ctrl+Shift+F23 and verify fallback registration without input.
    constexpr unsigned busy = (MOD_CONTROL | MOD_SHIFT)*256 + VK_F23;
    constexpr unsigned spare = (MOD_CONTROL | MOD_SHIFT)*256 + VK_F24;
    assert(RegisterHotKey(w,99,MOD_CONTROL|MOD_SHIFT,VK_F23));
    assert(!app.bind(busy));
    assert(app.bind(spare));
    UnregisterHotKey(w,Toggle);
    UnregisterHotKey(w,99);
    app.decoded=CreateEventW(nullptr,FALSE,FALSE,nullptr);
    app.phase=Phase::decoding;
    app.cancel();
    vox_deliver("late",4,0);
    app.tick();
    assert(app.phase==Phase::idle && app.last.empty());
    app.phase=Phase::decoding;
    vox_deliver("",0,0);
    app.tick();
    assert(app.notice==L"Речь не обнаружена");
    english=true;
    app.phase=Phase::decoding;
    vox_deliver("",0,0);
    app.tick();
    assert(app.notice==L"No speech detected");
    app.phase=Phase::decoding;
    vox_deliver("",0,1);
    app.tick();
    assert(app.notice==L"Transcription failed");
    english=false;
    puts("OK: English and Russian overlay notices");
    app.phase=Phase::decoding;
    vox_deliver("",0,1);
    app.tick();
    assert(app.notice==L"Ошибка распознавания");
    app.phase=Phase::decoding;
    app.receive({"Vox",3,0});
    assert(app.phase==Phase::settling);
    app.cancel();
    assert(app.phase==Phase::idle && app.last.empty());
    app.phase=Phase::decoding;
    vox_deliver("Vox",3,0);
    app.tick();
    assert(app.phase==Phase::idle && app.last==L"Vox");
    assert(!app.notice.empty());
    app.panel.close();
    CloseHandle(app.decoded);
    puts("OK: conflict, unknown window, cancel, stale response, silence, error, missing target");
}
