#include "window/tray_menu_presenter.h"

#include "config/ime_config.h"
#include "defines/globals.h"
#include "ipc/ipc.h"
#include "log/ftb_diag_log.h"
#include "settings/settings_launcher.h"
#include "utils/window_utils.h"
#include "window/small_windows.h"
#include "window/ime_windows.h"
#include "window/tray_menu_placement.h"

#include "msimeui/Controls.h"
#include "msimeui/DeviceResources.h"
#include "msimeui/Layout.h"
#include "msimeui/Scene.h"
#include "msimeui/Window.h"

#include <algorithm>
#include <cmath>
#include <d2d1.h>
#include <dwmapi.h>
#include <string>
#include <vector>

namespace
{
D2D1_COLOR_F ColorFromRgb(UINT rgb, float alpha = 1.0f)
{
    return D2D1::ColorF(((rgb >> 16) & 0xFF) / 255.0f, ((rgb >> 8) & 0xFF) / 255.0f, (rgb & 0xFF) / 255.0f, alpha);
}

// 阴影与候选框默认档一致（candidate_skin_scene.cpp）：light `8px 10px 24px rgba(0,0,0,.18),
// 2px 3px 8px rgba(0,0,0,.10)`，dark α .34/.22；σ = blur ÷ 2。留白同候选框，模糊不被窗口边缘截断。
constexpr float kShadowPadLeft = 32.0f;
constexpr float kShadowPadTop = 20.0f;
constexpr float kShadowPadRight = 32.0f;
constexpr float kShadowPadBottom = 40.0f;

std::vector<msimeui::ShadowPass> MenuShadowPasses(bool light)
{
    return {
        {12.0f, light ? 0.18f : 0.34f, 8.0f, 10.0f},
        {4.0f, light ? 0.10f : 0.22f, 2.0f, 3.0f},
    };
}

// 输入方案二级菜单：宽度含 4 DIP 内边距；与主菜单卡片之间留 kSchemeSubmenuGap 的缝。
constexpr float kSchemeSubmenuWidth = 120.0f;
constexpr float kSchemeSubmenuGap = 4.0f;
// 主菜单项相对卡片四边内缩 4 DIP，见 RebuildScene 里 items 的 padding。
constexpr float kItemInset = 4.0f;

struct SchemeChoice
{
    const char *name;
    const wchar_t *label;
};

constexpr SchemeChoice kSchemeChoices[] = {
    {"quanpin", L"全拼"},
    {"shuangpin", L"双拼"},
};

const char kSvgInputScheme[] =
    R"(<svg viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg">
            <path d="M4 8H17M14 4.5L17.5 8L14 11.5M20 16H7M10 12.5L6.5 16L10 19.5" stroke="currentColor"
              stroke-width="1.6" stroke-linecap="round" stroke-linejoin="round" />
          </svg>)";

const char kSvgCheck[] =
    R"(<svg viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg">
            <path d="M5 12.5L10 17.5L19 7.5" stroke="currentColor" stroke-width="1.8" stroke-linecap="round"
              stroke-linejoin="round" />
          </svg>)";

// 未选中的方案占同样的图标位，让三项文字对齐。
const char kSvgBlank[] = R"(<svg viewBox="0 0 24 24" xmlns="http://www.w3.org/2000/svg"></svg>)";

const char kSvgToolbar[] =
    R"(<svg viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg">
            <rect x="3" y="6" width="18" height="12" rx="3" stroke="currentColor" stroke-width="1.8" />
            <circle cx="7.5" cy="12" r="1.4" fill="currentColor" />
            <path d="M11 12H13M16 12H18" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" />
          </svg>)";

