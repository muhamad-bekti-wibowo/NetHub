#include "pch.h"
#include "AboutPage.xaml.h"
#if __has_include("AboutPage.g.cpp")
#include "AboutPage.g.cpp"
#endif

#include "nethub/core/AppInfo.hpp"

using namespace winrt;

namespace winrt::NetHubApp::implementation {

AboutPage::AboutPage() {
    InitializeComponent();
    AppNameText().Text(to_hstring(nethub::core::AppInfo::kName));
    VersionText().Text(to_hstring("Versi " + std::string(nethub::core::AppInfo::kVersion)));
    DescriptionText().Text(to_hstring(nethub::core::AppInfo::kDescription));
    CreditText().Text(to_hstring(
        "Pembuat: " + std::string(nethub::core::AppInfo::kAuthor) + " (" +
        std::string(nethub::core::AppInfo::kCredit) + ")"));
}

}  // namespace winrt::NetHubApp::implementation
