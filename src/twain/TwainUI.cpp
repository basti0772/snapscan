#include "TwainUI.h"

#include "TwainDataSource.h"

#include <commctrl.h>
#include <windowsx.h>

#include <algorithm>
#include <cstdio>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

namespace snapscan::twain {
namespace {

constexpr wchar_t kMainClass[] = L"SnapScanTwainMainWindow";
constexpr wchar_t kPreviewClass[] = L"SnapScanTwainPreviewPane";

constexpr int kIdSource = 1016;
constexpr int kIdFilmType = 1017;
constexpr int kIdResolution = 1001;
constexpr int kIdPixelType = 1002;
constexpr int kIdDepth = 1003;
constexpr int kIdMech = 1004;
constexpr int kIdBrightness = 1005;
constexpr int kIdContrast = 1006;
constexpr int kIdGamma = 1007;
constexpr int kIdThreshold = 1008;
constexpr int kIdPreview = 1010;
constexpr int kIdScan = 1011;
constexpr int kIdCancel = 1012;
constexpr int kIdStatus = 1013;
constexpr int kIdProgress = 1014;
constexpr int kIdSelInfo = 1015;
constexpr int kTimerScan = 2001;

struct UiState {
    TwainDataSource* ds = nullptr;
    HWND window = nullptr;
    HWND previewPane = nullptr;
    HWND source = nullptr;
    HWND filmType = nullptr;
    HWND resolution = nullptr;
    HWND pixelType = nullptr;
    HWND depth = nullptr;
    HWND mech = nullptr;
    HWND brightness = nullptr;
    HWND contrast = nullptr;
    HWND gamma = nullptr;
    HWND threshold = nullptr;
    HWND status = nullptr;
    HWND progress = nullptr;
    HWND selInfo = nullptr;
    HWND scanButton = nullptr;
    HWND previewButton = nullptr;
    TwainSettings initial{};
    ImageBuffer preview;
    bool hasPreview = false;
    bool selecting = false;
    bool hasSelection = false;
    int selStartX = 0;
    int selStartY = 0;
    int selEndX = 0;
    int selEndY = 0;
    bool result = false;
};

void setStatus(UiState& state, const std::wstring& text) {
    if (state.status != nullptr) {
        ::SetWindowTextW(state.status, text.c_str());
    }
}

HWND makeLabel(HWND parent, int x, int y, int width, const wchar_t* text) {
    return ::CreateWindowExW(0, L"STATIC", text, WS_CHILD | WS_VISIBLE, x, y, width, 18, parent,
                             nullptr, nullptr, nullptr);
}

HWND makeCombo(HWND parent, int id, int x, int y, int width) {
    return ::CreateWindowExW(0, L"COMBOBOX", L"", WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST,
                             x, y, width, 220, parent, reinterpret_cast<HMENU>(INT_PTR(id)),
                             nullptr, nullptr);
}

void addComboItem(HWND combo, const wchar_t* text) {
    ::SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(text));
}

void addComboItemData(HWND combo, const wchar_t* text, std::uintptr_t data) {
    const LRESULT index = ::SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(text));
    if (index != CB_ERR) {
        ::SendMessageW(combo, CB_SETITEMDATA, static_cast<WPARAM>(index),
                       static_cast<LPARAM>(data));
    }
}

int comboData(HWND combo, int fallback) {
    const LRESULT index = ::SendMessageW(combo, CB_GETCURSEL, 0, 0);
    if (index == CB_ERR) {
        return fallback;
    }
    const LRESULT data = ::SendMessageW(combo, CB_GETITEMDATA, static_cast<WPARAM>(index), 0);
    return data == CB_ERR ? fallback : static_cast<int>(data);
}

void selectComboData(HWND combo, int wanted) {
    const LRESULT count = ::SendMessageW(combo, CB_GETCOUNT, 0, 0);
    for (LRESULT i = 0; i < count; ++i) {
        const LRESULT data = ::SendMessageW(combo, CB_GETITEMDATA, static_cast<WPARAM>(i), 0);
        if (data != CB_ERR && static_cast<int>(data) == wanted) {
            ::SendMessageW(combo, CB_SETCURSEL, static_cast<WPARAM>(i), 0);
            return;
        }
    }
    if (count > 0) {
        ::SendMessageW(combo, CB_SETCURSEL, 0, 0);
    }
}

