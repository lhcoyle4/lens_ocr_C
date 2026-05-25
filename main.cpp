#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <tchar.h>
#include <string>
#include <vector>
#include <fstream>
#include <sstream>
#include <algorithm>
#include <iomanip>

// Hotkey and Tray Icon IDs
#define IDI_TRAY_ICON   101
#define WM_TRAYICON     (WM_USER + 1)

// Menu Command IDs
#define IDM_HEADER        201
#define IDM_STARTUP       203
#define IDM_ABOUT         204
#define IDM_SETTINGS      205
#define IDM_RELOAD        206
#define IDM_EXIT          207
#define IDM_TRIGGER_CLIP  208
#define IDM_TRIGGER_SRCH  209

// Structs
struct Shortcut {
    std::string ocrToClipboardKeys;
    std::string ocrAndSearchKeys;
};

// Global States
HWND g_hHelperWnd = NULL;
HICON g_hTrayIcon = NULL;
NOTIFYICONDATAA g_NID = { 0 };
bool g_SearchMode = false;

// Forward Declarations
LRESULT CALLBACK HelperWndProc(HWND, UINT, WPARAM, LPARAM);
LRESULT CALLBACK SelectionWndProc(HWND, UINT, WPARAM, LPARAM);
HICON CreateDynamicIcon(bool enabled);
void ShowInstructionsBox(HWND hWnd);
bool IsRunAtStartupEnabled();
void SetRunAtStartup(bool enable);
bool HasStartupFlag();

std::string GetExecutableDirectory();
std::string GetConfigFilePath();
void EnsureConfigFileExists();
Shortcut ParseConfig(const std::string& filepath);
bool ParseShortcut(const std::string& shortcutStr, UINT& fsModifiers, UINT& vk);
UINT MapKeyStringToVK(const std::string& keyStr);
void RegisterAllHotkeys(HWND hWnd);

void TriggerSelection(bool searchMode);
void OnSelectionCompleted(RECT rc);
bool SaveBitmapToFile(HBITMAP hBitmap, const char* filePath);
std::string RunOcrHelper(const std::string& exePath, const std::string& bmpPath);
void SetClipboardText(const std::string& utf8Text);
std::wstring Utf8ToUtf16(const std::string& utf8);
std::string UrlEncode(const std::string& value);
void ShowTrayNotification(const char* title, const char* msg, DWORD infoFlags);

// Get the directory where the current executable is located
std::string GetExecutableDirectory() {
    char path[MAX_PATH];
    GetModuleFileNameA(NULL, path, MAX_PATH);
    std::string dir = path;
    size_t lastSlash = dir.find_last_of("\\/");
    if (lastSlash != std::string::npos) {
        dir = dir.substr(0, lastSlash);
    }
    return dir;
}

// Get the path of the config.json in the same directory as the executable
std::string GetConfigFilePath() {
    return GetExecutableDirectory() + "\\config.json";
}

// Write default config if config.json is missing
void EnsureConfigFileExists() {
    std::string path = GetConfigFilePath();
    std::ifstream file(path);
    if (!file.is_open()) {
        std::ofstream outFile(path);
        if (outFile.is_open()) {
            outFile << "{\n"
                       "    \"shortcuts\": {\n"
                       "        \"ocr_to_clipboard\": \"<alt>+<ctrl>+o\",\n"
                       "        \"ocr_and_search\": \"<alt>+<ctrl>+s\"\n"
                       "    }\n"
                       "}\n";
        }
    }
}

// Simple JSON parser
Shortcut ParseConfig(const std::string& filepath) {
    Shortcut shortcuts = { "<alt>+<ctrl>+o", "<alt>+<ctrl>+s" };
    std::ifstream file(filepath);
    if (!file.is_open()) return shortcuts;
    
    std::stringstream buffer;
    buffer << file.rdbuf();
    std::string content = buffer.str();
    
    auto getValue = [&](const std::string& key) {
        size_t idx = content.find("\"" + key + "\"");
        if (idx == std::string::npos) return std::string("");
        size_t colon = content.find(":", idx);
        if (colon == std::string::npos) return std::string("");
        size_t quoteStart = content.find("\"", colon);
        if (quoteStart == std::string::npos) return std::string("");
        size_t quoteEnd = content.find("\"", quoteStart + 1);
        if (quoteEnd == std::string::npos) return std::string("");
        return content.substr(quoteStart + 1, quoteEnd - quoteStart - 1);
    };
    
    std::string val1 = getValue("ocr_to_clipboard");
    if (!val1.empty()) shortcuts.ocrToClipboardKeys = val1;
    
    std::string val2 = getValue("ocr_and_search");
    if (!val2.empty()) shortcuts.ocrAndSearchKeys = val2;
    
    return shortcuts;
}

