/// \file main.cpp
/// \brief Cross-platform example demonstrating how to attach a Morpheus RenderWindow
///        (and graphics API render system) to an externally owned wxWidgets viewport.
///
/// The wxWidgets application owns the native top-level frame and embedded viewport panel,
/// while Morpheus wraps the native handle non-owningly:
///   - Windows: HWND from wxWindow::GetHandle()
///   - macOS:   NSView* from wxWindow::GetHandle()
///   - Linux:   X11 Window (XID) from gtk_widget_get_window() + gdk_x11_window_get_xid()
///
/// Use the "Morpheus" menu to detach and re-attach the Morpheus window at runtime without
/// destroying the host wxWidgets viewport.

#include <morpheus/application/po/options.hpp>
#include <morpheus/core/base/platform.hpp>
#include <morpheus/core/conformance/format.hpp>
#include <morpheus/core/conformance/print.hpp>
#include <morpheus/gfx/platform/concepts/render_system.hpp>
#include <morpheus/gfx/platform/os.hpp>
#include <morpheus/vis/render_system_factory.hpp>

#include <boost/hana.hpp>

#include <wx/app.h>
#include <wx/frame.h>
#include <wx/menu.h>
#include <wx/panel.h>
#include <wx/sizer.h>
#include <wx/stattext.h>

#include <concepts>
#include <cstdlib>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>

#if (MORPHEUS_BUILD_PLATFORM == MORPHEUS_TARGET_PLATFORM_LINUX)
extern "C" {
struct _GtkWidget;
struct _GdkWindow;
struct _GdkDisplay;
struct _GdkScreen;
struct _GdkVisual;

auto gtk_widget_get_realized(_GtkWidget* widget) -> int;
auto gtk_widget_get_screen(_GtkWidget* widget) -> _GdkScreen*;
auto gdk_screen_get_system_visual(_GdkScreen* screen) -> _GdkVisual*;
void gtk_widget_set_visual(_GtkWidget* widget, _GdkVisual* visual);
void gtk_widget_realize(_GtkWidget* widget);
auto gtk_widget_get_window(_GtkWidget* widget) -> _GdkWindow*;
auto gdk_window_get_display(_GdkWindow* window) -> _GdkDisplay*;
void gdk_display_sync(_GdkDisplay* display);
auto gdk_x11_window_get_xid(_GdkWindow* window) -> unsigned long;
}
#endif

// LCOV_EXCL_START
namespace
{

enum MenuId : int
{
    IdAttachDetach = wxID_HIGHEST + 1,
};

struct ExampleOptions
{
    bool smokeTest = false;

