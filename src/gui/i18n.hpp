#pragma once

#include <SDL2/SDL.h>

#include <cstdlib>
#include <string>
#include <string_view>

namespace o2n::gui::i18n {

enum class Message {
    CheckoutTrustBody,
    MissingCountSuffix,
    Games,
    Setup,
    Console,
    Activity,
    Settings,
    NoCheckoutChosen,
    Commit,
    UseThisDownload,
    UseIt,
    SwitchTheCheckout,
    StopAndSwitch,
    WouldStop,
    CloseOunce2nx,
    StopAndClose,
    ShaderPacks,
    Threads,
    Memory,
    Auto,
    WholeGib,
    On,
    Off,
    BestOfTwo,
    FullPack,
    FixPack,
    Rebuilds,
    OneTo,
    Save,
    SaveTheActivity,
    SavedTo,
    CouldNotWrite,
    Clear,
    NothingYet,
    Refresh,
    Checkout,
    TheFolderOfAnOunce2nxClone,
    TheOunce2nxFolder,
    ThisComputer,
    Starting,
    WaitsForTheTitleBuild,
    Stopped,
    Built,
    BuildOunce2nx,
    Stop,
    SettingUpThisAppSVersion,
    ThisAppSVersionCommit,
    ChooseTheFolderOfAnOunce2nxCheckoutAGitClone,
    Runtime,
    WhereTitlesAndShaderPacksGo,
    BuildIt,
    ChooseKeyset,
    YourConsoleSKeysetProdKeys,
    WhereShaderPacksAreBuilt,
    SetItUp,
    OpenConsole,
    EnterItUnderConsole,
    SettingUp,
    MakingTheExtractorSPythonAndFetchingItsPackages,
    TheCheckCouldNotRun,
    Confirm,
    Checking,
    OneMissing,
    EverythingNeededIsHere,
    ChooseACheckoutFirst,
    Ready,
    Missing,
    Low,
    NotInstalled,
    Connection,
    CopyOver,
    Address,
    Port,
    User,
    None,
    Password,
    TheSdCardOrAFolderThatStandsInForIt,
    TheSdCard,
    CardFolder,
    TestTheConnection,
    Logs,
    RuntimeLogsAndCrashReportsWithAddressesAndSerials,
    FetchLogs,
    ShowInFolder,
    SettingsApp,
    StartsFromTheHomebrewMenu,
    CopyTheSettingsApp,
    OpenSetup,
};

enum class Language { English, SimplifiedChinese };

inline Language languageForLocale(std::string_view locale)
{
    std::string tag;
    for (char c : locale) {
        if (c == '.' || c == '@') break;
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        tag += c == '_' ? '-' : c;
    }
    if (tag == "zh" || tag == "zh-cn" || tag == "zh-sg" || tag == "zh-hans" ||
        tag.rfind("zh-hans-", 0) == 0) {
        return Language::SimplifiedChinese;
    }
    return Language::English;
}

inline Language selectedLanguage = Language::English;

inline void initialize()
{
    selectedLanguage = Language::English;
    if (const char* value = std::getenv("O2N_GUI_LANGUAGE"); value && *value) {
        selectedLanguage = languageForLocale(value);
        return;
    }
    for (const char* name : {"LC_ALL", "LC_MESSAGES", "LANG"}) {
        if (const char* value = std::getenv(name); value && *value &&
            std::string_view(value) != "C" && std::string_view(value) != "POSIX" &&
            std::string_view(value) != "C.UTF-8") {
            selectedLanguage = languageForLocale(value);
            return;
        }
    }
#if SDL_VERSION_ATLEAST(2, 0, 14)
    SDL_Locale* locales = SDL_GetPreferredLocales();
    if (locales && locales[0].language) {
        std::string tag(locales[0].language);
        if (locales[0].country && *locales[0].country) {
            tag += '-';
            tag += locales[0].country;
        }
        selectedLanguage = languageForLocale(tag);
    }
    SDL_free(locales);
#endif
}

inline const char* tr(Message id, Language language)
{
    const bool chinese = language == Language::SimplifiedChinese;
    switch (id) {
    case Message::CheckoutTrustBody: return chinese ? "此下载源的脚本会在本机运行，并使用密钥文件路径及主机登录信息。仅在信任其来源时继续。" : "Its scripts run on this computer, with your keyset's path and your console's login. Use it only if you trust where it came from.";
    case Message::MissingCountSuffix: return chinese ? " 项缺失" : " missing";
    case Message::Games: return chinese ? "游戏" : "Games";
    case Message::Setup: return chinese ? "配置" : "Setup";
    case Message::Console: return chinese ? "主机" : "Console";
    case Message::Activity: return chinese ? "活动" : "Activity";
    case Message::Settings: return chinese ? "设置" : "Settings";
    case Message::NoCheckoutChosen: return chinese ? "尚未选择源码目录" : "No checkout chosen";
    case Message::Commit: return chinese ? "提交 " : "Commit ";
    case Message::UseThisDownload: return chinese ? "使用此下载源？" : "Use this download?";
    case Message::UseIt: return chinese ? "使用" : "Use it";
    case Message::SwitchTheCheckout: return chinese ? "切换源码目录？" : "Switch the checkout?";
    case Message::StopAndSwitch: return chinese ? "停止并切换" : "Stop and switch";
    case Message::WouldStop: return chinese ? "将停止。" : " would stop.";
    case Message::CloseOunce2nx: return chinese ? "关闭 Ounce2NX？" : "Close Ounce2NX?";
    case Message::StopAndClose: return chinese ? "停止并关闭" : "Stop and close";
    case Message::ShaderPacks: return chinese ? "着色器包" : "Shader packs";
    case Message::Threads: return chinese ? "线程数" : "Threads";
    case Message::Memory: return chinese ? "内存" : "Memory";
    case Message::Auto: return chinese ? "自动" : "Auto";
    case Message::WholeGib: return chinese ? "整数 GiB" : "Whole GiB";
    case Message::On: return chinese ? "开" : "On";
    case Message::Off: return chinese ? "关" : "Off";
    case Message::BestOfTwo: return chinese ? "择优使用" : "Best of two";
    case Message::FullPack: return chinese ? "完整包" : "Full pack";
    case Message::FixPack: return chinese ? "修复包" : "Fix pack";
    case Message::Rebuilds: return chinese ? "重新构建" : "Rebuilds";
    case Message::OneTo: return chinese ? "1 至 " : "1 to ";
    case Message::Save: return chinese ? "保存…" : "Save…";
    case Message::SaveTheActivity: return chinese ? "保存活动日志" : "Save the activity";
    case Message::SavedTo: return chinese ? "已保存到 " : "Saved to ";
    case Message::CouldNotWrite: return chinese ? "无法写入 " : "Could not write ";
    case Message::Clear: return chinese ? "清空" : "Clear";
    case Message::NothingYet: return chinese ? "暂无活动。" : "Nothing yet.";
    case Message::Refresh: return chinese ? "刷新" : "Refresh";
    case Message::Checkout: return chinese ? "源码目录" : "Checkout";
    case Message::TheFolderOfAnOunce2nxClone: return chinese ? "Ounce2NX 源码仓库的本地目录" : "The folder of an Ounce2NX clone";
    case Message::TheOunce2nxFolder: return chinese ? "Ounce2NX 目录" : "The Ounce2NX folder";
    case Message::ThisComputer: return chinese ? "本机" : "This computer";
    case Message::Starting: return chinese ? "正在启动…" : "Starting…";
    case Message::WaitsForTheTitleBuild: return chinese ? "等待游戏构建完成。" : "Waits for the title build.";
    case Message::Stopped: return chinese ? "已停止。" : "Stopped.";
    case Message::Built: return chinese ? "已构建。" : "Built.";
    case Message::BuildOunce2nx: return chinese ? "构建 Ounce2NX" : "Build Ounce2NX";
    case Message::Stop: return chinese ? "停止" : "Stop";
    case Message::SettingUpThisAppSVersion: return chinese ? "正在配置应用所用的版本…" : "Setting up this app's version…";
    case Message::ThisAppSVersionCommit: return chinese ? "应用版本对应提交：" : "This app's version: commit ";
    case Message::ChooseTheFolderOfAnOunce2nxCheckoutAGitClone: return chinese ? "请选择 Ounce2NX 源码仓库（git clone）的目录。" : "Choose the folder of an Ounce2NX checkout (a git clone).";
    case Message::Runtime: return chinese ? "运行时 " : "Runtime ";
    case Message::WhereTitlesAndShaderPacksGo: return chinese ? "游戏和着色器包的输出目录" : "Where titles and shader packs go";
    case Message::BuildIt: return chinese ? "构建" : "Build it";
    case Message::ChooseKeyset: return chinese ? "选择密钥文件…" : "Choose keyset…";
    case Message::YourConsoleSKeysetProdKeys: return chinese ? "主机的密钥文件（prod.keys）" : "Your console's keyset (prod.keys)";
    case Message::WhereShaderPacksAreBuilt: return chinese ? "着色器包的构建目录" : "Where shader packs are built";
    case Message::SetItUp: return chinese ? "配置" : "Set it up";
    case Message::OpenConsole: return chinese ? "打开主机页面" : "Open Console";
    case Message::EnterItUnderConsole: return chinese ? "请在主机页面填写。" : "Enter it under Console.";
    case Message::SettingUp: return chinese ? "正在配置" : "Setting up";
    case Message::MakingTheExtractorSPythonAndFetchingItsPackages: return chinese ? "正在为提取工具设置 Python 并下载依赖。" : "Making the extractor's Python and fetching its packages.";
    case Message::TheCheckCouldNotRun: return chinese ? "无法运行检查" : "The check could not run";
    case Message::Confirm: return chinese ? "确认…" : "Confirm…";
    case Message::Checking: return chinese ? "正在检查…" : "Checking…";
    case Message::OneMissing: return chinese ? "缺少 1 项" : "1 missing";
    case Message::EverythingNeededIsHere: return chinese ? "所需项目均已就绪" : "Everything needed is here";
    case Message::ChooseACheckoutFirst: return chinese ? "请先选择源码目录。" : "Choose a checkout first.";
    case Message::Ready: return chinese ? "就绪" : "Ready";
    case Message::Missing: return chinese ? "缺失" : "Missing";
    case Message::Low: return chinese ? "不足" : "Low";
    case Message::NotInstalled: return chinese ? "未安装" : "Not installed";
    case Message::Connection: return chinese ? "连接" : "Connection";
    case Message::CopyOver: return chinese ? "复制到主机" : "Copy over";
    case Message::Address: return chinese ? "地址" : "Address";
    case Message::Port: return chinese ? "端口" : "Port";
    case Message::User: return chinese ? "用户名" : "User";
    case Message::None: return chinese ? "无" : "None";
    case Message::Password: return chinese ? "密码" : "Password";
    case Message::TheSdCardOrAFolderThatStandsInForIt: return chinese ? "选择 SD 卡或用来代替它的目录" : "The SD card, or a folder that stands in for it";
    case Message::TheSdCard: return chinese ? "SD 卡" : "The SD card";
    case Message::CardFolder: return chinese ? "SD 卡目录" : "Card folder";
    case Message::TestTheConnection: return chinese ? "测试连接" : "Test the connection";
    case Message::Logs: return chinese ? "日志" : "Logs";
    case Message::RuntimeLogsAndCrashReportsWithAddressesAndSerials: return chinese ? "运行日志和崩溃报告（含地址和序列号）。" : "Runtime logs and crash reports (with addresses and serials).";
    case Message::FetchLogs: return chinese ? "获取日志" : "Fetch logs";
    case Message::ShowInFolder: return chinese ? "在文件夹中显示" : "Show in folder";
    case Message::SettingsApp: return chinese ? "设置应用" : "Settings app";
    case Message::StartsFromTheHomebrewMenu: return chinese ? "从自制软件菜单启动。" : "Starts from the homebrew menu.";
    case Message::CopyTheSettingsApp: return chinese ? "复制设置应用" : "Copy the settings app";
    case Message::OpenSetup: return chinese ? "打开配置页面" : "Open Setup";
    }
    return "";
}

inline const char* tr(Message id) { return tr(id, selectedLanguage); }

} // namespace o2n::gui::i18n