// Map key string to Win32 Virtual Key code
UINT MapKeyStringToVK(const std::string& keyStr) {
    if (keyStr.length() == 1) {
        char ch = keyStr[0];
        if (ch >= 'a' && ch <= 'z') {
            return (ch - 'a' + 'A');
        }
        if (ch >= 'A' && ch <= 'Z') {
            return ch;
        }
        if (ch >= '0' && ch <= '9') {
            return ch;
        }
        if (ch == '/') return VK_OEM_2;
        if (ch == '\\') return VK_OEM_5;
        if (ch == '-') return VK_OEM_MINUS;
        if (ch == '=') return VK_OEM_PLUS;
        if (ch == ',') return VK_OEM_COMMA;
        if (ch == '.') return VK_OEM_PERIOD;
        if (ch == ';') return VK_OEM_1;
        if (ch == '`') return VK_OEM_3;
        if (ch == '[') return VK_OEM_4;
        if (ch == ']') return VK_OEM_6;
        if (ch == '\'') return VK_OEM_7;
    }
    
    std::string keyLower = keyStr;
    std::transform(keyLower.begin(), keyLower.end(), keyLower.begin(), ::tolower);
    
    if (keyLower == "space") return VK_SPACE;
    if (keyLower == "enter" || keyLower == "return") return VK_RETURN;
    if (keyLower == "tab") return VK_TAB;
    if (keyLower == "backspace") return VK_BACK;
    if (keyLower == "escape" || keyLower == "esc") return VK_ESCAPE;
    if (keyLower == "up") return VK_UP;
    if (keyLower == "down") return VK_DOWN;
    if (keyLower == "left") return VK_LEFT;
    if (keyLower == "right") return VK_RIGHT;
    if (keyLower == "pgup" || keyLower == "pageup") return VK_PRIOR;
    if (keyLower == "pgdn" || keyLower == "pagedown") return VK_NEXT;
    if (keyLower == "home") return VK_HOME;
    if (keyLower == "end") return VK_END;
    if (keyLower == "insert" || keyLower == "ins") return VK_INSERT;
    if (keyLower == "delete" || keyLower == "del") return VK_DELETE;
    if (keyLower == "f1") return VK_F1;
    if (keyLower == "f2") return VK_F2;
    if (keyLower == "f3") return VK_F3;
    if (keyLower == "f4") return VK_F4;
    if (keyLower == "f5") return VK_F5;
    if (keyLower == "f6") return VK_F6;
    if (keyLower == "f7") return VK_F7;
    if (keyLower == "f8") return VK_F8;
    if (keyLower == "f9") return VK_F9;
    if (keyLower == "f10") return VK_F10;
    if (keyLower == "f11") return VK_F11;
    if (keyLower == "f12") return VK_F12;
    
    return 0;
}

// Parse shortcut string like "<alt>+<ctrl>+o" into Win32 modifiers and VK
bool ParseShortcut(const std::string& shortcutStr, UINT& fsModifiers, UINT& vk) {
    fsModifiers = 0;
    vk = 0;
    
    std::stringstream ss(shortcutStr);
    std::string token;
    while (std::getline(ss, token, '+')) {
        token.erase(0, token.find_first_not_of(" \t\r\n"));
        token.erase(token.find_last_not_of(" \t\r\n") + 1);
        
        std::string tokenLower = token;
        std::transform(tokenLower.begin(), tokenLower.end(), tokenLower.begin(), ::tolower);
        
        if (tokenLower == "<alt>") {
            fsModifiers |= MOD_ALT;
        } else if (tokenLower == "<ctrl>" || tokenLower == "<control>") {
            fsModifiers |= MOD_CONTROL;
        } else if (tokenLower == "<shift>") {
            fsModifiers |= MOD_SHIFT;
        } else if (tokenLower == "<win>" || tokenLower == "<super>") {
            fsModifiers |= MOD_WIN;
        } else {
            vk = MapKeyStringToVK(token);
        }
    }
    
    return (vk != 0);
}

// Load and register all hotkeys
void RegisterAllHotkeys(HWND hWnd) {
    UnregisterHotKey(hWnd, 1001);
    UnregisterHotKey(hWnd, 1002);
    
    EnsureConfigFileExists();
    Shortcut hk = ParseConfig(GetConfigFilePath());
    
    UINT mod1 = 0, vk1 = 0;
    if (ParseShortcut(hk.ocrToClipboardKeys, mod1, vk1)) {
        RegisterHotKey(hWnd, 1001, mod1, vk1);
    }
    
    UINT mod2 = 0, vk2 = 0;
    if (ParseShortcut(hk.ocrAndSearchKeys, mod2, vk2)) {
        RegisterHotKey(hWnd, 1002, mod2, vk2);
    }
}