    void addOptions(boost::program_options::options_description& options)
    {
        options.add_options()(
            "smoke-test", boost::program_options::bool_switch(&smokeTest), "Attach Morpheus to the wxWidgets viewport, print status, and exit immediately.");
    }
};

[[nodiscard]] auto extractNativeHandle(wxWindow* const window) -> morpheus::gfx::os::RenderWindow::WindowHandle
{
    if (window == nullptr)
    {
        return {};
    }

#if (MORPHEUS_BUILD_PLATFORM == MORPHEUS_TARGET_PLATFORM_PC_WINDOWS) || (MORPHEUS_BUILD_PLATFORM == MORPHEUS_TARGET_PLATFORM_APPLE)
    return static_cast<morpheus::gfx::os::RenderWindow::WindowHandle>(window->GetHandle());
#elif (MORPHEUS_BUILD_PLATFORM == MORPHEUS_TARGET_PLATFORM_LINUX)
    auto const realizeWithSystemVisual = [](_GtkWidget* const widget)
    {
        if (widget == nullptr || gtk_widget_get_realized(widget) != 0)
        {
            return;
        }
        if (_GdkScreen* const screen = gtk_widget_get_screen(widget); screen != nullptr)
        {
            if (_GdkVisual* const visual = gdk_screen_get_system_visual(screen); visual != nullptr)
            {
                gtk_widget_set_visual(widget, visual);
            }
        }
        gtk_widget_realize(widget);
    };

    if (wxWindow* const topLevel = wxGetTopLevelParent(window); topLevel != nullptr && topLevel != window)
    {
        realizeWithSystemVisual(reinterpret_cast<_GtkWidget*>(topLevel->GetHandle()));
    }
    auto* const gtkWidget = reinterpret_cast<_GtkWidget*>(window->GetHandle());
    if (gtkWidget == nullptr)
    {
        return {};
    }
    realizeWithSystemVisual(gtkWidget);
    _GdkWindow* const gdkWindow = gtk_widget_get_window(gtkWidget);
    if (gdkWindow == nullptr)
    {
        return {};
    }
    if (_GdkDisplay* const gdkDisplay = gdk_window_get_display(gdkWindow); gdkDisplay != nullptr)
    {
        gdk_display_sync(gdkDisplay);
    }
    return static_cast<morpheus::gfx::os::RenderWindow::WindowHandle>(gdk_x11_window_get_xid(gdkWindow));
#else
    return {};
#endif
}

template <typename RS>
concept SupportsExternalWindow =
    morpheus::gfx::concepts::RenderSystem<RS> && std::same_as<typename RS::Window::WindowHandle, morpheus::gfx::os::RenderWindow::WindowHandle>;

template <typename RS>
struct OwnedSystemWindow
{
    OwnedSystemWindow(std::optional<RS>&& rs, typename RS::Window&& win) noexcept
        : system(std::move(rs))
        , window(std::move(win))
    {}

    // Stored before window so the window/surface is destroyed before the render system.
    std::optional<RS> system;
    typename RS::Window window;

    [[nodiscard]] static constexpr auto backendName() noexcept -> std::string_view { return RS::getGraphicsApi(); }
};

struct PlatformOsWindow
{
    explicit PlatformOsWindow(morpheus::gfx::os::RenderWindow&& win) noexcept
        : window(std::move(win))
    {}

    morpheus::gfx::os::RenderWindow window;

    [[nodiscard]] static constexpr auto backendName() noexcept -> std::string_view { return "Platform OS Window"; }
};

struct BackendVariantTraits
{
    static constexpr auto variantType = []() consteval
    {
        namespace hana = boost::hana;
        constexpr auto supportedSystems = hana::filter(hana::to_tuple(hana::values(morpheus::vis::RenderSystemFactory::availableAPIs())),
                                                       [](auto rsType) { return hana::bool_c<SupportsExternalWindow<typename decltype(rsType)::type>>; });
        constexpr auto entryTypes =
            hana::transform(supportedSystems, [](auto rsType) { return hana::type_c<OwnedSystemWindow<typename decltype(rsType)::type>>; });
        constexpr auto allTypes = hana::concat(hana::make_tuple(hana::type_c<std::monostate>, hana::type_c<PlatformOsWindow>), entryTypes);
        return hana::unpack(allTypes, hana::template_<std::variant>);
    }();

    using Type = typename decltype(+variantType)::type;
};

class AttachedBackend
{
public:
    using BackendVariant = BackendVariantTraits::Type;

    [[nodiscard]] auto isAttached() const noexcept -> bool { return !std::holds_alternative<std::monostate>(mBackend); }

    [[nodiscard]] auto attach(morpheus::gfx::os::RenderWindow::WindowHandle const handle,
                              morpheus::gfx::WindowConfig const& config,
                              morpheus::vis::API const preferredApi) -> morpheus::conf::exp::expected<void, std::string>
    {
        detach();

        bool attached = false;
        auto const tryPass = [&](bool const matchPreferredOnly)
        {
            boost::hana::for_each(morpheus::vis::RenderSystemFactory::availableAPIs(),
                                  [&](auto const& pair)
                                  {
                                      if (attached)
                                      {
                                          return;
                                      }
                                      using ApiConstant = typename decltype(+boost::hana::first(pair))::type;
                                      constexpr auto api = ApiConstant::value;
                                      if (matchPreferredOnly != (api == preferredApi))
                                      {
                                          return;
                                      }
                                      using RS = typename decltype(+boost::hana::second(pair))::type;
                                      if constexpr (SupportsExternalWindow<RS>)
                                      {
                                          attached = tryAttachRenderSystem<RS>(handle, config);
                                      }
                                  });
        };

        // Try the requested API first, then fall back across remaining compiled render systems.
        tryPass(true);
        if (!attached)
        {
            tryPass(false);
        }

        if (attached)
        {
            return {};
        }

        auto osWindow = morpheus::gfx::os::RenderWindow::create(handle, config);
        if (!osWindow)
        {
            return morpheus::conf::exp::unexpected(std::move(osWindow).error());
        }

        mBackend.emplace<PlatformOsWindow>(std::move(osWindow).value());
        return {};
    }

