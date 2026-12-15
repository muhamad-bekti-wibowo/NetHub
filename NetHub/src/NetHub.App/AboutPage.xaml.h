#pragma once

#include "AboutPage.g.h"

namespace winrt::NetHubApp::implementation {

struct AboutPage : AboutPageT<AboutPage> {
    AboutPage();
};

}  // namespace winrt::NetHubApp::implementation

namespace winrt::NetHubApp::factory_implementation {
struct AboutPage : AboutPageT<AboutPage, implementation::AboutPage> {};
}