// Generate custom modern system tray icon showing Camera Lens GDI vector
HICON CreateDynamicIcon(bool enabled) {
    int cx = GetSystemMetrics(SM_CXSMICON);
    int cy = GetSystemMetrics(SM_CYSMICON);
    
    HDC hdc = GetDC(NULL);
    HDC hdcMem = CreateCompatibleDC(hdc);
    HBITMAP hBitmap = CreateCompatibleBitmap(hdc, cx, cy);
    
    HGDIOBJ hOld = SelectObject(hdcMem, hBitmap);
    
    RECT rc = { 0, 0, cx, cy };
    FillRect(hdcMem, &rc, (HBRUSH)GetStockObject(BLACK_BRUSH));
    
    COLORREF bgColor = enabled ? RGB(15, 23, 42) : RGB(71, 85, 105);
    HBRUSH hBgBrush = CreateSolidBrush(bgColor);
    HGDIOBJ hOldBrush = SelectObject(hdcMem, hBgBrush);
    
    HPEN hBgPen = CreatePen(PS_SOLID, 1, bgColor);
    HGDIOBJ hOldPen = SelectObject(hdcMem, hBgPen);
    
    // Draw background circle
    Ellipse(hdcMem, 0, 0, cx, cy);
    
    // Draw lens outer border (Cyan)
    HPEN hLensPen = CreatePen(PS_SOLID, 2, RGB(6, 182, 212)); 
    SelectObject(hdcMem, hLensPen);
    HBRUSH hLensBrush = CreateSolidBrush(RGB(30, 41, 59));
    SelectObject(hdcMem, hLensBrush);
    
    int margin = (int)(cx * 0.15);
    Ellipse(hdcMem, margin, margin, cx - margin, cy - margin);
    
    // Draw lens center reflection (White)
    HBRUSH hReflectBrush = CreateSolidBrush(RGB(255, 255, 255));
    SelectObject(hdcMem, hReflectBrush);
    HPEN hReflectPen = CreatePen(PS_SOLID, 1, RGB(255, 255, 255));
    SelectObject(hdcMem, hReflectPen);
    
    int refX1 = (int)(cx * 0.35);
    int refY1 = (int)(cy * 0.35);
    int refSize = (int)(cx * 0.15);
    Ellipse(hdcMem, refX1, refY1, refX1 + refSize, refY1 + refSize);
    
    SelectObject(hdcMem, hOldPen);
    DeleteObject(hReflectPen);
    DeleteObject(hLensPen);
    DeleteObject(hBgPen);
    
    SelectObject(hdcMem, hOldBrush);
    DeleteObject(hReflectBrush);
    DeleteObject(hLensBrush);
    DeleteObject(hBgBrush);
    
    SelectObject(hdcMem, hOld);
    
    HBITMAP hMonoBitmap = CreateBitmap(cx, cy, 1, 1, NULL);
    HDC hdcMask = CreateCompatibleDC(hdc);
    HGDIOBJ hOldMask = SelectObject(hdcMask, hMonoBitmap);
    
    FillRect(hdcMask, &rc, (HBRUSH)GetStockObject(WHITE_BRUSH));
    HBRUSH hBlackBrush = (HBRUSH)GetStockObject(BLACK_BRUSH);
    SelectObject(hdcMask, hBlackBrush);
    HPEN hBlackPen = (HPEN)GetStockObject(BLACK_PEN);
    SelectObject(hdcMask, hBlackPen);
    
    Ellipse(hdcMask, 0, 0, cx, cy);
    
    SelectObject(hdcMask, hOldMask);
    DeleteDC(hdcMask);
    
    ICONINFO ii = { 0 };
    ii.fIcon = TRUE;
    ii.hbmMask = hMonoBitmap;
    ii.hbmColor = hBitmap;
    
    HICON hIcon = CreateIconIndirect(&ii);
    
    DeleteObject(hBitmap);
    DeleteObject(hMonoBitmap);
    DeleteDC(hdcMem);
    ReleaseDC(NULL, hdc);
    
    return hIcon;
}

// Show instruction dialog
void ShowInstructionsBox(HWND hWnd) {
    Shortcut hk = ParseConfig(GetConfigFilePath());
    std::string msg = "Lens OCR is running in the background!\n\n";
    msg += "Shortcuts:\n";
    msg += "• " + hk.ocrToClipboardKeys + " : Select area to copy text to Clipboard\n";
    msg += "• " + hk.ocrAndSearchKeys + " : Select area to Google Search the text\n\n";
    msg += "You can trigger selection from the tray icon menu as well.\n";
    msg += "You can edit these in Settings (config.json) and Reload Config.";
    
    MessageBoxA(hWnd, msg.c_str(), "Lens OCR Instructions", MB_OK | MB_ICONINFORMATION);
}

// Registry Run-at-Startup checks
bool IsRunAtStartupEnabled() {
    HKEY hKey;
    if (RegOpenKeyExA(HKEY_CURRENT_USER, "Software\\Microsoft\\Windows\\CurrentVersion\\Run", 0, KEY_READ, &hKey) == ERROR_SUCCESS) {
        DWORD type;
        char value[MAX_PATH];
        DWORD size = sizeof(value);
        LONG res = RegQueryValueExA(hKey, "LensOcrUtility", NULL, &type, (LPBYTE)value, &size);
        RegCloseKey(hKey);
        return (res == ERROR_SUCCESS);
    }
    return false;
}

