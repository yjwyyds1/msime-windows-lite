#include "settings/native/native_settings_pages.h"

#include "utils/common_utils.h"

#include <algorithm>
#include <cmath>

namespace native_settings
{
namespace
{
// The snapshot value as the string a dropdown option carries.
std::string ValueAsString(const Json *value)
{
    if (!value)
        return {};
    if (value->is_string())
        return value->get<std::string>();
    if (value->is_boolean())
        return value->get<bool>() ? "true" : "false";
    if (value->is_number_integer())
        return std::to_string(value->get<int64_t>());
    if (value->is_number())
    {
        const double number = value->get<double>();
        if (std::floor(number) == number)
            return std::to_string(static_cast<int64_t>(number));
        std::string text = std::to_string(number);
        text.erase(text.find_last_not_of('0') + 1);
        if (!text.empty() && text.back() == '.')
            text.pop_back();
        return text;
    }
    return {};
}

Json ParseValue(const std::string &value, ValueKind kind)
{
    switch (kind)
    {
    case ValueKind::Integer:
        try
        {
            return Json(std::stoll(value));
        }
        catch (...)
        {
            return Json(0);
        }
    case ValueKind::Number:
        try
        {
            return Json(std::stod(value));
        }
        catch (...)
        {
            return Json(0.0);
        }
    case ValueKind::String:
    default:
        return Json(value);
    }
}
} // namespace

PageContext::PageContext(SettingsModel &model, HostServices &host) : model(model), host(host)
{
}

void PageContext::OnConfig(std::function<void()> sync)
{
    if (model.HasConfig())
        sync();
    model.AddConfigListener(std::move(sync));
}

void PageContext::OnMessage(const std::string &type, std::function<void(const Json &)> listener)
{
    model.AddMessageListener(type, std::move(listener));
}

std::shared_ptr<ToggleSwitch> BindToggle(PageContext &context, std::string path,
                                         std::function<void(bool on)> afterChange)
{
    auto toggle = std::make_shared<ToggleSwitch>(context.model.GetBool(path));
    SettingsModel *model = &context.model;
    toggle->SetOnChanged([model, path, afterChange](bool on) {
        model->Update(path, on);
        if (afterChange)
            afterChange(on);
    });
    std::weak_ptr<ToggleSwitch> weak = toggle;
    context.OnConfig([weak, model, path]() {
        if (auto control = weak.lock())
            control->SetChecked(model->GetBool(path));
    });
    return toggle;
}

std::shared_ptr<Dropdown> BindDropdown(PageContext &context, std::string path, std::vector<DropdownOption> options,
                                       Dropdown::Options settings, ValueKind kind,
                                       std::function<void(const std::string &value)> afterChange)
{
    auto dropdown = std::make_shared<Dropdown>(std::move(options), settings);
    SettingsModel *model = &context.model;
    dropdown->SetOnChanged([model, path, kind, afterChange](size_t, const DropdownOption &option) {
        model->Update(path, ParseValue(option.value, kind));
        if (afterChange)
            afterChange(option.value);
    });
    std::weak_ptr<Dropdown> weak = dropdown;
    context.OnConfig([weak, model, path]() {
        if (auto control = weak.lock())
            control->SetValue(ValueAsString(model->Find(path)));
    });
    return dropdown;
}

std::shared_ptr<CheckOption> BindCheck(PageContext &context, std::wstring label, std::string path,
                                       std::function<void(bool checked)> afterChange)
{
    auto check = std::make_shared<CheckOption>(std::move(label), context.model.GetBool(path));
    SettingsModel *model = &context.model;
    check->SetOnChanged([model, path, afterChange](bool checked) {
        model->Update(path, checked);
        if (afterChange)
            afterChange(checked);
    });
    std::weak_ptr<CheckOption> weak = check;
    context.OnConfig([weak, model, path]() {
        if (auto control = weak.lock())
            control->SetChecked(model->GetBool(path));
    });
    return check;
}

std::vector<std::shared_ptr<CheckOption>> AtLeastOneChecks(
    PageContext &context, const std::vector<std::pair<std::wstring, std::string>> &items)
{
    auto checks = std::make_shared<std::vector<std::shared_ptr<CheckOption>>>();
    SettingsModel *model = &context.model;
    for (size_t i = 0; i < items.size(); ++i)
    {
        auto check = std::make_shared<CheckOption>(items[i].first, model->GetBool(items[i].second));
        const std::string path = items[i].second;
        // The group outlives none of its checks: the page and its controls live as long as
        // the window, so the checks simply share it.
        std::vector<std::shared_ptr<CheckOption>> *all = checks.get();
        CheckOption *self = check.get();
        check->SetOnChanged([checks, all, self, model, path](bool checked) {
            const bool anyChecked =
                std::any_of(all->begin(), all->end(), [](const auto &item) { return item->IsChecked(); });
            if (!anyChecked)
            {
                self->SetChecked(true);
                return;
            }
            model->Update(path, checked);
        });
        std::weak_ptr<CheckOption> weak = check;
        context.OnConfig([weak, model, path]() {
            if (auto control = weak.lock())
                control->SetChecked(model->GetBool(path));
        });
        checks->push_back(check);
    }
    return *checks;
}

std::shared_ptr<TextField> BindText(PageContext &context, std::string path, TextField::Options options)
{
    auto field = std::make_shared<TextField>(std::move(options));
    SettingsModel *model = &context.model;
    field->SetOnCommit([model, path](const std::wstring &text) { model->Update(path, Narrow(text)); });
    std::weak_ptr<TextField> weak = field;
    context.OnConfig([weak, model, path]() {
        if (auto control = weak.lock())
            control->SetText(Widen(model->GetString(path)));
    });
    return field;
}

std::shared_ptr<NumberStepper> BindStepper(PageContext &context, std::string path, int minimum, int maximum, int step)
{
    auto stepper = std::make_shared<NumberStepper>(minimum, maximum, step);
    SettingsModel *model = &context.model;
    stepper->SetOnChanged([model, path](int value) { model->Update(path, value); });
    std::weak_ptr<NumberStepper> weak = stepper;
    context.OnConfig([weak, model, path, minimum]() {
        if (auto control = weak.lock())
            control->SetValue(static_cast<int>(model->GetInt(path, minimum)));
    });
    return stepper;
}

std::vector<DropdownOption> Options(std::initializer_list<std::pair<const char *, const wchar_t *>> items)
{
    std::vector<DropdownOption> options;
    options.reserve(items.size());
    for (const auto &[value, label] : items)
        options.push_back({label, value, false, {}});
    return options;
}

std::vector<DropdownOption> NumberOptions(int first, int last, const wchar_t *suffix)
{
    std::vector<DropdownOption> options;
    for (int value = first; value <= last; ++value)
        options.push_back({std::to_wstring(value) + suffix, std::to_string(value), false, {}});
    return options;
}

std::wstring Widen(const std::string &text)
{
    return string_to_wstring(text);
}

std::string Narrow(const std::wstring &text)
{
    return wstring_to_string(text);
}

namespace
{
VisualPtr BuildCompactInputPage(PageContext &context)
{
    PageBuilder page(L"输入");
    page.AddSection(MakeRows({
        MakeRow(L"拼音方案", L"选择全拼或双拼。",
                BindDropdown(context, "input.schema", Options({{"quanpin", L"全拼"}, {"shuangpin", L"双拼"}}))),
        MakeRow(
            L"默认输入状态", L"切换到水杉时使用的语言。",
            BindDropdown(context, "input.default_ime_mode", Options({{"chinese", L"中文"}, {"english", L"英文直输"}}))),
        MakeRow(L"Shift 切换英文补全", L"轻按 Shift，在拼音输入和英文补全之间切换。",
                BindToggle(context, "keybindings.switch_language_shift")),
    }));
    page.AddSection(MakeRow(L"英文输入快捷键",
                            L"水杉内用 Ctrl + 空格或 Ctrl + Shift + E 切换补全，Ctrl + Alt + 空格切换直输。", nullptr));
    return page.Build();
}

VisualPtr BuildCompactTranslationPage(PageContext &context)
{
    PageBuilder page(L"中英互译");
    page.AddSection(MakeRows({
        MakeRow(L"显示候选译文", L"拼音候选旁显示英文，英文补全候选旁显示中文。",
                BindToggle(context, "general.candidate_translations")),
        MakeRow(L"在线翻译模型", L"本地查不到时补译。偏重速度可选 2B。",
                BindDropdown(context, "bilibili_translate.model",
                             Options({{"Index-Translate-2B", L"2B（快速）"},
                                      {"Index-Translate-9B", L"9B"},
                                      {"Index-Translate-35B-A3B", L"35B（预览）"}}))),
        MakeRow(L"译文只显示一条", L"关闭时显示多个常用译法。按 Ctrl + Enter 可按序号选译文。",
                BindToggle(context, "general.candidate_translation_single_sense")),
    }));
    page.AddSection(MakeRow(L"输入译文", L"Ctrl + Enter 输出高亮候选的译文，Ctrl + 数字输出对应序号的译文。", nullptr));
    return page.Build();
}

VisualPtr BuildCompactAppearancePage(PageContext &context)
{
    PageBuilder page(L"外观");
    page.AddSection(MakeRows({
        MakeRow(L"主题", L"应用于设置窗口和候选框。",
                BindDropdown(context, "appearance.theme_mode",
                             Options({{"light", L"浅色"}, {"dark", L"深色"}, {"system", L"跟随系统"}}))),
        MakeRow(L"候选排列", L"竖排更容易对照词语和译文。",
                BindDropdown(context, "appearance.candidate_window_layout",
                             Options({{"vertical", L"竖排"}, {"horizontal", L"横排"}}))),
        MakeRow(L"候选字号", L"",
                BindDropdown(context, "appearance.font_size", NumberOptions(12, 32), {}, ValueKind::Integer)),
        MakeRow(L"每页候选数", L"",
                BindDropdown(context, "appearance.page_size", NumberOptions(3, 9), {}, ValueKind::Integer)),
    }));
    return page.Build();
}
} // namespace

const std::vector<PageInfo> &Pages()
{
    static const std::vector<PageInfo> pages = {
        {"input", L"输入", &BuildCompactInputPage},
        {"translation-settings", L"翻译", &BuildCompactTranslationPage},
        {"appearance", L"外观", &BuildCompactAppearancePage},
    };
    return pages;
}
} // namespace native_settings
