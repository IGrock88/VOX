#define NOMINMAX
#define UNICODE
#include <windows.h>
#include <cassert>
#include <shellapi.h>
#include <shlobj.h>
#include <cstdio>
// In-memory clipboard with real HGLOBAL ownership. No access to user data.
#include <map>
#include <memory>
#include <vector>
#include <string>
static std::map<UINT,HANDLE> formats;
static HWND opened,clipOwner;
static DWORD sequence;
static int busy=0;
static bool openTest(HWND w){if(busy>0){--busy;return false;}if(opened)return false;opened=w;return true;}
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
static const wchar_t* component=L"Other";
static bool timeout=false;
static int direct=0;
static int testClass(HWND h,wchar_t* name,int size){
    return (int)wcslen(lstrcpynW(name,h==testWindow?L"UnrelatedApp":component,size));
}
static BOOL testMessage(HWND h,UINT msg){
    assert(h==(HWND)10 && msg==WM_PASTE && formats.count(CF_UNICODETEXT));
    ++direct;
    return !timeout;
}
#define GetClassNameW testClass
#define GetWindowThreadProcessId(w,p) 1
#define GetGUIThreadInfo(t,g) (((g)->hwndFocus=(HWND)10),TRUE)
#define IsChild(w,h) ((w)==testWindow && (h)==(HWND)10)
#define SendMessageTimeoutW(h,msg,a,b,c,d,e) testMessage(h,msg)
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

// Ask Windows Shell for real file-list structures without touching the system clipboard.
static void shellFile(HWND w){
    assert(SUCCEEDED(OleInitialize(nullptr)));
    wchar_t path[MAX_PATH]={};
    assert(GetModuleFileNameW(nullptr,path,MAX_PATH));
    PIDLIST_ABSOLUTE pidl=nullptr;
    assert(SUCCEEDED(SHParseDisplayName(path,nullptr,&pidl,0,nullptr)));
    IShellFolder* parent=nullptr;
    PCUITEMID_CHILD child=nullptr;
    assert(SUCCEEDED(SHBindToParent(pidl,IID_PPV_ARGS(&parent),&child)));
    IDataObject* object=nullptr;
    assert(SUCCEEDED(parent->GetUIObjectOf(nullptr,1,&child,IID_IDataObject,nullptr,(void**)&object)));
    const UINT ids=RegisterClipboardFormatW(L"Shell IDList Array");
    assert(OpenClipboard(w));emptyTest();
    for(UINT format:{(UINT)CF_HDROP,ids}){
        FORMATETC spec={(CLIPFORMAT)format,nullptr,DVASPECT_CONTENT,-1,TYMED_HGLOBAL};
        STGMEDIUM medium={};
        assert(SUCCEEDED(object->GetData(&spec,&medium)));
        auto copy=OleDuplicateData(medium.hGlobal,(CLIPFORMAT)format,0);
        assert(copy && SetClipboardData(format,copy));
        ReleaseStgMedium(&medium);
    }
    object->Release();parent->Release();CoTaskMemFree(pidl);
    formats[RegisterClipboardFormatW(L"FileGroupDescriptorW")]=nullptr;
    formats[RegisterClipboardFormatW(L"FileContents")]=nullptr;
    formats[RegisterClipboardFormatW(L"Ole Private Data")]=nullptr;
    formats[RegisterClipboardFormatW(L"DataObject")]=nullptr;
    CloseClipboard();
    int before=sends,keyboard=typed;
    assert(app.deliver() && sends==before+1 && typed==keyboard);
    assert(app.buffer.restore(GetTickCount64()+700));
    assert(OpenClipboard(w));
    wchar_t restored[MAX_PATH]={};
    auto h=(HDROP)GetClipboardData(CF_HDROP);
    assert(DragQueryFileW(h,0xffffffff,nullptr,0)==1);
    assert(DragQueryFileW(h,0,restored,MAX_PATH) && !_wcsicmp(path,restored));
    assert(GetClipboardData(ids));
    emptyTest();CloseClipboard();
    OleUninitialize();
    puts("OK: real Windows Shell CF_HDROP and ID list, isolated clipboard");
}

