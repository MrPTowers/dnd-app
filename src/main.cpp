// DnD Toolbox entry point: sets up a GLFW window with an OpenGL 3 context and
// Dear ImGui (docking + multi-viewport), then hands each frame to MyApp::RenderUI().
//
// Command line:
//   --screenshot <file.png>  render a few frames, save the window as PNG and exit; prints the overflow check
//                            (content cut off at its container's edge, see ui/overflow_check.h)
//   --frames <n>             frames to render before the screenshot (default 30)
//   --page <name>            page to show first (e.g. "encounter")
//   --open-all               open every tool (useful with --screenshot)
//   --demo                   fill the tools with sample results
//   --show <overlay>         open "history", "palette", "shortcuts", "whatsnew", "homebrew[:query]",
//                            "playerview", "playerview-controls",
//                            "sharing", "invite" (sharing + the Invite players dialog), "tab:<sheet tab>",
//                            "setups" (the Encounter setups window), "handout:<image>" or "ref:<link>" (a Reference
//                            entry: "item:Rope|PHB")
//   --theme <name>           "dark", "parchment" or "contrast"
//   --size <W>x<H>           window size (e.g. 1280x1400 for tall screenshots)
//   --seed-config <dir>      screenshots: copy this folder into the temporary settings folder first
//   --keep-settings          screenshots: keep the seeded settings.conf (otherwise the defaults are used)
//   --switch-campaign <dir>  screenshots: switch to this campaign folder; repeat for more, one every 40 frames
//   --now-playing <track>    screenshots: show this Music note track in the status bar's Now playing (#472)
//   --ambience <name>        screenshots: start this sound from the vault's Audio folder (#338), or this ambience
//                            preset (#476); repeatable

#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <filesystem>
#include <string>

#define GL_SILENCE_DEPRECATION
#include <GLFW/glfw3.h>

#include "core/config.h"
#include "core/log.h"
#include "core/process.h"
#include "core/themes.h"
#include "core/user_paths.h"
#include "ui/app_state.h"
#include "ui/app_update.h"
#include "ui/application.h"
#include "ui/autosave.h"
#include "ui/backups.h"
#include "ui/campaign_store.h"
#include "ui/fonts.h"
#include "ui/overflow_check.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/window_utils.h"

namespace {

struct CommandLine {
    std::string screenshotPath;
    int frames = 30;
    std::string theme;           // "dark", "parchment" or "contrast" (overrides the saved setting)
    bool colorblind = false;     // --colorblind: the colorblind-safe palette (#410), for screenshots
    float zoom = 0.0f;           // --zoom 1.5 (0 = the saved setting), for overflow checks at every zoom (#406)
    int width = 0, height = 0;   // window size override (screenshots)
    std::string vault, campaign; // Obsidian vault / campaign folder overrides
    std::string seedConfig;      // screenshots: starting contents of the settings folder
    bool keepSettings = false;   // screenshots: --keep-settings uses the seeded settings.conf (replaying a setup)
    std::vector<std::string>
        switchTo;           // screenshots: --switch-campaign <folder>, one every 40 frames (campaign switches)
    std::string nowPlaying; // screenshots: --now-playing <track>
    std::vector<std::string> ambience; // screenshots: --ambience <sound name>
    MyApp::LaunchOptions launch;
};

CommandLine parseCommandLine(int argc, char** argv) {
    CommandLine cl;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        const bool hasValue = i + 1 < argc;
        if (arg == "--screenshot" && hasValue)
            cl.screenshotPath = argv[++i];
        else if (arg == "--frames" && hasValue)
            cl.frames = std::max(1, std::atoi(argv[++i]));
        else if (arg == "--page" && hasValue)
            cl.launch.page = argv[++i];
        else if (arg == "--open-all")
            cl.launch.openAllTools = true;
        else if (arg == "--demo")
            cl.launch.demo = true;
        else if (arg == "--show" && hasValue)
            cl.launch.show = argv[++i];
        else if (arg == "--colorblind")
            cl.colorblind = true;
        else if (arg == "--zoom" && hasValue)
            cl.zoom = static_cast<float>(std::atof(argv[++i]));
        else if (arg == "--theme" && hasValue)
            cl.theme = argv[++i];
        else if (arg == "--vault" && hasValue)
            cl.vault = argv[++i];
        else if (arg == "--campaign" && hasValue)
            cl.campaign = argv[++i];
        else if (arg == "--keep-settings")
            cl.keepSettings = true;
        else if (arg == "--switch-campaign" && hasValue)
            cl.switchTo.emplace_back(argv[++i]);
        else if (arg == "--now-playing" && hasValue)
            cl.nowPlaying = argv[++i];
        else if (arg == "--ambience" && hasValue)
            cl.ambience.emplace_back(argv[++i]);
        else if (arg == "--seed-config" && hasValue)
            cl.seedConfig = argv[++i];
        else if (arg == "--note" && hasValue)
            cl.launch.note = argv[++i];
        else if (arg == "--size" && hasValue)
            std::sscanf(argv[++i], "%dx%d", &cl.width, &cl.height);
        else
            std::fprintf(stderr, "Ignoring unknown argument: %s\n", arg.c_str());
    }
    cl.launch.screenshotMode = !cl.screenshotPath.empty();
    return cl;
}

