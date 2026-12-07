#include "settings/native/native_settings_pages.h"
#include "tests/includes/settings_window_harness.h"
#include "tests/includes/test_framework.h"

#include <memory>
#include <string>
#include <vector>

namespace
{
using native_settings::HostServices;
using native_settings::PageContext;
using native_settings::SettingsModel;
using native_settings::VisualPtr;

class NullHost : public HostServices
{
  public:
    explicit NullHost(msimeui::Window &window) : window_(window)
    {
    }
    HWND Hwnd() const override
    {
        return nullptr;
    }
    msimeui::Window *Window() const override
    {
        return &window_;
    }
    void ShowToast(const std::wstring &, bool) override
    {
    }
    void Confirm(const std::wstring &, std::function<void(bool)>, const std::wstring &, const std::wstring &,
                 const std::wstring &) override
    {
    }
    void ShowModal(VisualPtr, std::function<void()>) override
    {
    }
    void CloseModal() override
    {
    }
    void NavigateTo(const std::string &) override
    {
    }
    void ScrollIntoView(const msimeui::Visual &) override
    {
    }

  private:
    msimeui::Window &window_;
};
} // namespace

// 页面构建只创建控件，打开设置页本身不向宿主发送消息。
TEST_CASE(BuildingEverySettingsPageSendsNoMessage)
{
    SettingsWindowHarness window(96.0f, {800.0f, 1200.0f});
    NullHost host(window.Window());
    std::vector<std::string> sent;
    SettingsModel model([&sent](const std::string &message) { sent.push_back(message); });
    PageContext context(model, host);

    const auto &pages = native_settings::Pages();
    REQUIRE_EQ(pages.size(), static_cast<std::size_t>(3));
    REQUIRE_EQ(std::string(pages[0].id), std::string("input"));
    REQUIRE_EQ(std::string(pages[1].id), std::string("translation-settings"));
    REQUIRE_EQ(std::string(pages[2].id), std::string("appearance"));

    std::vector<std::string> offenders;
    for (const native_settings::PageInfo &page : pages)
    {
        REQUIRE(page.build != nullptr);
        sent.clear();
        const VisualPtr visual = page.build(context);
        REQUIRE(visual != nullptr);
        if (!sent.empty())
            offenders.push_back(std::string(page.id) + " posted " + sent.front());
    }
    if (!offenders.empty())
    {
        std::string joined;
        for (const std::string &offender : offenders)
            joined += (joined.empty() ? "" : "; ") + offender;
        throw std::runtime_error(joined);
    }
}
