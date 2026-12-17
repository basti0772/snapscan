#include "TwainDataSource.h"

#include "snapscan/image.h"
#include "snapscan/log.h"

#include <windows.h>

#include <algorithm>
#include <cstring>
#include <fstream>

namespace snapscan::twain {
namespace {

bool readSpoolAt(const std::filesystem::path& path, std::uint64_t offset, void* dest,
                 std::uint64_t count) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        return false;
    }
    in.seekg(static_cast<std::streamoff>(offset));
    in.read(reinterpret_cast<char*>(dest), static_cast<std::streamsize>(count));
    return static_cast<std::uint64_t>(in.gcount()) == count;
}

bool readWholeSpool(const std::filesystem::path& path, std::vector<std::uint8_t>& out) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in) {
        return false;
    }
    const std::streamoff size = in.tellg();
    if (size < 0) {
        return false;
    }
    in.seekg(0);
    out.resize(static_cast<std::size_t>(size));
    if (size > 0) {
        in.read(reinterpret_cast<char*>(out.data()), size);
        return in.gcount() == size;
    }
    return true;
}

// Baut ein Windows-DIB (Bottom-up) aus Engine-Zeilen (oben->unten,
// chunky). Nur 8/1 Bit je Kanal (16 Bit hat kein Native-Standard).
HGLOBAL buildDib(const std::vector<std::uint8_t>& topDown, std::uint32_t width,
                 std::uint32_t height, std::uint32_t channels, std::uint32_t depth,
                 TW_UINT16 pixelType, std::uint32_t dpi) {
    const TW_UINT16 bitsPerPixelIn = static_cast<TW_UINT16>(channels * depth);
    const std::uint32_t paletteEntries = depth == 1 ? 2 : (pixelType == TWPT_GRAY ? 256 : 0);
    const std::uint32_t dibBpp = depth == 1 ? 1 : (pixelType == TWPT_GRAY ? 8 : 24);
    const std::uint64_t srcRow = topDown.size() / (height != 0 ? height : 1);
    const std::uint64_t dstRowUnpadded =
        (static_cast<std::uint64_t>(width) * bitsPerPixelIn + 7) / 8;
    const std::uint64_t dstRow = ((dstRowUnpadded + 3) / 4) * 4;
    const std::uint64_t pixelBytes = dstRow * height;
    const std::uint64_t total = sizeof(BITMAPINFOHEADER) + paletteEntries * sizeof(RGBQUAD) +
                                pixelBytes;
    if (total > 0x7fffffffULL || total == 0) {
        return nullptr;
    }
    HGLOBAL handle = ::GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT, static_cast<SIZE_T>(total));
    if (handle == nullptr) {
        return nullptr;
    }
    auto* mem = static_cast<std::uint8_t*>(::GlobalLock(handle));
    if (mem == nullptr) {
        ::GlobalFree(handle);
        return nullptr;
    }
    auto* header = reinterpret_cast<BITMAPINFOHEADER*>(mem);
    header->biSize = sizeof(BITMAPINFOHEADER);
    header->biWidth = static_cast<LONG>(width);
    header->biHeight = static_cast<LONG>(height); // positiv = Bottom-up
    header->biPlanes = 1;
    header->biBitCount = static_cast<WORD>(dibBpp);
    header->biCompression = BI_RGB;
    header->biSizeImage = static_cast<DWORD>(pixelBytes);
    header->biXPelsPerMeter = static_cast<LONG>(dpi * 39.3701);
    header->biYPelsPerMeter = static_cast<LONG>(dpi * 39.3701);
    header->biClrUsed = paletteEntries;
    header->biClrImportant = paletteEntries;
    std::uint8_t* palette = mem + sizeof(BITMAPINFOHEADER);
    for (std::uint32_t i = 0; i < paletteEntries; ++i) {
        const std::uint8_t v = paletteEntries == 2 ? static_cast<std::uint8_t>(i * 255) : static_cast<std::uint8_t>(i);
        palette[i * 4 + 0] = v;
        palette[i * 4 + 1] = v;
        palette[i * 4 + 2] = v;
        palette[i * 4 + 3] = 0;
    }
    std::uint8_t* pixels = palette + paletteEntries * sizeof(RGBQUAD);
    for (std::uint32_t y = 0; y < height; ++y) {
        const std::uint32_t srcY = y;
        const std::uint32_t dstY = height - 1 - y;
        const std::uint8_t* src = topDown.data() + static_cast<std::size_t>(srcY * srcRow);
        std::uint8_t* dst = pixels + static_cast<std::size_t>(dstY * dstRow);
        if (depth == 1) {
            const std::uint64_t n = std::min<std::uint64_t>(srcRow, dstRowUnpadded);
            std::memcpy(dst, src, static_cast<std::size_t>(n));
        } else if (channels == 3) {
            for (std::uint32_t x = 0; x < width; ++x) {
                dst[x * 3 + 0] = src[x * 3 + 2]; // B
                dst[x * 3 + 1] = src[x * 3 + 1]; // G
                dst[x * 3 + 2] = src[x * 3 + 0]; // R
            }
        } else {
            std::memcpy(dst, src, static_cast<std::size_t>(dstRowUnpadded));
        }
    }
    ::GlobalUnlock(handle);
    (void)bitsPerPixelIn;
    return handle;
}

