#include "nethub/hotspot/QrBuilder.hpp"

#include <qrcodegen.hpp>
#include <sstream>

namespace nethub::hotspot {

namespace {

std::string EscapeWifiField(std::string_view input) {
    std::string out;
    out.reserve(input.size());
    for (char c : input) {
        if (c == '\\' || c == ';' || c == ',' || c == ':' || c == '"') {
            out.push_back('\\');
        }
        out.push_back(c);
    }
    return out;
}

}  // namespace

std::string QrBuilder::FormatWifiPayload(std::string_view ssid,
                                         std::string_view password,
                                         std::string_view auth_type) {
    std::string out = "WIFI:T:";
    out.append(auth_type);
    out.append(";S:");
    out.append(EscapeWifiField(ssid));
    out.append(";P:");
    out.append(EscapeWifiField(password));
    out.append(";;");
    return out;
}

std::string QrBuilder::FormatFtpPayload(std::string_view ip, uint16_t port) {
    return "ftp://" + std::string(ip) + ":" + std::to_string(port);
}

QrMatrix QrBuilder::EncodeMatrix(std::string_view payload) {
    const std::string text(payload);
    const qrcodegen::QrCode qr =
        qrcodegen::QrCode::encodeText(text.c_str(), qrcodegen::QrCode::Ecc::MEDIUM);
    QrMatrix mat;
    mat.size = qr.getSize();
    mat.modules.resize(static_cast<size_t>(mat.size) * static_cast<size_t>(mat.size), 0);
    for (int y = 0; y < mat.size; ++y) {
        for (int x = 0; x < mat.size; ++x) {
            mat.modules[static_cast<size_t>(y) * static_cast<size_t>(mat.size) +
                        static_cast<size_t>(x)] = qr.getModule(x, y) ? 1 : 0;
        }
    }
    return mat;
}

std::string QrBuilder::ToSvg(const QrMatrix& matrix, int border) {
    if (matrix.size <= 0) {
        return {};
    }
    const int dim = matrix.size + border * 2;
    std::ostringstream oss;
    oss << "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 " << dim << ' ' << dim
        << "\" shape-rendering=\"crispEdges\">\n"
        << "<rect width=\"100%\" height=\"100%\" fill=\"#ffffff\"/>\n"
        << "<path d=\"";
    for (int y = 0; y < matrix.size; ++y) {
        for (int x = 0; x < matrix.size; ++x) {
            if (matrix.modules[static_cast<size_t>(y) * static_cast<size_t>(matrix.size) +
                               static_cast<size_t>(x)]) {
                oss << 'M' << (x + border) << ',' << (y + border) << "h1v1h-1z";
            }
        }
    }
    oss << "\" fill=\"#000000\"/>\n</svg>\n";
    return oss.str();
}

}  // namespace nethub::hotspot