const char kSvgSettings[] =
    R"(<svg viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg">
            <path fill-rule="evenodd" clip-rule="evenodd"
              d="M5.07699 14.3816L3.59497 13.9054C3.24043 13.7915 3 13.4617 3 13.0894V10.9106C3 10.5383 3.24043 10.2085 3.59497 10.0946L5.07699 9.61845C5.52769 9.47366 5.77568 8.99091 5.63089 8.54021C5.60187 8.44991 5.55808 8.36505 5.50127 8.28908L4.86839 7.44272C4.61323 7.10148 4.64746 6.62461 4.94875 6.32332L6.32332 4.94875C6.62461 4.64746 7.10148 4.61323 7.44272 4.86839L8.28908 5.50127C8.6682 5.78476 9.20535 5.70724 9.48884 5.32812C9.54564 5.25216 9.58944 5.1673 9.61845 5.07699L10.0946 3.59497C10.2085 3.24043 10.5383 3 10.9106 3H13.0894C13.4617 3 13.7915 3.24043 13.9054 3.59497L14.3816 5.07699C14.5263 5.52769 15.0091 5.77568 15.4598 5.63089C15.5501 5.60187 15.635 5.55808 15.7109 5.50127L16.5573 4.86839C16.8985 4.61323 17.3754 4.64746 17.6767 4.94875L19.0512 6.32332C19.3525 6.62461 19.3868 7.10148 19.1316 7.44272L18.4987 8.28908C18.2152 8.6682 18.2928 9.20535 18.6719 9.48884C18.7478 9.54564 18.8327 9.58944 18.923 9.61845L20.405 10.0946C20.7596 10.2085 21 10.5383 21 10.9106V13.0894C21 13.4617 20.7596 13.7915 20.405 13.9054L18.923 14.3816C18.4723 14.5263 18.2243 15.0091 18.3691 15.4598C18.3981 15.5501 18.4419 15.635 18.4987 15.7109L19.1316 16.5573C19.3868 16.8985 19.3525 17.3754 19.0512 17.6767L17.6767 19.0512C17.3754 19.3525 16.8985 19.3868 16.5573 19.1316L15.7109 18.4987C15.3318 18.2152 14.7947 18.2928 14.5112 18.6719C14.4544 18.7478 14.4106 18.8327 14.3816 18.923L13.9054 20.405C13.7915 20.7596 13.4617 21 13.0894 21H10.9106C10.5383 21 10.2085 20.7596 10.0946 20.405L9.61845 18.923C9.47366 18.4723 8.99091 18.2243 8.54021 18.3691C8.44991 18.3981 8.36505 18.4419 8.28908 18.4987L7.44272 19.1316C7.10148 19.3868 6.62461 19.3525 6.32332 19.0512L4.94875 17.6767C4.64746 17.3754 4.61323 16.8985 4.86839 16.5573L5.50127 15.7109C5.78476 15.3318 5.70724 14.7947 5.32812 14.5112C5.25216 14.4544 5.1673 14.4106 5.07699 14.3816Z"
              stroke="currentColor" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round" />
            <path fill-rule="evenodd" clip-rule="evenodd"
              d="M14.1213 9.87868C12.9497 8.70711 11.0503 8.70711 9.87868 9.87868C8.70711 11.0503 8.70711 12.9497 9.87868 14.1213C11.0503 15.2929 12.9497 15.2929 14.1213 14.1213C15.2929 12.9497 15.2929 11.0503 14.1213 9.87868Z"
              stroke="currentColor" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round" />
          </svg>)";

} // namespace

struct TrayMenuPresenter::Impl
{
    msimeui::DeviceResources resources;
    std::unique_ptr<msimeui::Window> window;
    std::shared_ptr<msimeui::StackPanel> root;
    std::shared_ptr<msimeui::Card> card;
    std::shared_ptr<msimeui::Container> frame;
    std::shared_ptr<msimeui::StackPanel> items;
    std::shared_ptr<msimeui::MenuFlyoutItem> floatingToggle;
    std::shared_ptr<msimeui::MenuFlyoutItem> schemeItem;
    std::shared_ptr<msimeui::Popup> schemeSubmenu;
    std::vector<std::shared_ptr<msimeui::MenuFlyoutItem>> rows;
    bool schemeSubmenuOpen = false;
    // 子菜单开着时宿主窗口向一侧加宽；记下加宽前的窗口矩形以便还原。
    bool hostExpanded = false;
    bool hostExpandedLeft = false;
    RECT hostRectBeforeSubmenu{};
    bool light = false;
    D2D1_COLOR_F fill = ColorFromRgb(0x2B2B2B);
    D2D1_COLOR_F border = ColorFromRgb(0x3A3A3A);
    D2D1_COLOR_F text = ColorFromRgb(0xE0E0E0);
    D2D1_COLOR_F hover = ColorFromRgb(0x3B3B3B);
};

TrayMenuPresenter::TrayMenuPresenter() = default;

TrayMenuPresenter &TrayMenuPresenter::Instance()
{
    static TrayMenuPresenter instance;
    return instance;
}

bool TrayMenuPresenter::IsBound() const
{
    return bound_;
}