int comboValue(HWND combo, int fallback = 0) {
    const LRESULT index = ::SendMessageW(combo, CB_GETCURSEL, 0, 0);
    if (index == CB_ERR) {
        return fallback;
    }
    wchar_t buffer[64] = {};
    ::SendMessageW(combo, CB_GETLBTEXT, static_cast<WPARAM>(index),
                   reinterpret_cast<LPARAM>(buffer));
    return static_cast<int>(std::wcstol(buffer, nullptr, 10));
}

HWND makeSlider(HWND parent, int id, int x, int y, int width, int minValue, int maxValue,
                int value) {
    HWND slider = ::CreateWindowExW(0, TRACKBAR_CLASS, L"",
                                    WS_CHILD | WS_VISIBLE | TBS_HORZ | TBS_AUTOTICKS, x, y, width,
                                    28, parent, reinterpret_cast<HMENU>(INT_PTR(id)), nullptr,
                                    nullptr);
    ::SendMessageW(slider, TBM_SETRANGE, TRUE, MAKELPARAM(minValue, maxValue));
    ::SendMessageW(slider, TBM_SETPOS, TRUE, static_cast<LPARAM>(value));
    ::SendMessageW(slider, TBM_SETTICFREQ, static_cast<WPARAM>((maxValue - minValue) / 10 + 1), 0);
    return slider;
}

int sliderValue(HWND slider, int fallback) {
    if (slider == nullptr) {
        return fallback;
    }
    return static_cast<int>(::SendMessageW(slider, TBM_GETPOS, 0, 0));
}

HWND makeButton(HWND parent, int id, int x, int y, int width, const wchar_t* text) {
    return ::CreateWindowExW(0, L"BUTTON", text, WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, x, y,
                             width, 30, parent, reinterpret_cast<HMENU>(INT_PTR(id)), nullptr,
                             nullptr);
}

void refreshDepthCombo(UiState& state) {
    const int pixel = comboData(state.pixelType, TWPT_RGB);
    const int mech = comboData(state.mech, TWSX_MEMORY);
    const int wanted = comboValue(state.depth, pixel == TWPT_BW ? 1 : 8);
    ::SendMessageW(state.depth, CB_RESETCONTENT, 0, 0);
    if (pixel == TWPT_BW) {
        addComboItem(state.depth, L"1 Bit");
    } else {
        addComboItem(state.depth, L"8 Bit");
        if (mech != TWSX_NATIVE) {
            addComboItem(state.depth, L"16 Bit");
        }
    }
    // Gewuenschte Tiefe wieder auswaehlen, wenn vorhanden.
    const LRESULT count = ::SendMessageW(state.depth, CB_GETCOUNT, 0, 0);
    bool found = false;
    for (LRESULT i = 0; i < count; ++i) {
        wchar_t buffer[64] = {};
        ::SendMessageW(state.depth, CB_GETLBTEXT, static_cast<WPARAM>(i),
                       reinterpret_cast<LPARAM>(buffer));
        if (static_cast<int>(std::wcstol(buffer, nullptr, 10)) == wanted) {
            ::SendMessageW(state.depth, CB_SETCURSEL, static_cast<WPARAM>(i), 0);
            found = true;
            break;
        }
    }
    if (!found) {
        ::SendMessageW(state.depth, CB_SETCURSEL, 0, 0);
    }
}

// Maximale Flaeche der in der UI gewaehlten Quelle (Etappe 8c):
// Flatbed 216x297 mm, Transparency 55x125 mm (zentrale Tabelle).
void sourceMaxMm(const UiState& state, double& widthMm, double& heightMm) {
    const int lightPath = state.source != nullptr
                              ? comboData(state.source, state.initial.lightPath)
                              : state.initial.lightPath;
    widthMm = kMaxWidthMm;
    heightMm = kMaxHeightMm;
    sourceMaxAreaMm(static_cast<TW_UINT16>(lightPath), widthMm, heightMm);
}