const char* conditionText(TW_UINT16 code) {
    switch (code) {
        case TWCC_SUCCESS: return "OK";
        case TWCC_BADCAP: return "Capability wird nicht unterstuetzt";
        case TWCC_BADVALUE: return "ungueltiger Capability-Wert";
        case TWCC_BADPROTOCOL: return "nicht unterstuetztes Daten-/Nachrichtenpaar";
        case TWCC_SEQERROR: return "ungueltige Aufrufreihenfolge";
        case TWCC_DENIED: return "Zugriff verweigert";
        case TWCC_CHECKDEVICEONLINE: return "Scanner nicht bereit/verbunden";
        case TWCC_LOWMEMORY: return "nicht genuegend Speicher";
        case TWCC_FILEWRITEERROR: return "Dateifehler";
        case TWCC_CAPUNSUPPORTED: return "Capability nicht unterstuetzt";
        case TWCC_CAPBADOPERATION: return "Operation fuer Capability nicht erlaubt";
        default: return "TWAIN-Fehler";
    }
}

} // namespace

TW_UINT16 TwainDataSource::handlePendingXfers(TW_UINT16 msg, TW_MEMREF data) {
    auto* pending = reinterpret_cast<pTW_PENDINGXFERS>(data);
    if (pending == nullptr) {
        return fail(TWCC_BADPROTOCOL);
    }
    if (msg == MSG_GET) {
        collectFinishedScan();
        pending->Count = (hasImage_ && state_.load() == static_cast<int>(TwainState::TransferReady))
                             ? 1
                             : 0;
        // Flachbett ohne ADF: genau ein Bild je ENABLEDS-Session,
        // daher ist das bereitstehende Bild zugleich das letzte
        // (EOJ=1). Mit EOJ=0 versuchte NAPS2 nach ENDXFER eine
        // weitere Uebertragung ohne Bild (IMAGEINFO -> SEQERROR,
        // Live-Befund 2026-12-15).
        pending->EOJ = pending->Count > 0 ? 1 : 0;
        return succeed();
    }
    if (msg == MSG_ENDXFER) {
        collectFinishedScan();
        if (!hasImage_) {
            pending->Count = 0;
            pending->EOJ = 1;
            return fail(TWCC_SEQERROR);
        }
        discardImageLocked();
        state_.store(static_cast<int>(TwainState::Enabled));
        // Spec: Der DS fuellt die Struktur mit den verbleibenden
        // Transfers. Flachbett: nach diesem Bild keine weiteren
        // (Count=0, EOJ=1). Ohne das Fuellen wiederholt NTwain
        // (NAPS2) die Schleife mit dem alten Count=1 und fragt ein
        // nicht vorhandenes naechstes Bild ab (IMAGEINFO -> SEQERROR,
        // Live-Befund 2026-12-15).
        pending->Count = 0;
        pending->EOJ = 1;
        return succeed();
    }
    if (msg == MSG_RESET) {
        // Stepdown 6->5 (TWAIN-Spec): offene Transfers verwerfen.
        // NTwain/NAPS2 nutzt dies in ForceStepDown und erwartet Erfolg.
        collectFinishedScan();
        const int state = state_.load();
        if (state == static_cast<int>(TwainState::Enabled) ||
            state == static_cast<int>(TwainState::TransferReady) ||
            state == static_cast<int>(TwainState::Transferring)) {
            discardImageLocked();
            state_.store(static_cast<int>(TwainState::Enabled));
            pending->Count = 0;
            pending->EOJ = 1;
            return succeed();
        }
        pending->Count = 0;
        pending->EOJ = 1;
        return fail(TWCC_SEQERROR);
    }
    return fail(TWCC_BADPROTOCOL);
}