void SetRunAtStartup(bool enable) {
    HKEY hKey;
    if (RegOpenKeyExA(HKEY_CURRENT_USER, "Software\\Microsoft\\Windows\\CurrentVersion\\Run", 0, KEY_WRITE, &hKey) == ERROR_SUCCESS) {
        if (enable) {
            char path[MAX_PATH];
            GetModuleFileNameA(NULL, path, MAX_PATH);
            std::string runCmd = std::string("\"") + path + "\" --startup";
            RegSetValueExA(hKey, "LensOcrUtility", 0, REG_SZ, (const BYTE*)runCmd.c_str(), runCmd.length() + 1);
        } else {
            RegDeleteValueA(hKey, "LensOcrUtility");
        }
        RegCloseKey(hKey);
    }
}

bool HasStartupFlag() {
    int numArgs = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &numArgs);
    if (argv) {
        for (int i = 1; i < numArgs; ++i) {
            if (wcscmp(argv[i], L"--startup") == 0 || wcscmp(argv[i], L"-s") == 0) {
                LocalFree(argv);
                return true;
            }
        }
        LocalFree(argv);
    }
    return false;
}

// Create crop selection window overlay
void TriggerSelection(bool searchMode) {
    g_SearchMode = searchMode;
    HINSTANCE hInst = GetModuleHandle(NULL);
    
    int vx = GetSystemMetrics(SM_XVIRTUALSCREEN);
    int vy = GetSystemMetrics(SM_YVIRTUALSCREEN);
    int vcx = GetSystemMetrics(SM_CXVIRTUALSCREEN);
    int vcy = GetSystemMetrics(SM_CYVIRTUALSCREEN);
    
    HWND hwnd = CreateWindowExA(
        WS_EX_TOPMOST | WS_EX_LAYERED | WS_EX_TOOLWINDOW,
        "SelectionOverlayClass",
        "Select Area",
        WS_POPUP,
        vx, vy, vcx, vcy,
        NULL,
        NULL,
        hInst,
        NULL
    );
    
    if (hwnd) {
        SetLayeredWindowAttributes(hwnd, RGB(255, 0, 255), 150, LWA_ALPHA | LWA_COLORKEY);
        ShowWindow(hwnd, SW_SHOW);
        UpdateWindow(hwnd);
        SetForegroundWindow(hwnd);
        SetFocus(hwnd);
    }
}

// Helper to write HBITMAP to 24-bit uncompressed BMP file
bool SaveBitmapToFile(HBITMAP hBitmap, const char* filePath) {
    HDC hdc = GetDC(NULL);
    BITMAP bmp;
    GetObject(hBitmap, sizeof(BITMAP), &bmp);

    BITMAPINFOHEADER bih;
    bih.biSize = sizeof(BITMAPINFOHEADER);
    bih.biWidth = bmp.bmWidth;
    bih.biHeight = bmp.bmHeight;
    bih.biPlanes = 1;
    bih.biBitCount = 24; 
    bih.biCompression = BI_RGB;
    bih.biSizeImage = 0;
    bih.biXPelsPerMeter = 0;
    bih.biYPelsPerMeter = 0;
    bih.biClrUsed = 0;
    bih.biClrImportant = 0;

    DWORD rowSize = ((bmp.bmWidth * 24 + 31) / 32) * 4;
    DWORD imageSize = rowSize * bmp.bmHeight;

    std::vector<BYTE> pixels(imageSize);
    
    BITMAPINFO bi;
    bi.bmiHeader = bih;

    if (!GetDIBits(hdc, hBitmap, 0, bmp.bmHeight, pixels.data(), &bi, DIB_RGB_COLORS)) {
        ReleaseDC(NULL, hdc);
        return false;
    }

    ReleaseDC(NULL, hdc);

    BITMAPFILEHEADER bfh;
    bfh.bfType = 0x4D42; // "BM"
    bfh.bfSize = sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER) + imageSize;
    bfh.bfReserved1 = 0;
    bfh.bfReserved2 = 0;
    bfh.bfOffBits = sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER);

    std::ofstream file(filePath, std::ios::binary);
    if (!file.is_open()) return false;

    file.write(reinterpret_cast<const char*>(&bfh), sizeof(bfh));
    file.write(reinterpret_cast<const char*>(&bih), sizeof(bih));
    file.write(reinterpret_cast<const char*>(pixels.data()), imageSize);
    return true;
}