    void resize()
    {
        std::visit(
            [](auto& entry)
            {
                if constexpr (!std::is_same_v<std::decay_t<decltype(entry)>, std::monostate>)
                {
                    entry.window.resize();
                }
            },
            mBackend);
    }

    [[nodiscard]] auto describeStatus() const -> std::string
    {
        return std::visit(
            [](auto const& entry) -> std::string
            {
                using Entry = std::decay_t<decltype(entry)>;
                if constexpr (std::is_same_v<Entry, std::monostate>)
                {
                    return "Detached (wxWidgets viewport remains alive)";
                }
                else
                {
                    auto const& w = entry.window;
                    return morpheus::conf::fmt::format("Attached ({}) | Logical: {}x{} | Drawable: {}x{} | Scale: {:.2f}x",
                                                       Entry::backendName(),
                                                       w.width(),
                                                       w.height(),
                                                       w.drawableWidth(),
                                                       w.drawableHeight(),
                                                       w.backingScaleFactor());
                }
            },
            mBackend);
    }

    void detach() { mBackend.emplace<std::monostate>(); }

private:
    template <SupportsExternalWindow RS>
    [[nodiscard]] auto tryAttachRenderSystem(morpheus::gfx::os::RenderWindow::WindowHandle const handle, morpheus::gfx::WindowConfig const& config) -> bool
    {
        if constexpr (std::default_initializable<RS> && requires(RS const& rs) { rs.createWindow(handle, config); })
        {
            RS system{};
            if (auto window = system.createWindow(handle, config); window)
            {
                mBackend.template emplace<OwnedSystemWindow<RS>>(std::optional<RS>(std::move(system)), std::move(window).value());
                return true;
            }
        }
        else if constexpr (requires(RS const& rs) {
                               RS::create();
                               rs.createWindow(handle, config);
                           })
        {
            if (auto system = RS::create(); system)
            {
                if (auto window = system->createWindow(handle, config); window)
                {
                    mBackend.template emplace<OwnedSystemWindow<RS>>(std::optional<RS>(std::move(system).value()), std::move(window).value());
                    return true;
                }
            }
        }
        else if constexpr (requires(RS const& rs) {
                               RS::enumerateAdapters();
                               RS::create(RS::enumerateAdapters().front());
                               rs.createWindow(handle, config);
                           })
        {
            if (auto const adapters = RS::enumerateAdapters(); !adapters.empty())
            {
                if (auto system = RS::create(adapters.front()); system)
                {
                    if (auto window = system->createWindow(handle, config); window)
                    {
                        mBackend.template emplace<OwnedSystemWindow<RS>>(std::optional<RS>(std::move(system).value()), std::move(window).value());
                        return true;
                    }
                }
            }
        }
        else if constexpr (requires { RS::Window::create(handle, config); })
        {
            if (auto window = RS::Window::create(handle, config); window)
            {
                mBackend.template emplace<OwnedSystemWindow<RS>>(std::optional<RS>{}, std::move(window).value());
                return true;
            }
        }
        return false;
    }