TW_UINT16 TwainDataSource::handleSetupMemXfer(TW_MEMREF data) {
    collectFinishedScan();
    if (!hasImage_) {
        return fail(TWCC_SEQERROR);
    }
    auto* setup = reinterpret_cast<pTW_SETUPMEMXFER>(data);
    if (setup == nullptr) {
        return fail(TWCC_BADPROTOCOL);
    }
    const std::uint64_t row = image_.rowBytes;
    setup->MinBufSize = static_cast<TW_UINT32>(std::max<std::uint64_t>(row, 64));
    std::uint64_t preferred = row * 8;
    preferred = std::clamp<std::uint64_t>(preferred, 64ULL * 1024ULL, 4ULL * 1024ULL * 1024ULL);
    std::uint64_t maximum = std::clamp<std::uint64_t>(row * 64, preferred, 64ULL * 1024ULL * 1024ULL);
    setup->Preferred = static_cast<TW_UINT32>(preferred);
    setup->MaxBufSize = static_cast<TW_UINT32>(maximum);
    return succeed();
}

TW_UINT16 TwainDataSource::handleSetupFileXfer(TW_MEMREF data) {
    auto* setup = reinterpret_cast<pTW_SETUPFILEXFER>(data);
    if (setup == nullptr) {
        return fail(TWCC_BADPROTOCOL);
    }
    if (setup->Format != TWFF_BMP) {
        return fail(TWCC_BADVALUE);
    }
    fileXferPath_.assign(setup->FileName, setup->FileName + std::strlen(setup->FileName));
    fileXferFormat_ = setup->Format;
    return succeed();
}

TW_UINT16 TwainDataSource::handleImageInfo(TW_MEMREF data) {
    collectFinishedScan();
    if (!hasImage_) {
        return fail(TWCC_SEQERROR);
    }
    auto* info = reinterpret_cast<pTW_IMAGEINFO>(data);
    if (info == nullptr) {
        return fail(TWCC_BADPROTOCOL);
    }
    info->XResolution = makeFix32(static_cast<double>(image_.dpi));
    info->YResolution = makeFix32(static_cast<double>(image_.dpi));
    info->ImageWidth = static_cast<TW_INT32>(image_.width);
    info->ImageLength = static_cast<TW_INT32>(image_.height);
    info->SamplesPerPixel = static_cast<TW_INT16>(image_.channels);
    for (int i = 0; i < 8; ++i) {
        info->BitsPerSample[i] = i < static_cast<int>(image_.channels)
                                      ? static_cast<TW_INT16>(image_.bitDepth)
                                      : 0;
    }
    info->BitsPerPixel = static_cast<TW_INT16>(image_.channels * image_.bitDepth);
    info->Planar = FALSE; // chunky/interleaved
    info->PixelType = static_cast<TW_INT16>(image_.pixelType);
    info->Compression = TWCP_NONE;
    return succeed();
}