// Filmtyp nur auf der Transparency-Quelle waehlbar (Etappe 8c);
// auf dem Flachbett deaktiviert (Negativtypen lehnt die Engine
// dort ab, PositivFilm ist der Rohdaten-Passthrough).
void refreshFilmTypeCombo(UiState& state) {
    if (state.filmType == nullptr || state.source == nullptr) {
        return;
    }
    const bool transmissive = comboData(state.source, TWLP_REFLECTIVE) == TWLP_TRANSMISSIVE;
    ::EnableWindow(state.filmType, transmissive ? TRUE : FALSE);
    if (!transmissive) {
        selectComboData(state.filmType, static_cast<int>(FilmType::PositiveFilm));
    }
}

// Auswahl im Vorschaufenster (Bildpixel) -> physischer Rahmen in mm.
// Die Vorschau deckt immer die volle Flaeche der gewaehlten Quelle ab.
bool selectionFrameMm(const UiState& state, double& leftMm, double& topMm, double& widthMm,
                      double& heightMm) {
    if (!state.hasPreview || !state.hasSelection || state.preview.width == 0 ||
        state.preview.height == 0) {
        return false;
    }
    const int x0 = std::min(state.selStartX, state.selEndX);
    const int x1 = std::max(state.selStartX, state.selEndX);
    const int y0 = std::min(state.selStartY, state.selEndY);
    const int y1 = std::max(state.selStartY, state.selEndY);
    if (x1 - x0 < 8 || y1 - y0 < 8) {
        return false;
    }
    double maxW = kMaxWidthMm;
    double maxH = kMaxHeightMm;
    sourceMaxMm(state, maxW, maxH);
    leftMm = static_cast<double>(x0) * maxW / state.preview.width;
    topMm = static_cast<double>(y0) * maxH / state.preview.height;
    widthMm = static_cast<double>(x1 - x0) * maxW / state.preview.width;
    heightMm = static_cast<double>(y1 - y0) * maxH / state.preview.height;
    return true;
}

bool applySettings(UiState& state) {
    TwainSettings settings = state.ds->settings();
    settings.xDpi = static_cast<std::uint32_t>(comboValue(state.resolution, 300));
    settings.yDpi = settings.xDpi;
    settings.pixelType = static_cast<TW_UINT16>(comboData(state.pixelType, TWPT_RGB));
    settings.bitDepth = static_cast<TW_UINT16>(comboValue(state.depth, 8));
    settings.xferMech = static_cast<TW_UINT16>(comboData(state.mech, TWSX_MEMORY));
    // Etappe 8c: Quelle (ICAP_LIGHTPATH) und Filmtyp. Auf dem
    // Flachbett ist der Filmtyp wirkungslos (Combo deaktiviert,
    // erzwungen PositivFilm; die Engine lehnt Negativ auf Flatbed
    // ohnehin ehrlich ab).
    settings.lightPath = static_cast<TW_UINT16>(comboData(state.source, TWLP_REFLECTIVE));
    settings.filmType = settings.lightPath == TWLP_TRANSMISSIVE
                            ? static_cast<FilmType>(comboData(state.filmType, 0))
                            : FilmType::PositiveFilm;
    // Rahmen ohne Auswahl in die (ggf. kleinere) Quellenflaeche
    // klemmen, z. B. voller Flachbett-Rahmen nach Wechsel auf TPU.
    {
        double maxW = kMaxWidthMm;
        double maxH = kMaxHeightMm;
        sourceMaxAreaMm(settings.lightPath, maxW, maxH);
        settings.frameWidthMm = std::min(settings.frameWidthMm, maxW);
        settings.frameHeightMm = std::min(settings.frameHeightMm, maxH);
        settings.frameLeftMm =
            std::min(settings.frameLeftMm, std::max(0.0, maxW - settings.frameWidthMm));
        settings.frameTopMm =
            std::min(settings.frameTopMm, std::max(0.0, maxH - settings.frameHeightMm));
    }
    settings.brightness = sliderValue(state.brightness, 0);
    settings.contrast = sliderValue(state.contrast, 0);
    settings.gamma = sliderValue(state.gamma, 180) / 100.0;
    settings.threshold = sliderValue(state.threshold, 50);
    double left = 0.0, top = 0.0, width = 0.0, height = 0.0;
    if (selectionFrameMm(state, left, top, width, height)) {
        settings.frameLeftMm = left;
        settings.frameTopMm = top;
        settings.frameWidthMm = width;
        settings.frameHeightMm = height;
    }
    if (!state.ds->setSettings(settings)) {
        setStatus(state, L"Einstellungen ungueltig (siehe TWAIN-Status).");
        return false;
    }
    return true;
}