// Silently invoke OcrHelper.exe and capture its stdout
std::string RunOcrHelper(const std::string& exePath, const std::string& bmpPath) {
    std::string cmd = "\"" + exePath + "\" \"" + bmpPath + "\"";
    
    HANDLE hChildStd_OUT_Rd = NULL;
    HANDLE hChildStd_OUT_Wr = NULL;
    SECURITY_ATTRIBUTES saAttr;
    saAttr.nLength = sizeof(SECURITY_ATTRIBUTES);
    saAttr.bInheritHandle = TRUE;
    saAttr.lpSecurityDescriptor = NULL;
    
    if (!CreatePipe(&hChildStd_OUT_Rd, &hChildStd_OUT_Wr, &saAttr, 0)) {
        return "";
    }
    
    if (!SetHandleInformation(hChildStd_OUT_Rd, HANDLE_FLAG_INHERIT, 0)) {
        CloseHandle(hChildStd_OUT_Rd);
        CloseHandle(hChildStd_OUT_Wr);
        return "";
    }
    
    PROCESS_INFORMATION piProcInfo;
    STARTUPINFOA siStartInfo;
    ZeroMemory(&piProcInfo, sizeof(PROCESS_INFORMATION));
    ZeroMemory(&siStartInfo, sizeof(STARTUPINFOA));
    siStartInfo.cb = sizeof(STARTUPINFOA);
    siStartInfo.hStdError = hChildStd_OUT_Wr;
    siStartInfo.hStdOutput = hChildStd_OUT_Wr;
    siStartInfo.dwFlags |= STARTF_USESTDHANDLES;
    
    char cmdLine[MAX_PATH * 2 + 10];
    strcpy_s(cmdLine, cmd.c_str());
    
    BOOL bSuccess = CreateProcessA(
        NULL,
        cmdLine,
        NULL,
        NULL,
        TRUE,
        CREATE_NO_WINDOW,
        NULL,
        NULL,
        &siStartInfo,
        &piProcInfo
    );
    
    CloseHandle(hChildStd_OUT_Wr);
    
    if (!bSuccess) {
        CloseHandle(hChildStd_OUT_Rd);
        return "";
    }
    
    std::string output;
    DWORD dwRead;
    CHAR chBuf[4096];
    
    for (;;) {
        bSuccess = ReadFile(hChildStd_OUT_Rd, chBuf, sizeof(chBuf), &dwRead, NULL);
        if (!bSuccess || dwRead == 0) break;
        output.append(chBuf, dwRead);
    }
    
    WaitForSingleObject(piProcInfo.hProcess, INFINITE);
    
    CloseHandle(piProcInfo.hProcess);
    CloseHandle(piProcInfo.hThread);
    CloseHandle(hChildStd_OUT_Rd);
    
    return output;
}

// Convert UTF-8 to UTF-16
std::wstring Utf8ToUtf16(const std::string& utf8) {
    if (utf8.empty()) return L"";
    int sizeNeeded = MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), (int)utf8.size(), NULL, 0);
    std::wstring utf16(sizeNeeded, 0);
    MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), (int)utf8.size(), &utf16[0], sizeNeeded);
    return utf16;
}

// Set Clipboard text as CF_UNICODETEXT
void SetClipboardText(const std::string& utf8Text) {
    if (!OpenClipboard(NULL)) return;
    EmptyClipboard();
    
    std::wstring wText = Utf8ToUtf16(utf8Text);
    size_t size = (wText.length() + 1) * sizeof(wchar_t);
    HGLOBAL hGlob = GlobalAlloc(GMEM_MOVEABLE, size);
    if (hGlob) {
        memcpy(GlobalLock(hGlob), wText.c_str(), size);
        GlobalUnlock(hGlob);
        SetClipboardData(CF_UNICODETEXT, hGlob);
    }
    CloseClipboard();
}

// URL encode string for web search
std::string UrlEncode(const std::string& value) {
    std::ostringstream escaped;
    escaped.fill('0');
    escaped << std::hex;
    for (char c : value) {
        if (isalnum((unsigned char)c) || c == '-' || c == '_' || c == '.' || c == '~') {
            escaped << c;
        } else if (c == ' ') {
            escaped << '+';
        } else {
            escaped << '%' << std::setw(2) << int((unsigned char)c);
        }
    }
    return escaped.str();
}

// Show a balloon tip notification from the tray icon
void ShowTrayNotification(const char* title, const char* msg, DWORD infoFlags) {
    g_NID.uFlags |= NIF_INFO;
    strcpy_s(g_NID.szInfoTitle, title);
    strcpy_s(g_NID.szInfo, msg);
    g_NID.dwInfoFlags = infoFlags;
    Shell_NotifyIconA(NIM_MODIFY, &g_NID);
    
    // Clear info flags
    g_NID.uFlags &= ~NIF_INFO;
    g_NID.szInfoTitle[0] = '\0';
    g_NID.szInfo[0] = '\0';
}

