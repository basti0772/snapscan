#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace snapscan {

class Logger;

enum class TransportStatus {
    Ok,
    NotFound,
    AccessDenied,
    InvalidArgument,
    NotOpen,
    Unsupported,
    Timeout,
    IoError,
    ShortTransfer,
    DeviceGone,
    InvalidResponse,
    Busy
};

struct TransportError {
    TransportStatus status = TransportStatus::Ok;
    std::uint32_t win32Error = 0;
    std::string message;

    [[nodiscard]] bool ok() const { return status == TransportStatus::Ok; }
    explicit operator bool() const { return ok(); }
};

struct TransportResult {
    TransportError error;
    std::size_t bytesTransferred = 0;
    double elapsedMilliseconds = 0.0;

    [[nodiscard]] bool ok() const { return error.ok(); }
    explicit operator bool() const { return ok(); }
};

struct ControlTransferRequest {
    std::uint8_t requestType = 0; // bit 7: Richtung (1 = Device->Host)
    std::uint8_t request = 0;
    std::uint16_t value = 0;
    std::uint16_t index = 0;
    std::span<std::uint8_t> data; // IN: Ausgabeziel, OUT: Eingabedaten
};

struct EndpointInfo {
    std::uint8_t address = 0; // inkl. Richtungsbit (0x80 = IN)
    bool isInput = false;
    std::string type;         // "bulk", "interrupt", "control", "isochronous"
    std::uint16_t maximumPacketSize = 0;
    std::uint8_t interval = 0;
    bool available = false;
    std::string source;       // z. B. "usbscan IOCTL_GET_PIPE_CONFIGURATION"
};

struct DriverInfo {
    bool available = false;
    std::string provider;     // Treiberanbieter (PnP/DEVPKEY)
    std::string version;      // Treiberversion
    std::string infPath;      // veröffentlichtes INF, z. B. oem31.inf
    std::string infSection;   // INF-Abschnitt
    std::string service;      // Kernel-Service, z. B. usbscan
    std::string description;  // Gerätebeschreibung des Treibers
    std::string date;         // Treiberdatum (FILETIME, falls lesbar)
};

struct UsbDescriptorInfo {
    bool available = false;
    std::uint16_t bcdDevice = 0;
    std::uint16_t languageId = 0;
    std::string manufacturer;
    std::string product;
    std::string serialNumber;
    std::uint8_t deviceClass = 0;
    std::uint8_t deviceSubClass = 0;
    std::uint8_t deviceProtocol = 0;
    std::uint8_t numConfigurations = 0;
    std::string source;       // Herkunft der Deskriptordaten
};

struct DeviceInfo {
    std::uint16_t vendorId = 0;
    std::uint16_t productId = 0;
    std::string manufacturerName;   // PnP-Hersteller (kann leer sein)
    std::string productName;        // PnP-Gerätebezeichnung
    std::string serialNumber;       // PnP oder USB-String-Deskriptor nach open()
    std::string deviceInstanceId;
    std::string deviceInterfacePath; // bevorzugter Pfad (Image-USBSCAN vor generischem USB)
    std::vector<std::string> interfacePaths;
    std::string hardwareIds;
    std::string compatibleIds;
    std::string deviceStatus;
    DriverInfo driver;
    UsbDescriptorInfo usbDescriptor;
    std::vector<EndpointInfo> endpoints;
    bool recognized2480 = false;
    bool usbscanBound = false;
    bool supportedScanner = false; // 2480 erkannt UND über usbscan.sys ansprechbar
    std::string supportReason;
};

using DeviceCandidate = DeviceInfo;

// Transportunabhängige USB-Schnittstelle. Die Implementierung
// UsbscanTransport spricht ausschließlich mit dem bereits installierten
// Microsoft-Treiber usbscan.sys (keine eigene INF, kein Kerneltreiber).
class IScannerTransport {
public:
    virtual ~IScannerTransport() = default;

    // PnP-/SetupAPI-Aufzählung ohne Öffnen und ohne Scannerkommandos.
    virtual std::vector<DeviceCandidate> enumerateDevices() = 0;

    // Öffnet einen zuvor aufgezählten, unterstützten Kandidaten exklusiv.
    virtual TransportResult open(const DeviceCandidate& candidate) = 0;
    virtual void close() = 0;
    [[nodiscard]] virtual bool isOpen() const = 0;

    // Bulk-Transfers. Über usbscan.sys wählt der Treiber die Pipe;
    // die Endpunktadresse wird nur protokolliert/angefordert.
    virtual TransportResult bulkRead(std::span<std::uint8_t> buffer,
                                     std::size_t& bytesRead,
                                     std::uint8_t endpointAddress = 0x81) = 0;
    virtual TransportResult bulkWrite(std::span<const std::uint8_t> data,
                                      std::size_t& bytesWritten,
                                      std::uint8_t endpointAddress = 0x01) = 0;

    // Control-Transfer. Für usbscan.sys Vendor/Class-Requests über
    // IOCTL_SEND_USB_REQUEST; Standard-Deskriptoren laufen über eigene IOCTLs.
    virtual TransportResult controlTransfer(const ControlTransferRequest& request,
                                            std::size_t& bytesTransferred) = 0;

    // Nach open() um USB-Deskriptor- und Pipe-Informationen angereicherte Daten.
    [[nodiscard]] virtual DeviceInfo getDeviceInfo() const = 0;

    [[nodiscard]] virtual TransportError getLastError() const = 0;
    virtual void setTimeout(std::uint32_t milliseconds) = 0;
    [[nodiscard]] virtual std::uint32_t getTimeout() const = 0;

    [[nodiscard]] virtual std::string transportName() const = 0;

    // Optionale Protokollierung (Datei/Konsole). Die Bibliothek bleibt
    // dadurch frei von WIA-, TWAIN- und GUI-Abhängigkeiten.
    virtual void setLogger(Logger* logger) = 0;
};

bool isSupportedEpson2480(const DeviceInfo& device);
std::string transportStatusName(TransportStatus status);

// Fabrik für den in Etappe 2 verwendeten Transport über usbscan.sys.
std::unique_ptr<IScannerTransport> createUsbscanTransport();

} // namespace snapscan
