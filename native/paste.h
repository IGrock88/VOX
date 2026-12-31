#pragma once
#include <memory>
#include <vector>

// All operations run on the indicator thread. Clipboard data never goes to disk.
class PasteBuffer {
    struct FreeBlock { void operator()(void *p) const { GlobalFree(p); } };
    using Block=std::unique_ptr<void,FreeBlock>;
    struct Item { UINT format; Block data; };
    std::vector<Item> saved;
    HWND owner=nullptr;
    DWORD sequence=0;
    ULONGLONG due=0;
    bool canRestore=false;

    static Block copy(const void *data,SIZE_T bytes) {
        Block b(GlobalAlloc(GMEM_MOVEABLE,bytes));
        void *dest=b ? GlobalLock(b.get()) : nullptr;
        if (!dest) return {};
        memcpy(dest,data,bytes);
        GlobalUnlock(b.get());
        return b;
    }

    bool saveFormat(UINT format,SIZE_T& budget) {
        HANDLE original=GetClipboardData(format);
        SIZE_T bytes=original ? GlobalSize(original) : 0;
        if (!bytes || bytes>budget || saved.size()>=128) return false;
        auto data=GlobalLock(original);
        if (!data) return false;
        auto block=copy(data,bytes);
        GlobalUnlock(original);
        if (!block) return false;
        saved.push_back({format,std::move(block)});
        budget-=bytes;
        return true;
    }

    bool capture() {
        SIZE_T budget=64*1024*1024;
        // File paths and the copy/move flag are independent of OLE's live streams.
        // Snapshot them first so a failed auxiliary restore cannot lose the list.
        bool files=IsClipboardFormatAvailable(CF_HDROP)!=FALSE;
        UINT effect=0;
        if (files) {
            if (!saveFormat(CF_HDROP,budget)) return false;
            effect=RegisterClipboardFormatW(L"Preferred DropEffect");
            if (!effect || (IsClipboardFormatAvailable(effect) && !saveFormat(effect,budget))) return false;
        }
        UINT format=0;
        for (;;) {
            SetLastError(ERROR_SUCCESS);
            format=EnumClipboardFormats(format);
            if (!format) return GetLastError()==ERROR_SUCCESS;
            if (format==CF_HDROP || format==effect) continue;
            if (format>=0xc000) {
                wchar_t name[256];
                if (!GetClipboardFormatNameW(format,name,256)) return false;
                // Never dereference delayed file streams or restore stale COM references.
                if (!_wcsicmp(name,L"FileContents") || !_wcsicmp(name,L"FileGroupDescriptorW") ||
                    !_wcsicmp(name,L"FileGroupDescriptor")) {
                    if (!files) return false;
                    continue;
                }
                if (files && (!_wcsicmp(name,L"DataObject") || !_wcsicmp(name,L"Ole Private Data"))) continue;
            }
            // Windows synthesizes these from the saved, portable formats.
            if ((format==CF_TEXT || format==CF_OEMTEXT) && IsClipboardFormatAvailable(CF_UNICODETEXT)) continue;
            if (format==CF_BITMAP && IsClipboardFormatAvailable(CF_DIB)) continue;
            if (format<0xc000 && format!=CF_UNICODETEXT && format!=CF_LOCALE &&
                format!=CF_DIB && format!=CF_DIBV5) return false;
            if (!saveFormat(format,budget)) return false;
        }
    }

    static bool openForPaste(HWND window) {
        // Retry only before we change anything. Never send a second Ctrl+V.
        for (int attempt=0;attempt<4;attempt++) {
            if (OpenClipboard(window)) return true;
            if (attempt<3) Sleep(5);
        }
        return false;
    }

    bool putBack() {
        if (!EmptyClipboard()) return false;
        bool ok=true;
        for (auto& item:saved) {
            if (SetClipboardData(item.format,item.data.get())) item.data.release();
            else ok=false;
        }
        return ok;
    }
    void reset() { saved.clear(); owner=nullptr; due=0; canRestore=false; }

public:
    bool stage(HWND window,const std::wstring& text,bool keep) {
        if (owner || !window || text.empty()) return false;
        auto block=copy(text.c_str(),(text.size()+1)*sizeof(wchar_t));
        // Exclude temporary dictation from the Windows clipboard history and cloud sync.
        DWORD flag=1;
        UINT exclude=RegisterClipboardFormatW(L"ExcludeClipboardContentFromMonitorProcessing");
        auto marker=copy(&flag,sizeof(flag));
        if (!block || (!keep && (!exclude || !marker)) || !openForPaste(window)) return false;
        bool captured=capture();
        bool ok=false;
        if ((captured || keep) && EmptyClipboard()) {
            if (keep || SetClipboardData(exclude,marker.get())) {
                if (!keep) marker.release();
                if (SetClipboardData(CF_UNICODETEXT,block.get())) {
                    block.release();
                    ok=true;
                }
            }
            if (!ok && captured) putBack();
        }
        CloseClipboard();
        if (!ok || !captured) saved.clear();
        if (ok) {
            owner=window;
            sequence=GetClipboardSequenceNumber();
            canRestore=captured;
            due=~0ULL; // Ignore nested message dispatch while confirming the target.
        }
        return ok;
    }

    bool current() const {
        return owner && GetClipboardOwner()==owner && GetClipboardSequenceNumber()==sequence;
    }

    void finish(bool sent,bool keep) {
        if (!canRestore || (sent && keep)) { reset(); return; }
        due=GetTickCount64()+(sent ? 650 : 0);
    }

    bool restore(ULONGLONG now) {
        if (!owner || now<due) return true;
        if (!current()) { reset(); return true; }
        if (!OpenClipboard(owner)) {
            if (now<due+3000) return true;
            reset();
            return false;
        }
        // A later copy wins, including a manual copy from Vox itself.
        bool ok=!current() || putBack();
        CloseClipboard();
        reset();
        return ok;
    }

    void shutdown() {
        if (!owner) return;
        auto now=GetTickCount64();
        if (now<due) Sleep((DWORD)(due-now));
        for (int i=0;i<10 && owner;++i) {
            restore(GetTickCount64());
            if (owner) Sleep(10);
        }
    }
};