// Process selection coordinates and perform OCR
void OnSelectionCompleted(RECT rc) {
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    
    if (w < 5 || h < 5) return;
    
    HDC hdcScreen = CreateDC(TEXT("DISPLAY"), NULL, NULL, NULL);
    HDC hdcMem = CreateCompatibleDC(hdcScreen);
    HBITMAP hBmp = CreateCompatibleBitmap(hdcScreen, w, h);
    HGDIOBJ hOld = SelectObject(hdcMem, hBmp);
    
    BitBlt(hdcMem, 0, 0, w, h, hdcScreen, rc.left, rc.top, SRCCOPY);
    
    char tempPath[MAX_PATH];
    GetTempPathA(MAX_PATH, tempPath);
    std::string bmpFile = std::string(tempPath) + "lens_ocr_capture.bmp";
    
    bool saved = SaveBitmapToFile(hBmp, bmpFile.c_str());
    
    SelectObject(hdcMem, hOld);
    DeleteObject(hBmp);
    DeleteDC(hdcMem);
    DeleteDC(hdcScreen);
    
    if (!saved) {
        MessageBoxA(g_hHelperWnd, "Failed to save screenshot to temporary file.", "Lens OCR Error", MB_OK | MB_ICONERROR);
        return;
    }
    
    std::string exeDir = GetExecutableDirectory();
    std::string ocrExe = exeDir + "\\OcrHelper.exe";
    
    std::string text = RunOcrHelper(ocrExe, bmpFile);
    
    DeleteFileA(bmpFile.c_str());
    
    // Trim recognized text
    text.erase(0, text.find_first_not_of(" \t\r\n"));
    text.erase(text.find_last_not_of(" \t\r\n") + 1);
    
    if (text.empty()) {
        ShowTrayNotification("Lens OCR", "No text recognized in the selection.", NIIF_WARNING);
        return;
    }
    
    SetClipboardText(text);
    
    if (g_SearchMode) {
        std::string searchUrl = "https://www.google.com/search?q=" + UrlEncode(text);
        ShellExecuteA(NULL, "open", searchUrl.c_str(), NULL, NULL, SW_SHOWNORMAL);
        
        std::string preview = text.length() > 60 ? text.substr(0, 57) + "..." : text;
        ShowTrayNotification("Lens OCR Search", ("Searching: \"" + preview + "\"").c_str(), NIIF_INFO);
    } else {
        std::string preview = text.length() > 60 ? text.substr(0, 57) + "..." : text;
        ShowTrayNotification("Lens OCR", ("Copied to Clipboard: \"" + preview + "\"").c_str(), NIIF_INFO);
    }
}