TW_UINT16 TwainDataSource::handleImageLayout(TW_UINT16 msg, TW_MEMREF data) {
    auto* layout = reinterpret_cast<pTW_IMAGELAYOUT>(data);
    if (layout == nullptr) {
        return fail(TWCC_BADPROTOCOL);
    }
    if (msg == MSG_GET) {
        const std::uint32_t dpiX = settings_.xDpi;
        const std::uint32_t dpiY = settings_.yDpi;
        layout->Frame.Left = makeFix32(mmToUnitValue(settings_.frameLeftMm, settings_.units, dpiX));
        layout->Frame.Top = makeFix32(mmToUnitValue(settings_.frameTopMm, settings_.units, dpiY));
        layout->Frame.Right =
            makeFix32(mmToUnitValue(settings_.frameLeftMm + settings_.frameWidthMm, settings_.units, dpiX));
        layout->Frame.Bottom = makeFix32(
            mmToUnitValue(settings_.frameTopMm + settings_.frameHeightMm, settings_.units, dpiY));
        layout->DocumentNumber = 0;
        layout->PageNumber = 0;
        layout->FrameNumber = 0;
        return succeed();
    }
    if (msg == MSG_SET) {
        const double left = unitValueToMm(fix32ToDouble(layout->Frame.Left), settings_.units,
                                          settings_.xDpi);
        const double top = unitValueToMm(fix32ToDouble(layout->Frame.Top), settings_.units,
                                         settings_.yDpi);
        const double right = unitValueToMm(fix32ToDouble(layout->Frame.Right), settings_.units,
                                           settings_.xDpi);
        const double bottom = unitValueToMm(fix32ToDouble(layout->Frame.Bottom), settings_.units,
                                            settings_.yDpi);
        const double widthMm = right - left;
        const double heightMm = bottom - top;
        // Etappe 8c: Grenze der gewaehlten Quelle (Flachbett oder
        // Transparency 55x125 mm), nicht immer die Glasflaeche.
        double maxW = kMaxWidthMm;
        double maxH = kMaxHeightMm;
        sourceMaxAreaMm(settings_.lightPath, maxW, maxH);
        if (left < -0.01 || top < -0.01 || widthMm <= 0.0 || heightMm <= 0.0 ||
            left + widthMm > maxW + 0.01 || top + heightMm > maxH + 0.01) {
            return fail(TWCC_BADVALUE);
        }
        settings_.frameLeftMm = std::max(left, 0.0);
        settings_.frameTopMm = std::max(top, 0.0);
        settings_.frameWidthMm = std::min(widthMm, maxW - settings_.frameLeftMm);
        settings_.frameHeightMm = std::min(heightMm, maxH - settings_.frameTopMm);
        return succeed();
    }
    return fail(TWCC_BADPROTOCOL);
}

TW_UINT16 TwainDataSource::handleMemXfer(TW_MEMREF data) {
    collectFinishedScan();
    if (!hasImage_) {
        return fail(TWCC_SEQERROR);
    }
    auto* xfer = reinterpret_cast<pTW_IMAGEMEMXFER>(data);
    if (xfer == nullptr || xfer->Memory.TheMem == nullptr || xfer->Memory.Length == 0) {
        return fail(TWCC_BADPROTOCOL);
    }
    void* buffer = ::GlobalLock(static_cast<HGLOBAL>(xfer->Memory.TheMem));
    if (buffer == nullptr) {
        return fail(TWCC_LOWMEMORY);
    }
    const std::uint64_t remaining = image_.totalBytes - transferOffset_;
    const std::uint64_t count = std::min<std::uint64_t>(remaining, xfer->Memory.Length);
    const bool ok = readSpoolAt(spoolPath_, transferOffset_, buffer, count);
    ::GlobalUnlock(static_cast<HGLOBAL>(xfer->Memory.TheMem));
    if (!ok) {
        return fail(TWCC_OPERATIONERROR);
    }
    transferOffset_ += count;
    xfer->Compression = TWCP_NONE;
    xfer->BytesPerRow = static_cast<TW_UINT32>(image_.rowBytes);
    xfer->Columns = image_.width;
    xfer->Rows = image_.rowBytes != 0 ? static_cast<TW_UINT32>(count / image_.rowBytes) : 0;
    xfer->XOffset = 0;
    xfer->YOffset = 0;
    xfer->BytesWritten = static_cast<TW_UINT32>(count);
    xfer->Memory.Flags |= TWMF_APPOWNS;
    state_.store(static_cast<int>(TwainState::Transferring));
    return transferOffset_ >= image_.totalBytes ? TWRC_XFERDONE : succeed();
}

TW_UINT16 TwainDataSource::handleNativeXfer(TW_MEMREF data) {
    collectFinishedScan();
    if (!hasImage_) {
        return fail(TWCC_SEQERROR);
    }
    if (image_.bitDepth == 16) {
        return fail(TWCC_BADVALUE); // kein Native-Standardformat; MEMORY/FILE nutzen
    }
    if (image_.totalBytes > kNativeMaxBytes) {
        return fail(TWCC_LOWMEMORY);
    }
    if (transferOffset_ >= image_.totalBytes) {
        return fail(TWCC_SEQERROR);
    }
    std::vector<std::uint8_t> rows;
    if (!readWholeSpool(spoolPath_, rows)) {
        return fail(TWCC_OPERATIONERROR);
    }
    HGLOBAL dib = buildDib(rows, image_.width, image_.height, image_.channels, image_.bitDepth,
                           image_.pixelType, image_.dpi);
    if (dib == nullptr) {
        return fail(TWCC_LOWMEMORY);
    }
    *reinterpret_cast<TW_MEMREF*>(data) = dib;
    transferOffset_ = image_.totalBytes;
    state_.store(static_cast<int>(TwainState::Transferring));
    return TWRC_XFERDONE;
}