    BackendVariant mBackend;
};

class ExternalWindowFrame final : public wxFrame
{
public:
    ExternalWindowFrame(morpheus::gfx::WindowConfig config, morpheus::vis::API const preferredApi)
        : wxFrame(nullptr, wxID_ANY, wxString::FromUTF8(config.windowName.data(), config.windowName.size()), wxDefaultPosition, wxDefaultSize)
        , mWindowConfig(std::move(config))
        , mPreferredApi(preferredApi)
    {
        auto* const morpheusMenu = new wxMenu();
        mAttachMenuItem = morpheusMenu->Append(IdAttachDetach, "&Detach Morpheus Window\tCtrl+D", "Detach or re-attach Morpheus to the wxWidgets viewport");
        morpheusMenu->AppendSeparator();
        morpheusMenu->Append(wxID_EXIT);

        auto* const menuBar = new wxMenuBar();
        menuBar->Append(morpheusMenu, "&Morpheus");
        SetMenuBar(menuBar);

        CreateStatusBar(1);

        auto* const rootSizer = new wxBoxSizer(wxVERTICAL);

        mBannerLabel = new wxStaticText(this,
                                        wxID_ANY,
                                        "The panel below is owned by wxWidgets and wrapped non-owningly by Morpheus. "
                                        "Resize the window or toggle Attach/Detach from the Morpheus menu.");
        rootSizer->Add(mBannerLabel, 0, wxEXPAND | wxALL, 8);

        // Embedded viewport owned by wxWidgets; Morpheus attaches to its native handle without taking ownership.
        mViewport = new wxPanel(this, wxID_ANY, wxDefaultPosition, wxSize(mWindowConfig.width, mWindowConfig.height));
        mViewport->SetMinSize(wxSize(mWindowConfig.width, mWindowConfig.height));
        mViewport->SetBackgroundColour(wxColour(24, 28, 36));
        rootSizer->Add(mViewport, 1, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 8);

        SetSizerAndFit(rootSizer);
        mViewport->SetMinSize(wxSize(160, 120));

        Bind(wxEVT_MENU, &ExternalWindowFrame::onToggleAttach, this, IdAttachDetach);
        Bind(wxEVT_MENU, &ExternalWindowFrame::onExit, this, wxID_EXIT);
        Bind(wxEVT_CLOSE_WINDOW, &ExternalWindowFrame::onClose, this);
        mViewport->Bind(wxEVT_SIZE, &ExternalWindowFrame::onViewportResize, this);

        attachMorpheusWindow();
    }

    ~ExternalWindowFrame() override { mBackend.detach(); }

    [[nodiscard]] auto isAttached() const noexcept -> bool { return mBackend.isAttached(); }

    [[nodiscard]] auto statusSummary() const -> std::string { return mBackend.describeStatus(); }

private:
    void attachMorpheusWindow()
    {
        auto const handle = extractNativeHandle(mViewport);
        if (handle == morpheus::gfx::os::RenderWindow::WindowHandle{})
        {
            SetStatusText("Failed to extract native OS handle from wxWidgets viewport");
            return;
        }

        if (auto result = mBackend.attach(handle, mWindowConfig, mPreferredApi); !result)
        {
            SetStatusText(wxString::FromUTF8("Failed to attach Morpheus window: " + result.error()));
            return;
        }

        updateUiState();
    }

    void updateUiState()
    {
        if (mAttachMenuItem != nullptr)
        {
            mAttachMenuItem->SetItemLabel(mBackend.isAttached() ? "&Detach Morpheus Window\tCtrl+D" : "&Attach Morpheus Window\tCtrl+D");
        }
        auto const status = mBackend.describeStatus();
        SetStatusText(wxString::FromUTF8(status.data(), status.size()));
    }

    void onViewportResize(wxSizeEvent& event)
    {
        event.Skip();
        if (mBackend.isAttached())
        {
#if (MORPHEUS_BUILD_PLATFORM == MORPHEUS_TARGET_PLATFORM_LINUX)
            if (auto* const gtkWidget = reinterpret_cast<_GtkWidget*>(mViewport->GetHandle()); gtkWidget != nullptr)
            {
                if (_GdkWindow* const gdkWindow = gtk_widget_get_window(gtkWidget); gdkWindow != nullptr)
                {
                    if (_GdkDisplay* const gdkDisplay = gdk_window_get_display(gdkWindow); gdkDisplay != nullptr)
                    {
                        gdk_display_sync(gdkDisplay);
                    }
                }
            }
#endif
            mBackend.resize();
            updateUiState();
        }
    }