// Window Procedure for crop selection window
LRESULT CALLBACK SelectionWndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    static POINT ptStart = { 0, 0 };
    static POINT ptCurrent = { 0, 0 };
    static bool bDragging = false;
    
    switch (msg) {
        case WM_CREATE: {
            SetCursor(LoadCursor(NULL, IDC_CROSS));
            break;
        }
        case WM_SETCURSOR: {
            SetCursor(LoadCursor(NULL, IDC_CROSS));
            return TRUE;
        }
        case WM_LBUTTONDOWN: {
            bDragging = true;
            ptStart.x = LOWORD(lParam);
            ptStart.y = HIWORD(lParam);
            ptCurrent = ptStart;
            SetCapture(hWnd);
            InvalidateRect(hWnd, NULL, FALSE);
            break;
        }
        case WM_MOUSEMOVE: {
            if (bDragging) {
                ptCurrent.x = LOWORD(lParam);
                ptCurrent.y = HIWORD(lParam);
                InvalidateRect(hWnd, NULL, FALSE);
            }
            break;
        }
        case WM_LBUTTONUP: {
            if (bDragging) {
                bDragging = false;
                ReleaseCapture();
                
                ptCurrent.x = LOWORD(lParam);
                ptCurrent.y = HIWORD(lParam);
                
                int vx = GetSystemMetrics(SM_XVIRTUALSCREEN);
                int vy = GetSystemMetrics(SM_YVIRTUALSCREEN);
                int vcx = GetSystemMetrics(SM_CXVIRTUALSCREEN);
                int vcy = GetSystemMetrics(SM_CYVIRTUALSCREEN);

                RECT rcSelected;
                rcSelected.left = std::min(ptStart.x, ptCurrent.x);
                rcSelected.right = std::max(ptStart.x, ptCurrent.x);
                rcSelected.top = std::min(ptStart.y, ptCurrent.y);
                rcSelected.bottom = std::min(std::max(ptStart.y, ptCurrent.y), (long)vcy);
                
                RECT rcAbsolute = {
                    rcSelected.left + vx,
                    rcSelected.top + vy,
                    rcSelected.right + vx,
                    rcSelected.bottom + vy
                };
                
                ShowWindow(hWnd, SW_HIDE);
                UpdateWindow(hWnd);
                
                Sleep(100);
                
                OnSelectionCompleted(rcAbsolute);
                DestroyWindow(hWnd);
            }
            break;
        }
        case WM_RBUTTONUP:
        case WM_KEYDOWN: {
            if (msg == WM_RBUTTONUP || wParam == VK_ESCAPE) {
                if (bDragging) {
                    bDragging = false;
                    ReleaseCapture();
                }
                DestroyWindow(hWnd);
            }
            break;
        }
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hWnd, &ps);
            
            RECT rcClient;
            GetClientRect(hWnd, &rcClient);
            int w = rcClient.right - rcClient.left;
            int h = rcClient.bottom - rcClient.top;
            
            HDC hdcMem = CreateCompatibleDC(hdc);
            HBITMAP hBmpMem = CreateCompatibleBitmap(hdc, w, h);
            HGDIOBJ hOldBmp = SelectObject(hdcMem, hBmpMem);
            
            HBRUSH hBgBrush = CreateSolidBrush(RGB(20, 20, 20));
            FillRect(hdcMem, &rcClient, hBgBrush);
            DeleteObject(hBgBrush);
            
            HFONT hFont = CreateFontA(24, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                      OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                      DEFAULT_PITCH | FF_DONTCARE, "Outfit");
            if (!hFont) {
                hFont = CreateFontA(24, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                      OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY,
                                      DEFAULT_PITCH | FF_DONTCARE, "Arial");
            }
            HGDIOBJ hOldFont = SelectObject(hdcMem, hFont);
            SetTextColor(hdcMem, RGB(220, 220, 220));
            SetBkMode(hdcMem, TRANSPARENT);
            
            std::string text = "Drag to Select Area. Right-click or ESC to Cancel.";
            RECT rcText = rcClient;
            rcText.top = rcText.bottom / 10;
            DrawTextA(hdcMem, text.c_str(), -1, &rcText, DT_CENTER | DT_SINGLELINE);
            
            if (bDragging || (ptStart.x != ptCurrent.x && ptStart.y != ptCurrent.y)) {
                RECT rcSel;
                rcSel.left = std::min(ptStart.x, ptCurrent.x);
                rcSel.right = std::max(ptStart.x, ptCurrent.x);
                rcSel.top = std::min(ptStart.y, ptCurrent.y);
                rcSel.bottom = std::max(ptStart.y, ptCurrent.y);
                
                HBRUSH hTransparentBrush = CreateSolidBrush(RGB(255, 0, 255));
                FillRect(hdcMem, &rcSel, hTransparentBrush);
                DeleteObject(hTransparentBrush);
                
                HPEN hPen = CreatePen(PS_SOLID, 2, RGB(6, 182, 212)); // Beautiful Cyan
                HGDIOBJ hOldPen = SelectObject(hdcMem, hPen);
                HGDIOBJ hOldBrush2 = SelectObject(hdcMem, GetStockObject(NULL_BRUSH));
                
                Rectangle(hdcMem, rcSel.left, rcSel.top, rcSel.right, rcSel.bottom);
                
                SelectObject(hdcMem, hOldBrush2);
                SelectObject(hdcMem, hOldPen);
                DeleteObject(hPen);
            }
            
            SelectObject(hdcMem, hOldFont);
            DeleteObject(hFont);
            
            BitBlt(hdc, 0, 0, w, h, hdcMem, 0, 0, SRCCOPY);
            
            SelectObject(hdcMem, hOldBmp);
            DeleteObject(hBmpMem);
            DeleteDC(hdcMem);
            
            EndPaint(hWnd, &ps);
            break;
        }
        case WM_ERASEBKGND:
            return 1;
        default:
            return DefWindowProc(hWnd, msg, wParam, lParam);
    }
    return 0;
}