void glfwErrorCallback(int error, const char* description) {
    dnd::log::error("GLFW error " + std::to_string(error) + ": " + description);
}

void rememberWindowGeometry(GLFWwindow* window) {
    dnd::Settings& s = MyApp::settings();
    s.maximized = glfwGetWindowAttrib(window, GLFW_MAXIMIZED) != 0;
    if (!s.maximized) {
        glfwGetWindowPos(window, &s.windowX, &s.windowY);
        glfwGetWindowSize(window, &s.windowWidth, &s.windowHeight);
    }
}

} // namespace

int main(int argc, char** argv) {
    // Packaging helper: DND-App --export-icon <file.png|file.ico> [size] [--tile] (--tile: the player page's
    // home-screen icon, scripts/make_page_icon.sh)
    if (argc >= 3 && std::strcmp(argv[1], "--export-icon") == 0)
        return MyApp::ExportAppIcon(argv[2], argc >= 4 ? std::atoi(argv[3]) : 256,
                                    argc >= 5 && std::strcmp(argv[4], "--tile") == 0)
                   ? 0
                   : 1;

    const CommandLine cl = parseCommandLine(argc, argv);
    const bool screenshot = cl.launch.screenshotMode;
    if (screenshot) {
        // Never touch the real user settings when rendering screenshots.
        const std::string dir = (std::filesystem::temp_directory_path() / "dnd-app-screenshot").string();
        std::error_code ec;
        std::filesystem::remove_all(dir, ec);
        if (!cl.seedConfig.empty())
            std::filesystem::copy(cl.seedConfig, dir, std::filesystem::copy_options::recursive, ec);
#if defined(_WIN32)
        _putenv_s("DND_APP_CONFIG_DIR", dir.c_str());
#else
        setenv("DND_APP_CONFIG_DIR", dir.c_str(), 1);
#endif
    }

    dnd::log::init(dnd::userFile("logs/dnd-app.log"));
    const bool previousRunCrashed = !screenshot && dnd::log::beginSession(dnd::userFile("running.lock"));
    dnd::log::info(std::string("DnD Toolbox ") + DND_APP_VERSION + " starting");
    dnd::log::info("Assets: " + dnd::assetPath("") + "  Settings: " + dnd::userConfigDir());

    glfwSetErrorCallback(glfwErrorCallback);
    MyApp::ChoosePlatform();
    if (!glfwInit()) {
        MyApp::ShowFatalError("DnD Toolbox",
                              "Couldn't initialise the window system (GLFW).\nDetails are in " + dnd::log::path());
        return 1;
    }
    dnd::log::info("Window system: " + MyApp::WindowSystemName());

#if defined(__APPLE__)
    // macOS only offers core-profile contexts from 3.2 up.
    const char* glsl_version = "#version 150";
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 2);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
#else
    // GL 3.0 + GLSL 130
    const char* glsl_version = "#version 130";
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 0);
#endif

    dnd::Settings& settings = MyApp::settings();
    if (screenshot && !cl.keepSettings) settings = dnd::Settings(); // deterministic screenshots
    if (!cl.vault.empty()) settings.vaultPath = cl.vault;
    if (!cl.campaign.empty()) settings.campaignFolder = cl.campaign;
    if (cl.width > 0 && cl.height > 0) {
        settings.windowWidth = cl.width;
        settings.windowHeight = cl.height;
    }
    if (cl.theme == "dark")
        settings.theme = dnd::kDefaultTheme;
    else if (cl.theme == "contrast")
        settings.theme = dnd::kHighContrastTheme;
    else if (dnd::findTheme(cl.theme))
        settings.theme = cl.theme; // any theme id (#424)
    if (cl.zoom > 0.0f) settings.fontScale = std::clamp(cl.zoom, 0.8f, 1.5f);
    if (cl.colorblind) settings.colorblind = true;
    const float main_scale = ImGui_ImplGlfw_GetContentScaleForMonitor(glfwGetPrimaryMonitor());
    if (!screenshot)
        glfwWindowHint(GLFW_MAXIMIZED, settings.startMaximized || settings.maximized ? GLFW_TRUE : GLFW_FALSE);
    // A screenshot run draws into a window that's never shown, so it doesn't pop up over (or take the focus from)
    // whatever is on the desktop; DND_SHOW_SCREENSHOT=1 shows it.
    if (screenshot && !std::getenv("DND_SHOW_SCREENSHOT")) {
        glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
        glfwWindowHint(GLFW_FOCUS_ON_SHOW, GLFW_FALSE);
    }
    const bool customFrame = MyApp::WantsCustomFrame(settings.frameStyle);
    glfwWindowHint(GLFW_DECORATED, customFrame ? GLFW_FALSE : GLFW_TRUE);
    GLFWwindow* window = glfwCreateWindow(static_cast<int>(settings.windowWidth * (screenshot ? main_scale : 1.0f)),
                                          static_cast<int>(settings.windowHeight * (screenshot ? main_scale : 1.0f)),
                                          "DnD Toolbox", nullptr, nullptr);
    if (window == nullptr) {
        MyApp::ShowFatalError("DnD Toolbox", "Couldn't create the window. DnD Toolbox needs OpenGL 3.0 or newer; "
                                             "updating your graphics driver usually fixes this.\nDetails are in " +
                                                 dnd::log::path());
        glfwTerminate();
        return 1;
    }
    if (!screenshot && settings.windowX >= 0 && settings.windowY >= 0 && !settings.maximized)
        glfwSetWindowPos(window, settings.windowX, settings.windowY);
    glfwSetWindowSizeLimits(window, 800, 500, GLFW_DONT_CARE, GLFW_DONT_CARE);
    MyApp::SetAppIcon(window);
    glfwMakeContextCurrent(window);
    glfwSwapInterval(1); // vsync

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    MyApp::EnableOverflowCheck(screenshot);
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
    // Extra OS windows (pop-outs, tooltips outside the main window) need a platform that can
    // position windows; on Wayland they appear as flickering black windows, so keep them inside.
    if (settings.viewports && !screenshot && MyApp::PlatformSupportsViewports())
        io.ConfigFlags |= ImGuiConfigFlags_ViewportsEnable;

    // Layout is stored per user, never in the working directory.
    static const std::string iniPath = dnd::userFile("imgui.ini");
    io.IniFilename = screenshot ? nullptr : iniPath.c_str();

    MyApp::LoadFonts();
    ImGui::GetStyle().FontScaleMain = settings.fontScale;
    MyApp::SetColorblind(settings.colorblind);
    MyApp::ApplyTheme(settings.theme, main_scale);
    MyApp::ApplyNativeFrameTheme(window);
    std::string frameTheme = settings.theme;
    io.ConfigDpiScaleFonts = true;
    io.ConfigDpiScaleViewports = true;

    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init(glsl_version);

    MyApp::Configure(cl.launch, main_scale);
    if (previousRunCrashed) {
        dnd::log::warning("The previous session ended unexpectedly");
        MyApp::Toast("DnD Toolbox closed unexpectedly last time. The log is in " + dnd::log::path(),
                     MyApp::ToastKind::Warning);
    }

    // Window operations for the app-drawn title bar.
    MyApp::WindowDragger dragger;
    MyApp::SetCustomFrameActive(customFrame);
    MyApp::SetWindowControls({
        [window] { glfwIconifyWindow(window); },
        [window] {
            if (glfwGetWindowAttrib(window, GLFW_MAXIMIZED))
                glfwRestoreWindow(window);
            else
                glfwMaximizeWindow(window);
        },
        [window] { glfwSetWindowShouldClose(window, GLFW_TRUE); },
        [window] { return glfwGetWindowAttrib(window, GLFW_MAXIMIZED) != 0; },
        [window, &dragger] { dragger.beginMove(window); },
        [window, &dragger](int edge) { dragger.beginResize(window, static_cast<MyApp::ResizeEdge>(edge)); },
        [window](bool custom) {
            glfwSetWindowAttrib(window, GLFW_DECORATED, custom ? GLFW_FALSE : GLFW_TRUE);
            MyApp::SetCustomFrameActive(custom);
        },
    });

    MyApp::Fullscreen fullscreen;
    int frame = 0;
    const bool perf = std::getenv("DND_PERF") != nullptr;
    int perfFrames = 0, perfSlow = 0;
    double perfMax = 0, perfTotal = 0;
    while (!glfwWindowShouldClose(window)) {
        glfwPollEvents();
        dragger.update(window);
        if (settings.theme != frameTheme) { // keep the native title bar in step with the theme
            frameTheme = settings.theme;
            MyApp::ApplyNativeFrameTheme(window);
        }
        if (MyApp::ConsumeFullscreenRequest()) {
            fullscreen.toggle(window);
            MyApp::SetFullscreenActive(fullscreen.active());
        }
        if (glfwGetWindowAttrib(window, GLFW_ICONIFIED) != 0) {
            ImGui_ImplGlfw_Sleep(10);
            continue;
        }

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();

        const auto frameStart = std::chrono::steady_clock::now();
        try {
            MyApp::RenderUI();
        } catch (const std::exception& e) {
            // Keep a record and tell the user instead of disappearing without a trace.
            dnd::log::error(std::string("Unhandled exception: ") + e.what());
            ImGui::EndFrame();
            MyApp::ShowFatalError("DnD Toolbox", std::string("Something went wrong and DnD Toolbox has to close:\n") +
                                                     e.what() + "\n\nDetails are in " + dnd::log::path());
            break;
        }

        if (perf) { // DND_PERF=1 (#463): frames whose UI work took over 50 ms, and a summary at the end
            const double ms =
                std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - frameStart).count();
            perfMax = std::max(perfMax, ms);
            perfTotal += ms;
            ++perfFrames;
            if (ms > 50.0) {
                ++perfSlow;
                std::fprintf(stderr, "perf: frame %d took %.1f ms\n", perfFrames, ms);
            }
        }
        ImGui::Render();
        int display_w = 0, display_h = 0;
        glfwGetFramebufferSize(window, &display_w, &display_h);
        glViewport(0, 0, display_w, display_h);
        const ImVec4 bg = MyApp::palette().background;
        glClearColor(bg.x, bg.y, bg.z, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

        if (io.ConfigFlags & ImGuiConfigFlags_ViewportsEnable) {
            GLFWwindow* backup_current_context = glfwGetCurrentContext();
            ImGui::UpdatePlatformWindows();
            ImGui::RenderPlatformWindowsDefault();
            glfwMakeContextCurrent(backup_current_context);
        }

        MyApp::CaptureProblemReportPicture(window);
        if (screenshot && frame == 30 && !cl.nowPlaying.empty()) MyApp::ShowNowPlayingForScreenshot(cl.nowPlaying);
        if (screenshot && frame == 30)
            for (const auto& name : cl.ambience) MyApp::StartAmbienceForScreenshot(name);
        if (screenshot && frame > 0 && frame % 40 == 0 && static_cast<std::size_t>(frame / 40) <= cl.switchTo.size())
            MyApp::campaigns().open(cl.switchTo[static_cast<std::size_t>(frame / 40) - 1], true);
        if (screenshot && ++frame >= cl.frames) {
            MyApp::PrintOverflowReport(ImGui::GetDrawData(), stdout);
            const bool ok = MyApp::SaveFramebufferPng(window, cl.screenshotPath);
            std::fprintf(ok ? stdout : stderr, "%s %s\n", ok ? "Saved" : "Failed to save", cl.screenshotPath.c_str());
            glfwSetWindowShouldClose(window, GLFW_TRUE);
        }

        glfwSwapBuffers(window);
    }

    if (perf && perfFrames > 0)
        std::fprintf(stderr, "perf: %d frames, %.1f ms average, %.1f ms slowest, %d over 50 ms\n", perfFrames,
                     perfTotal / perfFrames, perfMax, perfSlow);
    if (fullscreen.active()) fullscreen.toggle(window); // remember the windowed size, not fullscreen
    if (!screenshot) {
        rememberWindowGeometry(window);
        MyApp::saveSettings();
    }

    MyApp::MapMakerSave();
    MyApp::SaveSessionNow();
    MyApp::StopPlayerViewSharing();
    MyApp::StopBackups();
    dnd::log::info("Shutting down");
    if (!screenshot) dnd::log::endSession();

    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();

    glfwDestroyWindow(window);
    glfwTerminate();
    // After an update: start the new build once this one has saved everything.
    if (const std::string program = MyApp::TakeRestartProgram(); !program.empty()) {
        dnd::log::info("Restarting: " + program);
        dnd::launchDetached({program});
    }
    return 0;
}