void updateSelectionInfo(UiState& state) {
    double left = 0.0, top = 0.0, width = 0.0, height = 0.0;
    wchar_t buffer[160] = {};
    if (selectionFrameMm(state, left, top, width, height)) {
        swprintf_s(buffer, L"Auswahl: %.1f x %.1f mm ab (%.1f, %.1f)", width, height, left, top);
    } else {
        double maxW = kMaxWidthMm;
        double maxH = kMaxHeightMm;
        sourceMaxMm(state, maxW, maxH);
        swprintf_s(buffer, L"Keine Auswahl: volle Flaeche %.0f x %.0f mm", maxW, maxH);
    }
    ::SetWindowTextW(state.selInfo, buffer);
}

LRESULT CALLBACK previewProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
    auto* state = reinterpret_cast<UiState*>(::GetWindowLongPtrW(::GetParent(hwnd), GWLP_USERDATA));
    switch (message) {
        case WM_PAINT: {
            PAINTSTRUCT ps{};
            HDC dc = ::BeginPaint(hwnd, &ps);
            RECT rect{};
            ::GetClientRect(hwnd, &rect);
            HBRUSH brush = ::CreateSolidBrush(RGB(32, 32, 32));
            ::FillRect(dc, &rect, brush);
            ::DeleteObject(brush);
            if (state != nullptr && state->hasPreview && state->preview.width > 0 &&
                state->preview.bitDepth == 8) {
                // BITMAPINFO enthaelt nur EINEN bmiColors-Eintrag; die
                // 256-Eintraege-Palette braucht ein eigenes Struct
                // (Stack-Ueberlauf mit BITMAPINFO direkt, Live-Befund
                // 2026-12-14: 0xC0000409 in SnapScanTWAIN32.ds).
                struct DibInfo {
                    BITMAPINFOHEADER header;
                    RGBQUAD colors[256];
                };
                DibInfo info{};
                info.header.biSize = sizeof(BITMAPINFOHEADER);
                info.header.biWidth = static_cast<LONG>(state->preview.width);
                info.header.biHeight = -static_cast<LONG>(state->preview.height);
                info.header.biPlanes = 1;
                info.header.biBitCount = 8;
                info.header.biCompression = BI_RGB;
                for (int i = 0; i < 256; ++i) {
                    info.colors[i].rgbBlue = static_cast<BYTE>(i);
                    info.colors[i].rgbGreen = static_cast<BYTE>(i);
                    info.colors[i].rgbRed = static_cast<BYTE>(i);
                    info.colors[i].rgbReserved = 0;
                }
                ::StretchDIBits(dc, 0, 0, rect.right, rect.bottom, 0, 0,
                                static_cast<int>(state->preview.width),
                                static_cast<int>(state->preview.height),
                                state->preview.pixels.data(),
                                reinterpret_cast<BITMAPINFO*>(&info), DIB_RGB_COLORS, SRCCOPY);
                if (state->hasSelection || state->selecting) {
                    const int x0 = std::min(state->selStartX, state->selEndX) * rect.right /
                                   static_cast<int>(state->preview.width);
                    const int x1 = std::max(state->selStartX, state->selEndX) * rect.right /
                                   static_cast<int>(state->preview.width);
                    const int y0 = std::min(state->selStartY, state->selEndY) * rect.bottom /
                                   static_cast<int>(state->preview.height);
                    const int y1 = std::max(state->selStartY, state->selEndY) * rect.bottom /
                                   static_cast<int>(state->preview.height);
                    HPEN pen = ::CreatePen(PS_DASH, 2, RGB(255, 0, 0));
                    HGDIOBJ oldPen = ::SelectObject(dc, pen);
                    HGDIOBJ oldBrush = ::SelectObject(dc, ::GetStockObject(NULL_BRUSH));
                    ::Rectangle(dc, x0, y0, x1, y1);
                    ::SelectObject(dc, oldBrush);
                    ::SelectObject(dc, oldPen);
                    ::DeleteObject(pen);
                }
            } else {
                ::SetTextColor(dc, RGB(200, 200, 200));
                ::SetBkMode(dc, TRANSPARENT);
                ::DrawTextW(dc, L"Noch keine Vorschau.\n"
                                L"Mit der Maus auf der Flaeche einen Scanbereich aufziehen.",
                            -1, &rect, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            }
            ::EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_LBUTTONDOWN: {
            if (state != nullptr && state->hasPreview) {
                RECT rect{};
                ::GetClientRect(hwnd, &rect);
                const int px = GET_X_LPARAM(lParam);
                const int py = GET_Y_LPARAM(lParam);
                state->selStartX = rect.right > 0
                                       ? px * static_cast<int>(state->preview.width) / rect.right
                                       : 0;
                state->selStartY = rect.bottom > 0
                                       ? py * static_cast<int>(state->preview.height) / rect.bottom
                                       : 0;
                state->selEndX = state->selStartX;
                state->selEndY = state->selStartY;
                state->selecting = true;
                state->hasSelection = false;
                ::SetCapture(hwnd);
                ::InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        }
        case WM_MOUSEMOVE: {
            if (state != nullptr && state->selecting && state->hasPreview) {
                RECT rect{};
                ::GetClientRect(hwnd, &rect);
                const int px = GET_X_LPARAM(lParam);
                const int py = GET_Y_LPARAM(lParam);
                state->selEndX = rect.right > 0
                                     ? px * static_cast<int>(state->preview.width) / rect.right
                                     : 0;
                state->selEndY = rect.bottom > 0
                                     ? py * static_cast<int>(state->preview.height) / rect.bottom
                                     : 0;
                ::InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        }
        case WM_LBUTTONUP: {
            if (state != nullptr && state->selecting) {
                state->selecting = false;
                ::ReleaseCapture();
                double a = 0, b = 0, c = 0, d = 0;
                state->hasSelection = selectionFrameMm(*state, a, b, c, d);
                updateSelectionInfo(*state);
                ::InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        }
    }
    return ::DefWindowProcW(hwnd, message, wParam, lParam);
}

void createControls(UiState& state) {
    HWND parent = state.window;
    HINSTANCE instance = reinterpret_cast<HINSTANCE>(::GetWindowLongPtrW(parent, GWLP_HINSTANCE));

    state.previewPane = ::CreateWindowExW(WS_EX_CLIENTEDGE, kPreviewClass, L"",
                                          WS_CHILD | WS_VISIBLE, 10, 10, 560, 560, parent,
                                          nullptr, instance, nullptr);

    const int x = 585;
    int y = 14;
    // Etappe 8c: Scanquelle (ICAP_LIGHTPATH) und Filmtyp. Die
    // Filmtyp-Auswahl gilt nur auf der Transparency-Quelle und ist
    // auf dem Flachbett deaktiviert (siehe refreshFilmTypeCombo).
    makeLabel(parent, x, y, 300, L"Quelle:");
    state.source = makeCombo(parent, kIdSource, x, y + 20, 300);
    addComboItemData(state.source, L"Flachbett (Auflicht)", TWLP_REFLECTIVE);
    addComboItemData(state.source, L"Durchlicht (TPU, Film)", TWLP_TRANSMISSIVE);
    selectComboData(state.source, state.initial.lightPath);

    y += 56;
    makeLabel(parent, x, y, 300, L"Filmtyp (nur Durchlicht):");
    state.filmType = makeCombo(parent, kIdFilmType, x, y + 20, 300);
    addComboItemData(state.filmType, L"Positivfilm (Rohdaten)", static_cast<int>(FilmType::PositiveFilm));
    addComboItemData(state.filmType, L"Farbnegativ (invertiert)", static_cast<int>(FilmType::ColourNegative));
    addComboItemData(state.filmType, L"S/W-Negativ (invertiert)", static_cast<int>(FilmType::BWNegative));
    selectComboData(state.filmType, static_cast<int>(state.initial.filmType));
    refreshFilmTypeCombo(state);

    y += 56;
    makeLabel(parent, x, y, 300, L"Aufloesung (dpi, X=Y):");
    state.resolution = makeCombo(parent, kIdResolution, x, y + 20, 300);
    for (std::uint32_t dpi : supportedResolutions()) {
        addComboItem(state.resolution, std::to_wstring(dpi).c_str());
    }
    {
        const LRESULT count = ::SendMessageW(state.resolution, CB_GETCOUNT, 0, 0);
        for (LRESULT i = 0; i < count; ++i) {
            wchar_t buffer[32] = {};
            ::SendMessageW(state.resolution, CB_GETLBTEXT, static_cast<WPARAM>(i),
                           reinterpret_cast<LPARAM>(buffer));
            if (std::wcstol(buffer, nullptr, 10) == static_cast<long>(state.initial.xDpi)) {
                ::SendMessageW(state.resolution, CB_SETCURSEL, static_cast<WPARAM>(i), 0);
                break;
            }
        }
    }
    y += 56;
    makeLabel(parent, x, y, 300, L"Pixeltyp:");
    state.pixelType = makeCombo(parent, kIdPixelType, x, y + 20, 300);
    addComboItemData(state.pixelType, L"Farbe (RGB)", TWPT_RGB);
    addComboItemData(state.pixelType, L"Graustufen", TWPT_GRAY);
    addComboItemData(state.pixelType, L"Schwarz-Weiss (1 Bit)", TWPT_BW);
    selectComboData(state.pixelType, state.initial.pixelType);

    y += 56;
    makeLabel(parent, x, y, 300, L"Tiefe (Bit je Kanal):");
    state.depth = makeCombo(parent, kIdDepth, x, y + 20, 300);

    y += 56;
    makeLabel(parent, x, y, 300, L"Transfermechanismus:");
    state.mech = makeCombo(parent, kIdMech, x, y + 20, 300);
    addComboItemData(state.mech, L"Memory", TWSX_MEMORY);
    addComboItemData(state.mech, L"Native (DIB)", TWSX_NATIVE);
    addComboItemData(state.mech, L"File (BMP)", TWSX_FILE);
    selectComboData(state.mech, state.initial.xferMech);
    refreshDepthCombo(state);

    y += 60;
    makeLabel(parent, x, y, 300, L"Helligkeit (-400..400):");
    state.brightness = makeSlider(parent, kIdBrightness, x, y + 20, 300, -400, 400,
                                  static_cast<int>(state.initial.brightness));
    y += 62;
    makeLabel(parent, x, y, 300, L"Kontrast (-100..400):");
    state.contrast = makeSlider(parent, kIdContrast, x, y + 20, 300, -100, 400,
                                static_cast<int>(state.initial.contrast));
    y += 62;
    makeLabel(parent, x, y, 300, L"Gamma (0.01..4.00):");
    state.gamma = makeSlider(parent, kIdGamma, x, y + 20, 300, 1, 400,
                             static_cast<int>(state.initial.gamma * 100.0));
    y += 62;
    makeLabel(parent, x, y, 300, L"Schwelle (nur S/W, 0..100):");
    state.threshold = makeSlider(parent, kIdThreshold, x, y + 20, 300, 0, 100,
                                 static_cast<int>(state.initial.threshold));

    y += 60;
    state.previewButton = makeButton(parent, kIdPreview, x, y, 95, L"Vorschau");
    state.scanButton = makeButton(parent, kIdScan, x + 105, y, 95, L"Scannen");
    makeButton(parent, kIdCancel, x + 210, y, 90, L"Abbrechen");

    // Etappe 8c: zwei zusaetzliche Combo-Zeilen oben verschieben
    // Buttons/Statuszeilen um 112 px; Fensterhoehe 800 (showTwainUi).
    state.selInfo = makeLabel(parent, 10, 690, 560, L"Keine Auswahl: volle Flaeche 216 x 297 mm");
    state.status = makeLabel(parent, 10, 712, 950, L"Bereit.");
    state.progress = ::CreateWindowExW(0, PROGRESS_CLASS, L"",
                                       WS_CHILD | WS_VISIBLE | PBS_SMOOTH, 10, 734, 950, 18,
                                       parent, reinterpret_cast<HMENU>(INT_PTR(kIdProgress)),
                                       instance, nullptr);
    ::SendMessageW(state.progress, PBM_SETRANGE, 0, MAKELPARAM(0, 1000));
    ::SendMessageW(state.progress, PBM_SETPOS, 0, 0);
}

LRESULT CALLBACK mainProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
    auto* state = reinterpret_cast<UiState*>(::GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (message) {
        case WM_CREATE: {
            auto* create = reinterpret_cast<CREATESTRUCTW*>(lParam);
            state = static_cast<UiState*>(create->lpCreateParams);
            ::SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(state));
            state->window = hwnd;
            createControls(*state);
            return 0;
        }
        case WM_COMMAND: {
            if (state == nullptr) {
                return 0;
            }
            const int id = LOWORD(wParam);
            if (id == kIdPreview) {
                setStatus(*state, L"Vorschau laeuft (100 dpi, Grau) ...");
                ::UpdateWindow(state->status);
                std::string error;
                ImageBuffer preview;
                if (state->ds->runPreview(preview, error)) {
                    state->preview = std::move(preview);
                    state->hasPreview = true;
                    state->hasSelection = false;
                    ::InvalidateRect(state->previewPane, nullptr, FALSE);
                    setStatus(*state, L"Vorschau bereit.");
                } else {
                    std::wstring wide(error.begin(), error.end());
                    setStatus(*state, L"Vorschau fehlgeschlagen: " + wide);
                }
            } else if (id == kIdScan) {
                if (!applySettings(*state)) {
                    return 0;
                }
                state->result = false;
                if (state->ds->startScanAsync()) {
                    ::EnableWindow(state->scanButton, FALSE);
                    ::EnableWindow(state->previewButton, FALSE);
                    setStatus(*state, L"Scan laeuft ...");
                    ::SetTimer(hwnd, kTimerScan, 100, nullptr);
                } else {
                    wchar_t buffer[128] = {};
                    swprintf_s(buffer, L"Scan konnte nicht gestartet werden (TWCC=%u).",
                               state->ds->lastConditionCode());
                    setStatus(*state, buffer);
                }
            } else if (id == kIdCancel) {
                if (state->ds->scanInProgress()) {
                    state->ds->cancelScan();
                    setStatus(*state, L"Abbruch angefordert ...");
                } else {
                    state->result = false;
                    ::DestroyWindow(hwnd);
                }
            } else if (id == kIdPixelType || id == kIdMech) {
                if (HIWORD(wParam) == CBN_SELCHANGE) {
                    refreshDepthCombo(*state);
                }
            } else if (id == kIdSource) {
                if (HIWORD(wParam) == CBN_SELCHANGE) {
                    // Vorschau/Auswahl gehoeren zur alten Quelle und
                    // sind nach dem Wechsel ungueltig (Etappe 8c).
                    refreshFilmTypeCombo(*state);
                    state->hasPreview = false;
                    state->hasSelection = false;
                    state->preview = ImageBuffer{};
                    ::InvalidateRect(state->previewPane, nullptr, FALSE);
                    updateSelectionInfo(*state);
                }
            }
            return 0;
        }
        case WM_TIMER: {
            if (state != nullptr && wParam == kTimerScan) {
                const double progress = state->ds->scanProgress();
                ::SendMessageW(state->progress, PBM_SETPOS,
                               static_cast<WPARAM>(progress * 1000.0), 0);
                if (!state->ds->scanInProgress()) {
                    // Fertiges Ergebnis einsammeln: hasImage_ wird nur
                    // in collectFinishedScan gesetzt, das im modalen
                    // UI-Pfad von keinem DS-Entry erreicht wird
                    // (Live-Befund 2026-12-14: sonst immer "fehl-
                    // geschlagen (TWCC=0)" trotz erfolgreichem Scan).
                    state->ds->collectFinishedScanIfDone();
                    ::KillTimer(hwnd, kTimerScan);
                    ::EnableWindow(state->scanButton, TRUE);
                    ::EnableWindow(state->previewButton, TRUE);
                    // Ergebnis einsammeln (Zustand 5 -> 6), ohne dass
                    // der naechste Datensatz uebertragen wird, bevor
                    // die Anwendung per ENDXFER bestaetigt.
                    TW_USERINTERFACE dummy{};
                    (void)dummy;
                    if (state->ds->hasImage()) {
                        state->result = true;
                        setStatus(*state, L"Scan fertig. Bild wird an die Anwendung uebergeben.");
                        ::DestroyWindow(hwnd);
                    } else {
                        wchar_t buffer[160] = {};
                        swprintf_s(buffer, L"Scan fehlgeschlagen/abgebrochen (TWCC=%u).",
                                   state->ds->lastConditionCode());
                        setStatus(*state, buffer);
                    }
                }
            }
            return 0;
        }
        case WM_CLOSE: {
            if (state != nullptr && state->ds->scanInProgress()) {
                state->ds->cancelScan();
                setStatus(*state, L"Abbruch angefordert ...");
                return 0;
            }
            ::DestroyWindow(hwnd);
            return 0;
        }
        case WM_DESTROY: {
            ::PostQuitMessage(0);
            return 0;
        }
    }
    return ::DefWindowProcW(hwnd, message, wParam, lParam);
}

} // namespace

bool showTwainUi(TwainDataSource& dataSource, HWND parent) {
    INITCOMMONCONTROLSEX controls{};
    controls.dwSize = sizeof(controls);
    controls.dwICC = ICC_BAR_CLASSES | ICC_STANDARD_CLASSES;
    ::InitCommonControlsEx(&controls);

    HINSTANCE instance = ::GetModuleHandleW(nullptr);
    WNDCLASSEXW mainClass{};
    mainClass.cbSize = sizeof(mainClass);
    mainClass.style = CS_OWNDC;
    mainClass.lpfnWndProc = mainProc;
    mainClass.hInstance = instance;
    mainClass.hCursor = ::LoadCursorW(nullptr, IDC_ARROW);
    mainClass.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    mainClass.lpszClassName = kMainClass;
    ::RegisterClassExW(&mainClass);

    WNDCLASSEXW previewClass = mainClass;
    previewClass.lpfnWndProc = previewProc;
    previewClass.lpszClassName = kPreviewClass;
    previewClass.style = CS_HREDRAW | CS_VREDRAW;
    ::RegisterClassExW(&previewClass);

    UiState state;
    state.ds = &dataSource;
    state.initial = dataSource.settings();

    if (parent != nullptr) {
        ::EnableWindow(parent, FALSE);
    }
    HWND window = ::CreateWindowExW(
        0, kMainClass, L"SnapScan - Epson Perfection 2480 Photo (TWAIN)",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME | WS_MINIMIZEBOX, CW_USEDEFAULT,
        CW_USEDEFAULT, 980, 800, parent, nullptr, instance, &state);
    if (window == nullptr) {
        if (parent != nullptr) {
            ::EnableWindow(parent, TRUE);
        }
        return false;
    }
    dataSource.noteUiWindow(window);
    ::ShowWindow(window, SW_SHOW);
    ::UpdateWindow(window);

    MSG message{};
    while (::IsWindow(window) && ::GetMessageW(&message, nullptr, 0, 0) > 0) {
        ::TranslateMessage(&message);
        ::DispatchMessageW(&message);
    }
    dataSource.noteUiWindow(nullptr);
    if (parent != nullptr && ::IsWindow(parent)) {
        ::EnableWindow(parent, TRUE);
        ::SetForegroundWindow(parent);
    }
    return state.result;
}

} // namespace snapscan::twain