// Window Procedure for main background helper window
LRESULT CALLBACK HelperWndProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
        case WM_CREATE: {
            RegisterAllHotkeys(hWnd);
            
            g_NID.cbSize = sizeof(NOTIFYICONDATAA);
            g_NID.hWnd = hWnd;
            g_NID.uID = IDI_TRAY_ICON;
            g_NID.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
            g_NID.uCallbackMessage = WM_TRAYICON;
            g_hTrayIcon = CreateDynamicIcon(true);
            g_NID.hIcon = g_hTrayIcon;
            strcpy_s(g_NID.szTip, "Lens OCR Utility");
            
            Shell_NotifyIconA(NIM_ADD, &g_NID);
            break;
        }
        case WM_DESTROY: {
            UnregisterHotKey(hWnd, 1001);
            UnregisterHotKey(hWnd, 1002);
            Shell_NotifyIconA(NIM_DELETE, &g_NID);
            if (g_hTrayIcon) {
                DestroyIcon(g_hTrayIcon);
            }
            PostQuitMessage(0);
            break;
        }
        case WM_HOTKEY: {
            int id = (int)wParam;
            if (id == 1001) {
                TriggerSelection(false); 
            } else if (id == 1002) {
                TriggerSelection(true);  
            }
            break;
        }
        case WM_TRAYICON: {
            if (lParam == WM_RBUTTONUP || lParam == WM_LBUTTONUP) {
                POINT curPoint;
                GetCursorPos(&curPoint);
                
                HMENU hMenu = CreatePopupMenu();
                if (hMenu) {
                    AppendMenuA(hMenu, MF_STRING | MF_DISABLED | MF_GRAYED, IDM_HEADER, "Lens OCR Utility v1.0");
                    AppendMenuA(hMenu, MF_SEPARATOR, 0, NULL);
                    
                    AppendMenuA(hMenu, MF_STRING, IDM_TRIGGER_CLIP, "Lens OCR to Clipboard");
                    AppendMenuA(hMenu, MF_STRING, IDM_TRIGGER_SRCH, "Lens OCR & Google Search");
                    AppendMenuA(hMenu, MF_SEPARATOR, 0, NULL);
                    
                    UINT startupFlags = MF_STRING;
                    if (IsRunAtStartupEnabled()) startupFlags |= MF_CHECKED;
                    AppendMenuA(hMenu, startupFlags, IDM_STARTUP, "Run at Startup");
                    
                    AppendMenuA(hMenu, MF_STRING, IDM_ABOUT, "Instructions...");
                    AppendMenuA(hMenu, MF_STRING, IDM_SETTINGS, "Settings...");
                    AppendMenuA(hMenu, MF_STRING, IDM_RELOAD, "Reload Config");
                    AppendMenuA(hMenu, MF_SEPARATOR, 0, NULL);
                    AppendMenuA(hMenu, MF_STRING, IDM_EXIT, "Exit");
                    
                    SetForegroundWindow(hWnd);
                    TrackPopupMenu(hMenu, TPM_LEFTALIGN | TPM_RIGHTBUTTON, curPoint.x, curPoint.y, 0, hWnd, NULL);
                    DestroyMenu(hMenu);
                }
            }
            break;
        }
        case WM_COMMAND: {
            int wmId = LOWORD(wParam);
            switch (wmId) {
                case IDM_TRIGGER_CLIP: {
                    TriggerSelection(false);
                    break;
                }
                case IDM_TRIGGER_SRCH: {
                    TriggerSelection(true);
                    break;
                }
                case IDM_STARTUP: {
                    bool startup = IsRunAtStartupEnabled();
                    SetRunAtStartup(!startup);
                    break;
                }
                case IDM_ABOUT: {
                    ShowInstructionsBox(hWnd);
                    break;
                }
                case IDM_SETTINGS: {
                    ShellExecuteA(NULL, "open", GetConfigFilePath().c_str(), NULL, NULL, SW_SHOWNORMAL);
                    break;
                }
                case IDM_RELOAD: {
                    RegisterAllHotkeys(hWnd);
                    MessageBoxA(hWnd, "Configuration reloaded successfully!", "Lens OCR", MB_OK | MB_ICONINFORMATION);
                    break;
                }
                case IDM_EXIT: {
                    DestroyWindow(hWnd);
                    break;
                }
            }
            break;
        }
        default:
            return DefWindowProc(hWnd, message, wParam, lParam);
    }
    return 0;
}

// Entry Point
int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow) {
    HANDLE hMutex = CreateMutexA(NULL, TRUE, "Global\\LensOcrMutex");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        MessageBoxA(NULL, "Lens OCR is already running in the system tray.", "Lens OCR", MB_OK | MB_ICONINFORMATION);
        return 0;
    }

    WNDCLASSEXA wc = { 0 };
    wc.cbSize = sizeof(WNDCLASSEXA);
    wc.lpfnWndProc = HelperWndProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = "LensOcrHelperClass";
    
    if (!RegisterClassExA(&wc)) {
        MessageBoxA(NULL, "Failed to register helper window class.", "Error", MB_OK | MB_ICONERROR);
        CloseHandle(hMutex);
        return 1;
    }

    g_hHelperWnd = CreateWindowExA(0, "LensOcrHelperClass", "Lens OCR Helper", 
                                  0, 0, 0, 0, 0, HWND_MESSAGE, NULL, hInstance, NULL);
    
    if (!g_hHelperWnd) {
        MessageBoxA(NULL, "Failed to create helper window.", "Error", MB_OK | MB_ICONERROR);
        CloseHandle(hMutex);
        return 1;
    }

    WNDCLASSEXA wcSel = { 0 };
    wcSel.cbSize = sizeof(WNDCLASSEXA);
    wcSel.lpfnWndProc = SelectionWndProc;
    wcSel.hInstance = hInstance;
    wcSel.lpszClassName = "SelectionOverlayClass";
    wcSel.hCursor = LoadCursor(NULL, IDC_CROSS);
    if (!RegisterClassExA(&wcSel)) {
        MessageBoxA(NULL, "Failed to register selection overlay class.", "Error", MB_OK | MB_ICONERROR);
        CloseHandle(hMutex);
        return 1;
    }

    if (!HasStartupFlag()) {
        ShowInstructionsBox(g_hHelperWnd);
    }

    MSG msg;
    while (GetMessage(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }

    CloseHandle(hMutex);
    return (int)msg.wParam;
}
