# Vox

**Offline voice dictation for Windows x64** · English and Russian interface · 10 recognition languages

**English** · [Русский](README.ru.md) · [Releases](https://github.com/IGrock88/VOX/releases)

Put the cursor in a browser, editor or chat, press **Ctrl + Alt + Space**, speak, then press the shortcut again. Vox transcribes the recording on your PC and inserts the complete text into the focused field. You can also hold a shortcut to talk and release it to finish.

**Vox’s dictation core is written in [Blood](https://github.com/anomalyco/blood).** We built it with help from the Codex AI coding agent. Explore how Vox [handles a dictation session](https://github.com/IGrock88/VOX/blob/master/src/desktop.blood) and [cleans up the transcript](https://github.com/IGrock88/VOX/blob/master/src/rules.blood).

## Download

| Windows x64 | What's included |
| --- | --- |
| [Vox · compact ZIP](https://github.com/IGrock88/VOX/releases/latest/download/Vox-Windows-x64.zip) | App only. Download the packs you need in **Languages**. |
| [Vox · offline ZIP](https://github.com/IGrock88/VOX/releases/latest/download/Vox-Windows-x64-offline.zip) | App, all four language packs and voice activity detection. Install packs from the included **Packages** folder without internet access. |

Use the Windows ZIPs under **Assets**. GitHub's **Source code** downloads are for developers.

**Requirements** — 64-bit Windows with microphone access for desktop apps, .NET Framework 4.8, Microsoft Visual C++ Runtime x64 and Windows SQLite (`winsqlite3.dll`). Tested on Windows 11.

## First dictation

1. Extract the entire ZIP into a folder. Keep **Vox.exe** and **VoxCore.exe** together. Start **Vox.exe**. Click the splash screen to skip it.
2. Choose **English** (default) or **Русский**. You can change this in **Settings → Interface language** without restarting or changing speech recognition.
3. Open **Languages**, install a pack and choose the language you speak. Choose **Install** in the offline build or **Download** in the compact build. The app shows progress, supports cancellation and verifies files before activating them.
4. In **Settings**, select a microphone or leave **System default**. Try **Test**, speak, then press **Stop**. The transcript appears only in the test field.
5. Focus a text field. Use the shortcut to dictate. The floating indicator shows the recording time, input level and transcription state. Press **Esc** to cancel.

## Language packs

| Pack | Recognition languages |
| --- | --- |
| EN-RU-UK | English, Russian, Ukrainian |
| FR-DE | French, German |
| KK-KY | Kazakh, Kyrgyz |
| EN-ES-IT-PT | English, Spanish, Italian, Portuguese |

Switch languages within an installed pack without downloading it again. You can select, remove or reinstall packs in **Languages**. Both builds use the same local recognition engine. The compact build retrieves files from [TinyASR's pinned model directory](https://github.com/dkaraush/tinyasr/tree/c2e03f26442ab2e4b9e14c3919a85eede2f86d84/models).

## Recording and shortcuts

- **Toggle** (default) — press once to start and again to stop. Releasing the keys keeps recording. Optional **Stop on silence** ends a recording after 1, 1.5, 2, 3 or 5 seconds of silence following speech.
- **Hold** — press and hold to talk. Releasing **any** key in the shortcut stops recording immediately. Silence detection does not end Hold or Test sessions.
- **Keyboard shortcut** — choose a single key or combine Ctrl, Alt, Shift or Win with a letter, digit, Space or F1–F24 except F12. The shortcut is global. If another app intercepts it or loses focus, try a different combination. Each recording is limited to 10 minutes.
- **Microphone** — follow the Windows default, select a specific device or refresh the list. Selecting a device starts a 10-second level check. Repeat it with **Check level**. Noise reduction attenuates low-frequency rumble and is on by default.

## Insertion and recovery

Vox sends text to the **active window when transcription finishes**. Keep the cursor in the intended field. Vox does not check field types or press Enter to submit. Avoid dictating passwords or secrets.

**Clipboard (auto)** selects a paste command for the focused control. Vox pastes for you and normally restores the previous clipboard, including supported file lists, after about 650 ms unless you copied something else. Some clipboard formats may cause a fallback to simulated typing. You can choose **Keep dictated text** or **Simulate typing** instead. Simulated typing replaces line breaks with spaces. Clipboard managers can retain temporary text.

If an app did not accept the text, use **Copy text** from the tray or **Copy** in **History**. The tray keeps the latest result until the next dictation or exit. You can turn off the two-second notification in Settings.

## Processing

Vox starts in **Verbatim** mode. Open **Processing** and press **Save** after changing settings.

- **Dictionary** gives TinyASR hints, even in Verbatim mode. Put general terms on a line, or target the app active at the start of recording with `chrome.exe = GitHub OpenSpec`. Hints do not guarantee spelling.
- **Apply rules** enables individually selectable cleanup options. Remove Russian hesitation sounds and adjacent repeated words or phrases of up to five words. Common intentional repetitions such as “fifty-fifty” are protected by a limited exception list.
- **Replacements** use one pair per line, such as `open spec = OpenSpec`. Dictionary and replacement lists each support 100 lines.
- **Russian voice commands** include “новая строка” (new line), “новый абзац” (new paragraph), “открыть скобку” and “закрыть скобку” (parentheses). Use clipboard insertion for line breaks.

## History, privacy and background use

- **History** lists recent dictations first, with date, duration and language. Search, copy, delete individual entries or clear the list. When rules change a dictation, you can copy both the result and the original transcript.
- Audio stays in memory. Speech recognition runs locally without an account or cloud service. Settings, installed models and plain SQLite text history live under `%LOCALAPPDATA%\Vox`. History defaults to 30 days. Choose 1, 7, 30 or 90 days, forever, or disable new entries. Turning history off does not erase older entries.
- Closing the window leaves Vox in the tray. Reopen it, copy the last text or use **Quit Vox**. Optional **Start Vox when I sign in to Windows** starts in the tray with the microphone off.
- **Performance** keeps TinyASR loaded by default. To save memory, unload it after 1, 2, 5, 15 or 30 idle minutes. Speak immediately after pressing the shortcut. Reloading runs alongside recording, so a short first phrase may take longer to appear.
- **Diagnostics** is off by default. Enable it to log shortcut release, recording events and timings without audio or transcript content. **Open log** shows `diagnostics.log` in the profile folder. One previous file is kept, up to 512 KiB each.

To update, quit Vox from the tray and extract the new release into a fresh folder. The local profile is separate from the app.

## Build from source

The [source repository](https://github.com/IGrock88/VOX) uses Blood for session logic and text processing, C/C++ for Windows integration, WPF for the interface and Rust for [TinyASR](https://github.com/dkaraush/tinyasr). Use PowerShell 7, Git, Blood 0.0.25, Rust/Cargo 1.101.0 (MSVC x64), LLVM/Clang and LLD 23.1.7, MSVC Build Tools, Windows SDK and .NET Framework 4.8. Close Vox before building.

~~~powershell
pwsh -NoProfile -File scripts/app.ps1
~~~

Run `dist\Vox.exe`. For the console prototype, run `scripts/models.ps1` and then `.\vox.exe --mic` or `.\vox.exe sample.wav` from the repository root. Use mono 16-bit PCM WAV at 16 kHz. The desktop app manages its own packs.

### Developer checks

`scripts/build.ps1` builds the core, runs Blood tests, checks and lint, and links the pinned TinyASR C API. `scripts/app.ps1` adds the WPF shell. The console tool also accepts multiple WAV files, outputs text to stdout and sends timings to stderr. Use Enter to start and stop in `--mic`, Esc to cancel or exit. The legacy `--global` mode reads `vox.hotkey` from the working directory.

For local smoke tests, run `scripts/models.ps1`, `scripts/fixtures.ps1` (requires Microsoft Irina Desktop) and `scripts/smoke.ps1`. To create both release archives, put the four `.tzf.gz` files and `silero_vad.onnx.gz` from the pinned revision in `.local`, run `scripts/check-app.ps1`, then `scripts/release.ps1`. Keep the WAV test build from `scripts/fixture.ps1` separate from production.

[Requirements](https://github.com/IGrock88/VOX/blob/master/PRD.md) · [Roadmap](https://github.com/IGrock88/VOX/blob/master/roudemap.md) · [Specifications](https://github.com/IGrock88/VOX/tree/master/openspec/specs)

TinyASR and its model collection use Apache 2.0. [Silero VAD](https://github.com/snakers4/silero-vad) uses MIT. Both Windows archives include third-party notices.