static void fileCases(HWND w){
    const UINT effect=RegisterClipboardFormatW(L"Preferred DropEffect");
    const UINT stream=RegisterClipboardFormatW(L"FileContents");
    const UINT ole=RegisterClipboardFormatW(L"DataObject");
    const wchar_t names[]=L"C:\\QA\\Первый файл.txt\0D:\\QA\\Second.pdf\0";
    for(DWORD action:{DROPEFFECT_COPY,DROPEFFECT_MOVE}){
        assert(OpenClipboard(w));emptyTest();
        auto paths=GlobalAlloc(GHND,sizeof(DROPFILES)+sizeof(names));
        auto drop=(DROPFILES*)GlobalLock(paths);
        drop->pFiles=sizeof(DROPFILES);drop->fWide=TRUE;
        memcpy(drop+1,names,sizeof(names));GlobalUnlock(paths);
        assert(SetClipboardData(CF_HDROP,paths));
        auto how=GlobalAlloc(GHND,sizeof(action));
        memcpy(GlobalLock(how),&action,sizeof(action));GlobalUnlock(how);
        assert(SetClipboardData(effect,how));
        formats[stream]=nullptr;formats[ole]=nullptr; // OLE delayed rendering
        CloseClipboard();
        int before=sends,keyboard=typed;
        app.panel.hwnd=w;app.paste=true;app.keep=false;app.last=L"Одна вставка";
        assert(app.deliver() && sends==before+1 && typed==keyboard);
        assert(contains(w,app.last));
        assert(app.buffer.restore(GetTickCount64()+700));
        assert(OpenClipboard(w));
        auto files=(HDROP)GetClipboardData(CF_HDROP);
        assert(DragQueryFileW(files,0xffffffff,nullptr,0)==2);
        wchar_t path[MAX_PATH];
        assert(DragQueryFileW(files,0,path,MAX_PATH) && !wcscmp(path,names));
        assert(DragQueryFileW(files,1,path,MAX_PATH) && !wcscmp(path,names+wcslen(names)+1));
        auto h=GetClipboardData(effect);
        assert(h && *(DWORD*)GlobalLock(h)==action);GlobalUnlock(h);
        CloseClipboard();
        busy=2;
        assert(app.deliver() && sends==before+2 && typed==keyboard);
        assert(copyText(w,L"новое"));
        assert(app.buffer.restore(GetTickCount64()+700) && contains(w,L"новое"));
    }
    assert(OpenClipboard(w));emptyTest();formats[stream]=nullptr;CloseClipboard();
    int before=typed;
    assert(app.deliver() && typed==before+1 && formats.count(stream));
    puts("OK: file copy/cut, Ctrl+V, Unicode paths, newer copy, transient lock, virtual files");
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
    int previousTyped=typed;
    for(auto name:{L"Scintilla",L"Edit",L"RICHEDIT",L"RichEdit20A",L"RichEdit20W",L"RICHEDIT50W"}){
        component=name;
        int before=direct;
        assert(app.deliver() && direct==before+1 && sends==3 && typed==previousTyped);
        assert(app.buffer.restore(GetTickCount64()+700) && contains(w,L"исходное"));
    }
    timeout=true;
    assert(!app.deliver() && direct==7 && sends==3 && typed==previousTyped);
    assert(app.buffer.restore(GetTickCount64()+700) && contains(w,L"исходное"));
    for(auto name:{L"Chrome_RenderWidgetHostHWND",L"CustomEdit",L"RichEditFake",L"Other"}){
        component=name;
        int before=sends;
        assert(app.deliver() && direct==7 && sends==before+1 && typed==previousTyped);
        assert(app.buffer.restore(GetTickCount64()+700) && contains(w,L"исходное"));
    }
    puts("OK: automatic component routing, no retry after timeout");
    fileCases(w);
    shellFile(w);
    puts("OK: new field, new window, no foreground window during paste");
    assert(OpenClipboard(w));emptyTest();CloseClipboard();
    puts("OK: mock clipboard, empty, 12000 characters, HTML, newer copy, rollback, keep, busy");
}