bool TrayMenuPresenter::IsOpenToUser() const
{
    if (!bound_ || !hwnd_ || !openToUser_ || !IsWindowVisible(hwnd_))
    {
        return false;
    }
    DWORD cloaked = 0;
    DwmGetWindowAttribute(hwnd_, DWMWA_CLOAKED, &cloaked, sizeof(cloaked));
    return cloaked == 0;
}

bool TrayMenuPresenter::Bind(HWND hwnd)
{
    hwnd_ = hwnd;
    if (!hwnd)
    {
        bound_ = false;
        impl_.reset();
        return false;
    }
    impl_ = std::make_unique<Impl>();
    impl_->window = std::make_unique<msimeui::Window>(L"metasequoiaime_windows", L"menu", 1, 1);
    impl_->window->AdoptExistingHwnd(hwnd);
    impl_->window->SetStealFocusOnClick(false);
    bound_ = impl_->resources.EnsureForComposition(hwnd);
    ApplyTheme();
    return bound_;
}

void TrayMenuPresenter::RebuildScene()
{
    if (!impl_ || !impl_->window)
    {
        return;
    }
    impl_->items = std::make_shared<msimeui::StackPanel>(2.0f);
    // Items sit 4 DIP inside the card on every side; MenuFlyoutItem's tray hover
    // radius (6) is the card radius (10) minus that inset, keeping corners concentric.
    impl_->items->SetPadding({4.0f, 4.0f, 4.0f, 4.0f});
    impl_->rows.clear();
    // 旧场景连同其中的子菜单一起被换掉，窗口尺寸由随后的 PlaceAndShow 重新给出。
    impl_->schemeSubmenuOpen = false;
    impl_->hostExpanded = false;

    auto addItem = [this](const std::wstring &label, const char *svg, bool toggle) {
        auto item = std::make_shared<msimeui::MenuFlyoutItem>(label, false);
        item->SetLeadingSvg(svg);
        item->SetTrailingToggle(toggle);
        // 悬停到其他行时收起输入方案子菜单，与候选窗右键菜单的「固定排位」一致。
        item->SetOnHover([this](bool hovered) {
            if (hovered)
            {
                CloseSchemeSubmenu();
            }
        });
        impl_->items->AddChild(item);
        impl_->rows.push_back(item);
        return item;
    };

    impl_->floatingToggle = addItem(L"悬浮工具栏", kSvgToolbar, true);
    impl_->floatingToggle->SetOnClick([this]() {
        if (!impl_->floatingToggle)
        {
            return;
        }
        const bool on = impl_->floatingToggle->IsToggleOn();
        if (SetConfiguredFloatingToolbarEnabled(on))
        {
            ApplyConfiguredFloatingToolbarVisibility(L"tray-menu-toggle");
        }
    });

    impl_->schemeItem = std::make_shared<msimeui::MenuFlyoutItem>(L"输入方案", true);
    impl_->schemeItem->SetLeadingSvg(kSvgInputScheme);
    impl_->schemeItem->SetOnHover([this](bool hovered) {
        if (hovered)
        {
            OpenSchemeSubmenu();
        }
    });
    impl_->items->AddChild(impl_->schemeItem);
    impl_->rows.push_back(impl_->schemeItem);

    auto schemeStack = std::make_shared<msimeui::StackPanel>(2.0f);
    const std::string currentScheme = GetConfiguredInputSchemeName();
    for (const SchemeChoice &choice : kSchemeChoices)
    {
        auto item = std::make_shared<msimeui::MenuFlyoutItem>(choice.label, false);
        item->SetLeadingSvg(currentScheme == choice.name ? kSvgCheck : kSvgBlank);
        const std::string scheme = choice.name;
        item->SetOnClick([this, scheme]() {
            Hide();
            if (scheme != GetConfiguredInputSchemeName() && SetConfiguredInputScheme(scheme))
            {
                ApplyConfiguredInputScheme();
            }
        });
        schemeStack->AddChild(item);
        impl_->rows.push_back(item);
    }
    impl_->schemeSubmenu = std::make_shared<msimeui::Popup>(schemeStack);
    impl_->schemeSubmenu->SetMatchAnchorWidth(false);
    impl_->schemeSubmenu->SetWidth(kSchemeSubmenuWidth);
    impl_->schemeSubmenu->SetPadding({kItemInset, kItemInset, kItemInset, kItemInset});
    impl_->schemeSubmenu->SetBackgroundFill(impl_->fill);
    impl_->schemeSubmenu->SetBorderColor(impl_->border);
    impl_->schemeSubmenu->SetCornerRadius(10.0f);
    impl_->schemeSubmenu->SetShadowEnabled(true);
    impl_->schemeSubmenu->SetShadowPasses(MenuShadowPasses(impl_->light));
    impl_->schemeSubmenu->SetConstrainToViewport(true);

    auto launch = [this](auto fn) {
        return [this, fn]() {
            Hide();
            fn();
        };
    };
    addItem(L"设置", kSvgSettings, false)->SetOnClick(launch(OpenSettingsApplication));

    msimeui::Brush brush;
    brush.fill = impl_->fill;
    brush.stroke = impl_->border;
    brush.strokeWidth = 1.0f;
    brush.radiusX = 10.0f;
    brush.radiusY = 10.0f;
    impl_->card = std::make_shared<msimeui::Card>(brush, 0.0f);
    impl_->card->SetShadowPasses(MenuShadowPasses(impl_->light));
    impl_->card->AddChild(impl_->items);
    impl_->frame = std::make_shared<msimeui::Container>();
    impl_->frame->SetPadding({kShadowPadLeft, kShadowPadTop, kShadowPadRight, kShadowPadBottom});
    impl_->frame->SetChild(impl_->card);
    impl_->root = std::make_shared<msimeui::StackPanel>(0.0f);
    impl_->root->AddChild(impl_->frame);
    auto scene = std::make_unique<msimeui::Scene>();
    scene->SetRoot(impl_->root);
    impl_->window->SetScene(std::move(scene));
}

