// Build separately. Only interacts with a foreground test document named Vox-QA-7319.
#define NOMINMAX
#define UNICODE
#include <windows.h>
#include <cstdio>
#include "../native/target.h"

static bool fixture() {
    wchar_t title[256]{};
    GetWindowTextW(GetForegroundWindow(),title,256);
    return wcsstr(title,L"Vox-QA-7319");
}

static bool contains(IUIAutomation *uia, const std::wstring &expected) {
    ComPtr<IUIAutomationElement> e;
    if (!fixture() || FAILED(uia->GetFocusedElement(&e)) || !e) return false;
    ComPtr<IUIAutomationValuePattern> v;
    ComPtr<IUIAutomationTextPattern> t;
    ComPtr<IUIAutomationTextRange> r;
    BSTR data = nullptr;
    if (SUCCEEDED(e->GetCurrentPatternAs(UIA_ValuePatternId,IID_PPV_ARGS(&v))) && v)
        v->get_CurrentValue(&data);
    if (!data && SUCCEEDED(e->GetCurrentPatternAs(UIA_TextPatternId,IID_PPV_ARGS(&t))) && t &&
        SUCCEEDED(t->get_DocumentRange(&r)) && r) r->GetText(256,&data);
    std::wstring value = data ? data : L"";
    SysFreeString(data);
    while (!value.empty() && (value.back()==13 || value.back()==10)) value.pop_back();

    return value == expected;
}

int main() {
    CoInitializeEx(nullptr,COINIT_MULTITHREADED);
    ComPtr<IUIAutomation> uia;
    if (FAILED(CoCreateInstance(CLSID_CUIAutomation,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&uia)))) return 2;
    for (int i=0;i<100 && !fixture();i++) Sleep(100);
    if (!fixture()) return 3;
    Target t;
    for(int i=0;i<35 && fixture();i++) {
        t=snapshot(uia.Get());
        if (!t.id.empty() && contains(uia.Get(),L"")) break;
        Sleep(100);
    }
    if (!fixture()) return 4;
    wchar_t cls[60]{}; GetClassNameW(t.focus,cls,60); printf("class=%ls\n",cls);
    printf("runtime-id=%zu empty=%d\n",t.id.size(),contains(uia.Get(),L""));
    ComPtr<IUIAutomationElement> e;
    if (SUCCEEDED(uia->GetFocusedElement(&e)) && e) {
        CONTROLTYPEID type=0; BOOL focused=0,secret=0;
        e->get_CurrentControlType(&type); e->get_CurrentHasKeyboardFocus(&focused); e->get_CurrentIsPassword(&secret);
        printf("type=%d focused=%d password=%d editable=%d\n",type,focused,secret,editable(e.Get()));
    }
    if (!fixture() || !contains(uia.Get(),L"")) return 5;
    DWORD before=GetClipboardSequenceNumber();
    std::wstring phrase=L"Привет, Vox 42!";
    if (!fixture() || !insertText(uia.Get(),t,phrase)) return 6;
    Sleep(450);
    bool ok=contains(uia.Get(),phrase);
    printf("exact=%d clipboard-unchanged=%d\n",ok,before==GetClipboardSequenceNumber());
    return ok && before==GetClipboardSequenceNumber()?0:7;
}
