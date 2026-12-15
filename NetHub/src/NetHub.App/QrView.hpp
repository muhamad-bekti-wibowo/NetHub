#pragma once

#include "nethub/hotspot/QrBuilder.hpp"

#include <winrt/Microsoft.UI.Xaml.Controls.h>
#include <winrt/Microsoft.UI.Xaml.Media.h>
#include <winrt/Microsoft.UI.Xaml.Shapes.h>
#include <winrt/Windows.UI.h>

#include <string_view>

namespace nethub::app {

// Draws a QR code on a white Canvas; an empty payload hides it.
inline void DrawQr(winrt::Microsoft::UI::Xaml::Controls::Canvas const& canvas,
                   std::string_view payload) {
    using namespace winrt::Microsoft::UI::Xaml;
    canvas.Children().Clear();
    const auto qr = payload.empty() ? nethub::hotspot::QrMatrix{}
                                    : nethub::hotspot::QrBuilder::EncodeMatrix(payload);
    if (qr.size <= 0) {
        canvas.Visibility(Visibility::Collapsed);
        return;
    }
    constexpr double kModule = 5.0;
    constexpr int kBorder = 2;
    canvas.Width((qr.size + 2 * kBorder) * kModule);
    canvas.Height((qr.size + 2 * kBorder) * kModule);
    Media::SolidColorBrush black(winrt::Windows::UI::Color{255, 0, 0, 0});
    for (int y = 0; y < qr.size; ++y) {
        for (int x = 0; x < qr.size; ++x) {
            if (!qr.modules[static_cast<size_t>(y * qr.size + x)]) continue;
            Shapes::Rectangle cell;
            cell.Width(kModule);
            cell.Height(kModule);
            cell.Fill(black);
            Controls::Canvas::SetLeft(cell, (x + kBorder) * kModule);
            Controls::Canvas::SetTop(cell, (y + kBorder) * kModule);
            canvas.Children().Append(cell);
        }
    }
    canvas.Visibility(Visibility::Visible);
}

}  // namespace nethub::app