void TrayMenuPresenter::ApplyTheme()
{
    if (!impl_)
    {
        return;
    }
    const bool light = ResolveConfiguredTheme(GetConfiguredThemeMenu()) == "light";
    impl_->light = light;
    if (light)
    {
        impl_->fill = ColorFromRgb(0xFFFFFF);
        impl_->border = D2D1::ColorF(0, 0.10f);
        impl_->text = ColorFromRgb(0x1A1A1A);
        impl_->hover = ColorFromRgb(0xF0F0F0);
    }
    else
    {
        impl_->fill = ColorFromRgb(0x2B2B2B);
        impl_->border = ColorFromRgb(0x3A3A3A);
        impl_->text = ColorFromRgb(0xE0E0E0);
        impl_->hover = ColorFromRgb(0x3B3B3B);
    }
    RebuildScene();
    for (const auto &row : impl_->rows)
    {
        row->SetColors(impl_->text, impl_->hover);
    }
    if (impl_->floatingToggle)
    {
        impl_->floatingToggle->SetToggleOn(GetConfiguredFloatingToolbarEnabled());
    }
}

void TrayMenuPresenter::SyncFloatingToolbarToggle()
{
    if (impl_ && impl_->floatingToggle)
    {
        impl_->floatingToggle->SetToggleOn(GetConfiguredFloatingToolbarEnabled());
        if (openToUser_)
        {
            Present();
        }
    }
}

void TrayMenuPresenter::PlaceAndShow(float widthDip, float heightDip)
{
    const RECT icon = GetTrayMenuAnchorRect();
    const POINT anchor{icon.left + (icon.right - icon.left) / 2, icon.top + (icon.bottom - icon.top) / 2};
    const HalfScreenDipLimits limits = QueryHalfScreenDipLimitsForPoint(anchor);
    const FLOAT scale = limits.scale;
    widthDip = static_cast<float>(ClampWidthDipToHalfScreen(widthDip, limits));
    heightDip = static_cast<float>(ClampHeightDipToHalfScreen(heightDip, limits));
    const int widthPx = (std::max)(1, static_cast<int>(std::ceil(widthDip * scale)));
    const int heightPx = (std::max)(1, static_cast<int>(std::ceil(heightDip * scale)));
    float cardLeftDip = kShadowPadLeft;
    if (impl_->card)
    {
        const msimeui::RectF card = impl_->card->GetBounds();
        if (card.width > 1.0f)
        {
            cardLeftDip = card.x;
        }
    }
    const int cardLeftPx = static_cast<int>(std::lround(cardLeftDip * scale));
    const RECT content{cardLeftPx, static_cast<LONG>(std::lround(kShadowPadTop * scale)),
                       widthPx - static_cast<LONG>(std::lround(kShadowPadRight * scale)),
                       heightPx - static_cast<LONG>(std::lround(kShadowPadBottom * scale))};
    const POINT position = FanyImeUi::TrayMenuPosition(icon, content, limits.monitor);
    ::MENU_CONTENT_WIDTH_DIP = widthDip;
    ::MENU_CONTENT_HEIGHT_DIP = heightDip;
    ::MENU_WINDOW_WIDTH = widthPx;
    ::MENU_WINDOW_HEIGHT = heightPx;
    EnsureSmallWindowsTopmost(L"show-menu");
    const HWND zorder = AreSmallWindowsTopmostApplied() ? HWND_TOPMOST : HWND_TOP;
    SetWindowPos(hwnd_, zorder, position.x, position.y, widthPx, heightPx, SWP_SHOWWINDOW | SWP_NOACTIVATE);
    RaiseTrayMenuAboveSmallWindows(L"show-menu");
    impl_->resources.EnsureForComposition(hwnd_);
    Present();
    openToUser_ = true;
    FTB_DIAG_LOGF(L"menu d2d show pos=({},{}) size={}x{}", position.x, position.y, widthPx, heightPx);
}