TW_UINT16 TwainDataSource::handleFileXfer(TW_MEMREF data) {
    (void)data;
    collectFinishedScan();
    if (!hasImage_) {
        return fail(TWCC_SEQERROR);
    }
    if (fileXferPath_.empty() || fileXferFormat_ != TWFF_BMP) {
        return fail(TWCC_SEQERROR);
    }
    ImageBuffer image;
    image.width = image_.width;
    image.height = image_.height;
    image.channels = image_.channels;
    image.bitDepth = image_.bitDepth;
    if (!readWholeSpool(spoolPath_, image.pixels)) {
        return fail(TWCC_OPERATIONERROR);
    }
    const ImageWriteResult written = writeBmp(fileXferPath_, image, image_.dpi, image_.dpi);
    if (!written.ok) {
        if (logger_ != nullptr) {
            logger_->error("TwainDS.fileXfer", written.message);
        }
        return fail(TWCC_FILEWRITEERROR);
    }
    transferOffset_ = image_.totalBytes;
    state_.store(static_cast<int>(TwainState::Transferring));
    return TWRC_XFERDONE;
}

TW_UINT16 TwainDataSource::handleEventMsg(TW_MEMREF data) {
    collectFinishedScan();
    auto* event = reinterpret_cast<pTW_EVENT>(data);
    if (event == nullptr) {
        return TWRC_NOTDSEVENT;
    }
    if (uiClosePending_.exchange(false)) {
        event->TWMessage = MSG_CLOSEDSREQ;
        return TWRC_DSEVENT;
    }
    if (hasImage_ && state_.load() == static_cast<int>(TwainState::TransferReady)) {
        event->TWMessage = MSG_XFERREADY;
        return TWRC_DSEVENT;
    }
    event->TWMessage = MSG_NULL;
    return TWRC_NOTDSEVENT;
}

TW_UINT16 TwainDataSource::handleStatus(TW_MEMREF data) {
    if (data == nullptr) {
        return TWRC_FAILURE;
    }
    auto* status = reinterpret_cast<pTW_STATUS>(data);
    status->ConditionCode = lastCondition_.load();
    status->Data = 0;
    return TWRC_SUCCESS;
}

TW_UINT16 TwainDataSource::handleStatusUtf8(TW_MEMREF data) {
    if (data == nullptr) {
        return TWRC_FAILURE;
    }
    auto* status = reinterpret_cast<pTW_STATUSUTF8>(data);
    status->Status.ConditionCode = lastCondition_.load();
    status->Status.Data = 0;
    const char* text = conditionText(lastCondition_.load());
    const std::size_t len = std::strlen(text);
    HGLOBAL handle = ::GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT, len + 1);
    if (handle == nullptr) {
        return fail(TWCC_LOWMEMORY);
    }
    void* p = ::GlobalLock(handle);
    if (p == nullptr) {
        ::GlobalFree(handle);
        return fail(TWCC_LOWMEMORY);
    }
    std::memcpy(p, text, len + 1);
    ::GlobalUnlock(handle);
    status->Size = static_cast<TW_UINT32>(len);
    status->UTF8string = handle;
    lastCondition_.store(TWCC_SUCCESS);
    return TWRC_SUCCESS;
}

TW_UINT16 TwainDataSource::handleCallback(TW_MEMREF data) {
    if (data == nullptr) {
        return fail(TWCC_BADPROTOCOL);
    }
    // TW_CALLBACK und TW_CALLBACK2 beginnen identisch (Proc), RefCon
    // ist in beiden Faellen zeigergross (2.4: TW_CALLBACK2 bevorzugt).
    auto* cb2 = reinterpret_cast<pTW_CALLBACK2>(data);
    callbackProc_ = reinterpret_cast<TW_MEMREF>(cb2->CallBackProc);
    callbackRef_ = cb2->RefCon;
    callbackMessage_ = cb2->Message;
    callbackRegistered_ = callbackProc_ != nullptr;
    if (logger_ != nullptr) {
        char detail[160] = {};
        std::snprintf(detail, sizeof(detail), "proc=%p refcon=%llu message=%d", callbackProc_,
                      static_cast<unsigned long long>(callbackRef_), callbackMessage_);
        logger_->info("TwainDS.callback", detail);
    }
    return succeed();
}

} // namespace snapscan::twain