    void onToggleAttach(wxCommandEvent& /*event*/)
    {
        if (mBackend.isAttached())
        {
            mBackend.detach();
            updateUiState();
        }
        else
        {
            attachMorpheusWindow();
        }
    }

    void onExit(wxCommandEvent& /*event*/) { Close(true); }

    void onClose(wxCloseEvent& event)
    {
        // Always release the non-owning Morpheus wrapper before wxWidgets destroys the host viewport.
        mBackend.detach();
        event.Skip();
    }

    morpheus::gfx::WindowConfig mWindowConfig;
    morpheus::vis::API mPreferredApi = morpheus::vis::API::Vulkan;
    wxMenuItem* mAttachMenuItem = nullptr;
    wxStaticText* mBannerLabel = nullptr;
    wxPanel* mViewport = nullptr;
    AttachedBackend mBackend;
};

class ExternalWindowApp final : public wxApp
{
public:
    ExternalWindowApp(morpheus::gfx::WindowConfig config, morpheus::vis::API const preferredApi, bool const smokeTest)
        : mWindowConfig(std::move(config))
        , mPreferredApi(preferredApi)
        , mSmokeTest(smokeTest)
    {}

    bool OnInit() override
    {
        if (!wxApp::OnInit())
        {
            return false;
        }

        mFrame = new ExternalWindowFrame(mWindowConfig, mPreferredApi);
        if (!mSmokeTest && mWindowConfig.visible)
        {
            mFrame->Show(true);
            if (mWindowConfig.fullScreen)
            {
                mFrame->ShowFullScreen(true);
            }
        }
        return true;
    }

    int OnRun() override
    {
        if (mSmokeTest)
        {
            bool const attached = mFrame != nullptr && mFrame->isAttached();
            if (mFrame != nullptr)
            {
                morpheus::conf::print::print("ExternalWindowWx smoke test: {}\n", mFrame->statusSummary());
                mFrame->Destroy();
                mFrame = nullptr;
            }
            ProcessPendingEvents();
            DeletePendingObjects();
            return attached ? 0 : 1;
        }
        return wxApp::OnRun();
    }

private:
    morpheus::gfx::WindowConfig mWindowConfig;
    morpheus::vis::API mPreferredApi = morpheus::vis::API::Vulkan;
    bool mSmokeTest = false;
    ExternalWindowFrame* mFrame = nullptr;
};

} // namespace

int main(int argc, char* argv[])
{
#if (MORPHEUS_BUILD_PLATFORM == MORPHEUS_TARGET_PLATFORM_LINUX)
    ::setenv("GDK_BACKEND", "x11", 0);
#endif
    morpheus::gfx::WindowConfig windowConfig;
    morpheus::vis::RenderSystemFactory renderSystemFactory;
    ExampleOptions exampleOptions;

    if (auto const result =
            morpheus::application::po::parseProgramOptions(argc,
                                                           argv,
                                                           morpheus::application::po::HelpDocumentation{
                                                               "ExternalWindowWx",
                                                               "Demonstrates embedding a Morpheus RenderWindow in an externally owned wxWidgets viewport.",
                                                               std::nullopt,
                                                           },
                                                           windowConfig,
                                                           renderSystemFactory,
                                                           exampleOptions))
    {
        return result.value();
    }

    wxApp::SetInstance(new ExternalWindowApp(std::move(windowConfig), renderSystemFactory.getActiveAPI(), exampleOptions.smokeTest));
    int wxArgc = 1;
    char* wxArgv[] = {argv[0], nullptr};
    return wxEntry(wxArgc, wxArgv);
}
// LCOV_EXCL_STOP