void TrayMenuPresenter::ShowFromLangBar()
{
    if (!bound_ || !hwnd_ || !impl_ || !impl_->root)
    {
        return;
    }
    ApplyTheme();
    impl_->root->InvalidateMeasure();
    const msimeui::SizeF measured = impl_->root->MeasureInLayout({320.0f, 640.0f});
    impl_->root->InvalidateArrange();
    impl_->root->ArrangeInLayout({0.0f, 0.0f, measured.width, measured.height});
    PlaceAndShow((std::max)(measured.width, 1.0f), (std::max)(measured.height, 80.0f));
}

void TrayMenuPresenter::OpenSchemeSubmenu()
{
    if (!impl_ || !impl_->window || !impl_->schemeSubmenu || !impl_->schemeItem || impl_->schemeSubmenuOpen)
    {
        return;
    }
    const bool openLeft = ExpandHostForSubmenu();
    // 加宽会改 frame 的内边距，先按新尺寸排一遍版，锚点才是加宽后的位置。
    Present();
    const msimeui::RectF anchor = impl_->schemeItem->GetBounds();
    if (anchor.width < 1.0f || anchor.height < 1.0f)
    {
        RestoreHostAfterSubmenu();
        return;
    }
    // Popup 放在锚点下方再加 offset：纵向上移一行加内边距，让第一项与「输入方案」对齐；
    // 横向越过卡片边缘再留一道缝。
    const float offsetX = openLeft ? -(kItemInset + kSchemeSubmenuGap + kSchemeSubmenuWidth)
                                   : anchor.width + kItemInset + kSchemeSubmenuGap;
    impl_->schemeSubmenu->SetAnchorRect(anchor);
    impl_->schemeSubmenu->SetOffset(offsetX, -anchor.height - kItemInset);
    if (msimeui::Scene *scene = impl_->window->GetScene())
    {
        scene->AddPopup(impl_->schemeSubmenu, [this]() {
            // 点击空白处由 Scene 收起子菜单。这里只记状态，不在鼠标分发中途改窗口尺寸；
            // 加宽的部分在下次悬停其他行或菜单重新弹出时还原。
            if (impl_)
            {
                impl_->schemeSubmenuOpen = false;
            }
        });
        impl_->schemeSubmenuOpen = true;
    }
    Present();
}

void TrayMenuPresenter::CloseSchemeSubmenu()
{
    if (!impl_ || !impl_->window)
    {
        return;
    }
    if (impl_->schemeSubmenuOpen && impl_->schemeSubmenu)
    {
        // 子菜单离开场景，Window 缓存的悬停目标要一并清掉；焦点不动，主菜单仍开着。
        impl_->window->DispatchImportedMessage(WM_MOUSELEAVE, 0, 0);
        if (msimeui::Scene *scene = impl_->window->GetScene())
        {
            scene->RemovePopup(impl_->schemeSubmenu.get(), false);
        }
        impl_->schemeSubmenuOpen = false;
    }
    RestoreHostAfterSubmenu();
}

