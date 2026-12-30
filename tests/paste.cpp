#define NOMINMAX
#define UNICODE
#include <windows.h>
#include <cassert>
#include <cstdio>
// In-memory clipboard with real HGLOBAL ownership. No access to user data.
#include <map>
#include <memory>
#include <vector>
#include <string>
static std::map<UINT,HANDLE> formats;
static HWND opened,clipOwner;
static DWORD sequence;
static bool openTest(HWND w){if(opened)return false;opened=w;return true;}
static bool emptyTest(){
    assert(opened);
    for(auto& pair:formats)GlobalFree(pair.second);
    formats.clear();clipOwner=opened;++sequence;return true;
}
static HANDLE setTest(UINT f,HANDLE h){
    assert(opened && !formats.count(f));
    ++sequence;return formats[f]=h;
}
static UINT nextTest(UINT f){
    auto next=formats.upper_bound(f);
    return next==formats.end()?0:next->first;
}
#define OpenClipboard openTest
#define CloseClipboard() (opened=nullptr)
#define EmptyClipboard emptyTest
#define SetClipboardData setTest
#define GetClipboardData(f) (formats.count(f)?formats.at(f):nullptr)
#define EnumClipboardFormats nextTest
#define IsClipboardFormatAvailable(f) formats.count(f)
#define GetClipboardSequenceNumber() (::sequence)
#define GetClipboardOwner() (::clipOwner)
#define CountClipboardFormats() formats.size()
#define RegisterClipboardFormatW(s) (wcscmp(s,L"HTML Format")==0?0xc001:0xc002)
#define GetAsyncKeyState(k) 0
#include "../native/target.h"
#include "../native/paste.h"
#include <algorithm>
#include "../native/microphone.h"
#include "../native/overlay.h"
#include "../native/inputs.h"

static HWND testWindow=(HWND)1;
static int focusedField=1,receivedBy=0;
static int sends,typed,checks;
static bool noWindow,failSend;
static HWND testForeground(){
    if(++checks==2 && noWindow) return {};
    return testWindow;
}
static UINT sendPaste(UINT n,INPUT* keys,int){
    ++sends;
    receivedBy=focusedField;
    assert(n==4 && keys[0].ki.wVk==VK_LCONTROL && keys[1].ki.wVk=='V');
    return failSend ? 0 : n;
}
#define GetForegroundWindow() testForeground()
#define SendInput sendPaste
#define insertText(last) (++typed,true)
#include "../native/desktop.cpp"
extern "C" { unsigned vox_parent=0,vox_device=WAVE_MAPPER,vox_hold=0; }

static bool contains(HWND owner,const std::wstring& expected,UINT format=CF_UNICODETEXT){
    assert(OpenClipboard(owner));
    HANDLE h=GetClipboardData(format);
    auto data=h ? (const wchar_t*)GlobalLock(h) : nullptr;
    bool same=data && expected==data;
    if(data)GlobalUnlock(h);
    CloseClipboard();
    return same;
}

int main(){
    _set_error_mode(_OUT_TO_STDERR);
    HWND w=(HWND)1;
    PasteBuffer b;
    assert(b.stage(w,L"фраза",false));
    b.finish(true,false);
    assert(b.restore(GetTickCount64()) && contains(w,L"фраза"));
    assert(b.restore(GetTickCount64()+700) && CountClipboardFormats()==0);

    assert(copyText(w,L"старое"));
    UINT html=RegisterClipboardFormatW(L"HTML Format");
    auto data=GlobalAlloc(GMEM_MOVEABLE,32);
    assert(data && OpenClipboard(w));
    memcpy(GlobalLock(data),L"markup",14);
    GlobalUnlock(data);
    assert(SetClipboardData(html,data));
    CloseClipboard();
    std::wstring phrase(12000,L'я');
    assert(b.stage(w,phrase,false));
    auto keys=pasteKeys();
    assert(keys.size()==4 && keys[0].ki.wVk==VK_LCONTROL && keys[1].ki.wVk=='V' &&
        keys[2].ki.wVk=='V' && keys[2].ki.dwFlags==KEYEVENTF_KEYUP &&
        keys[3].ki.wVk==VK_LCONTROL && keys[3].ki.dwFlags==KEYEVENTF_KEYUP);

    assert(contains(w,phrase));
    b.finish(true,false);
    assert(b.restore(GetTickCount64()+700));
    assert(contains(w,L"старое") && contains(w,L"markup",html));

    assert(b.stage(w,L"фраза",false));
    b.finish(true,false);
    assert(copyText(w,L"новое"));
    assert(b.restore(GetTickCount64()+700) && contains(w,L"новое"));
    assert(b.stage(w,L"ошибка",false));
    b.finish(false,false);
    assert(b.restore(GetTickCount64()) && contains(w,L"новое"));
    assert(b.stage(w,L"оставить",true));
    b.finish(true,true);
    assert(b.restore(GetTickCount64()+700) && contains(w,L"оставить"));
    assert(OpenClipboard(w));
    assert(!b.stage(w,L"занято",false));
    CloseClipboard();
    assert(contains(w,L"оставить"));
    assert(OpenClipboard(w));
    assert(SetClipboardData(CF_PRIVATEFIRST,GlobalAlloc(GMEM_MOVEABLE,4)));
    CloseClipboard();
    assert(!b.stage(w,L"нельзя потерять исходный формат",false));
    assert(contains(w,L"оставить"));
    app.panel.hwnd=w;

    app.paste=true;
    app.last=L"целиком";
    assert(app.deliver() && sends==0 && typed==1); // unsupported format
    assert(OpenClipboard(w));emptyTest();CloseClipboard();
    assert(copyText(w,L"исходное"));
    focusedField=2; // Same top-level window, new input.
    assert(app.deliver() && sends==1 && typed==1 && contains(w,app.last));
    assert(receivedBy==2);
    assert(app.buffer.restore(GetTickCount64()+700) && contains(w,L"исходное"));
    checks=0;noWindow=true;
    assert(!app.deliver() && sends==1 && typed==1);
    assert(app.buffer.restore(GetTickCount64()+700) && contains(w,L"исходное"));
    noWindow=false;failSend=true;
    assert(!app.deliver() && sends==2 && typed==1);
    assert(app.buffer.restore(GetTickCount64()+700) && contains(w,L"исходное"));
    app.requested=(MOD_CONTROL<<8)|'V';
    assert(app.deliver() && sends==2 && typed==2 && contains(w,L"исходное"));
    app.requested=0x320;app.paste=false;
    assert(app.deliver() && sends==2 && typed==3 && contains(w,L"исходное"));
    app.phase=Phase::decoding;
    failSend=false;
    testWindow=(HWND)2;
    app.tick();
    assert(app.deliver() && typed==4);
    app.paste=true;
    focusedField=3;
    assert(app.deliver() && sends==3 && receivedBy==3);
    assert(app.buffer.restore(GetTickCount64()+700));
    assert(contains(w,L"исходное"));
    puts("OK: new field, new window, no foreground window during paste");
    assert(OpenClipboard(w));emptyTest();CloseClipboard();
    puts("OK: mock clipboard, empty, 12000 characters, HTML, newer copy, rollback, keep, busy");
}