bool TrayMenuPresenter::ExpandHostForSubmenu()
{
    RECT rc{};
    GetWindowRect(hwnd_, &rc);
    MONITORINFO mi{sizeof(mi)};
    GetMonitorInfoW(MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST), &mi);
    const float scale = impl_->window->GetDpi() / 96.0f;
    const int extraPx = static_cast<int>(std::ceil((kSchemeSubmenuWidth + kSchemeSubmenuGap) * scale));
    // 托盘通常在屏幕右下角，右侧放不下就向左展开；两边都放不下时取较宽的一侧。
    const LONG roomRight = mi.rcWork.right - rc.right;
    const LONG roomLeft = rc.left - mi.rcWork.left;
    if (impl_->hostExpanded)
    {
        return impl_->hostExpandedLeft;
    }
    const bool openLeft = roomRight < extraPx && roomLeft > roomRight;
    impl_->hostRectBeforeSubmenu = rc;
    impl_->hostExpanded = true;
    impl_->hostExpandedLeft = openLeft;
    // 用换算回来的 DIP 当内边距，卡片在屏幕上的位置不随像素取整漂移。
    const float extraDip = static_cast<float>(extraPx) / scale;
    if (impl_->frame)
    {
        impl_->frame->SetPadding({kShadowPadLeft + (openLeft ? extraDip : 0.0f), kShadowPadTop,
                                  kShadowPadRight + (openLeft ? 0.0f : extraDip), kShadowPadBottom});
    }
    SetWindowPos(hwnd_, nullptr, openLeft ? rc.left - extraPx : rc.left, rc.top, rc.right - rc.left + extraPx,
                 rc.bottom - rc.top, SWP_NOZORDER | SWP_NOACTIVATE);
    return openLeft;
}

void TrayMenuPresenter::RestoreHostAfterSubmenu()
{
    if (!impl_ || !impl_->hostExpanded)
    {
        return;
    }
    impl_->hostExpanded = false;
    if (impl_->frame)
    {
        impl_->frame->SetPadding({kShadowPadLeft, kShadowPadTop, kShadowPadRight, kShadowPadBottom});
    }
    const RECT &rc = impl_->hostRectBeforeSubmenu;
    SetWindowPos(hwnd_, nullptr, rc.left, rc.top, rc.right - rc.left, rc.bottom - rc.top,
                 SWP_NOZORDER | SWP_NOACTIVATE);
    Present();
}

void TrayMenuPresenter::Hide()
{
    openToUser_ = false;
    if (!hwnd_)
    {
        return;
    }
    ShowWindow(hwnd_, SW_HIDE);
}

void TrayMenuPresenter::Present()
{
    if (!bound_ || !hwnd_ || !impl_ || !impl_->window)
    {
        return;
    }
    RECT rc{};
    GetClientRect(hwnd_, &rc);
    const UINT width = static_cast<UINT>((std::max)(1L, rc.right));
    const UINT height = static_cast<UINT>((std::max)(1L, rc.bottom));
    if (!impl_->resources.EnsureForComposition(hwnd_))
    {
        return;
    }
    impl_->resources.Resize(width, height);
    ID2D1RenderTarget *target = impl_->resources.GetRenderTarget();
    if (!target)
    {
        return;
    }
    target->BeginDraw();
    target->Clear(D2D1::ColorF(0, 0.0f));
    if (msimeui::Scene *scene = impl_->window->GetScene())
    {
        const float dpi = impl_->window->GetDpi();
        scene->EnsureLayout({msimeui::PixelsToDips(static_cast<float>(width), dpi),
                             msimeui::PixelsToDips(static_cast<float>(height), dpi)});
        scene->Render(impl_->resources);
    }
    const HRESULT hr = target->EndDraw();
    if (hr == D2DERR_RECREATE_TARGET)
    {
        impl_->resources.DiscardTarget();
        return;
    }
    impl_->resources.Present();
}

bool TrayMenuPresenter::HandleMessage(UINT message, WPARAM wParam, LPARAM lParam)
{
    if (!bound_ || !impl_ || !impl_->window)
    {
        return false;
    }
    switch (message)
    {
    case WM_ERASEBKGND:
        return true;
    case WM_PAINT: {
        PAINTSTRUCT ps{};
        BeginPaint(hwnd_, &ps);
        Present();
        EndPaint(hwnd_, &ps);
        return true;
    }
    case WM_SIZE:
        if (openToUser_)
        {
            impl_->resources.Resize(static_cast<UINT>(LOWORD(lParam)), static_cast<UINT>(HIWORD(lParam)));
            Present();
        }
        return true;
    case WM_MOUSEMOVE:
    case WM_LBUTTONDOWN:
    case WM_LBUTTONUP:
    case WM_MOUSELEAVE:
        impl_->window->DispatchImportedMessage(message, wParam, lParam);
        Present();
        return true;
    default:
        return false;
    }
}

TrayMenuPresenter::~TrayMenuPresenter() = default;
