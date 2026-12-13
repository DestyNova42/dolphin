// Copyright 2026 Dolphin Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#include "DolphinQt/BigPicture/BigPictureWindow.h"

#include <algorithm>
#include <optional>
#include <set>
#include <cctype>
#include <functional>
#include <chrono>
#include <cmath>
#include <iterator>
#include <numbers>
#include <string>
#include <vector>
#include <map>
#include <variant>
#include <numbers>

#include <fmt/format.h>

#include <QDateTime>
#include <QDir>
#include <QDesktopServices>
#include <thread>

#include <QDirIterator>
#include <QFileInfo>
#include <QFile>
#include <QGuiApplication>
#include <QScreen>
#include <QWindow>
#include <QFont>
#include <QFontDatabase>
#include <QFontMetrics>
#include <QHash>
#include <QImage>
#include <QKeyEvent>
#include <QWheelEvent>
#include <QMouseEvent>
#ifdef HAVE_BIGPICTURE_DBUS
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusReply>
#include <QDBusUnixFileDescriptor>
#include <unistd.h>
#endif
#include <QStandardPaths>
#include <QLocale>
#include <QPainter>
#include <QPainterPath>
#include <QRadialGradient>
#include <QRegularExpression>
#include <QSettings>
#include <QTime>
#include <QTimer>
#include <QTransform>

#include "Common/Config/Config.h"
#include "Common/Config/Layer.h"
#include "Common/CommonPaths.h"
#include "Common/FileUtil.h"
#include "Core/Config/GraphicsSettings.h"
#include "VideoCommon/FrameDumper.h"
#include "VideoCommon/LoadingProgress.h"
#include "VideoCommon/VideoConfig.h"
#include "VideoCommon/Widescreen.h"
#include "DolphinQt/BigPicture/BigPictureDisplay.h"
#ifdef _WIN32
#include "InputCommon/ControllerInterface/Switch2BLE/Switch2BLE.h"
#endif
#include "Core/Config/MainSettings.h"
#include "Core/ConfigLoaders/GameConfigLoader.h"
#include "Core/ConfigManager.h"
#include "Core/Core.h"
#include "Core/HW/EXI/EXI.h"
#include "Core/HW/EXI/EXI_Device.h"
#include "Core/HW/GCMemcard/GCMemcard.h"
#include "Core/HW/GCMemcard/GCMemcardUtils.h"
#include "Core/HW/Sram.h"
#include "Core/HW/DVD/DVDInterface.h"
#include "Core/HW/GCPad.h"
#include "Core/HW/GCPadEmu.h"
#include "Core/HW/Wiimote.h"
#include "Core/HW/WiimoteEmu/Extension/Classic.h"
#include "Core/HW/WiimoteEmu/Extension/Nunchuk.h"
#include "Core/HW/WiimoteEmu/WiimoteEmu.h"
#include "Core/HW/WiiSave.h"
#include "Core/HW/WiimoteReal/WiimoteReal.h"
#include "Core/Config/WiimoteSettings.h"
#include <QImageReader>
#include "Core/IOS/FS/FileSystem.h"
#include "Core/IOS/IOS.h"
#include "DiscIO/WiiSaveBanner.h"
#include "InputCommon/ControllerEmu/ControlGroup/Cursor.h"
#include "Core/HW/SI/SI_Device.h"
#include "Core/HotkeyManager.h"
#include "Core/State.h"
#include "Core/System.h"
#include "Core/TimePlayed.h"
#include "DiscIO/Enums.h"
#include "DolphinQt/BigPicture/BigPictureAudio.h"
#include "DolphinQt/BigPicture/BigPictureDriver.h"
#include "DolphinQt/BigPicture/BigPictureSync.h"
#include "DolphinQt/BigPicture/BigPictureUpdater.h"
#include "DolphinQt/GameList/GameListModel.h"
#include "DolphinQt/QtUtils/ImageConverter.h"
#include "DolphinQt/Settings.h"
#include "InputCommon/ControlReference/ControlReference.h"
#include "InputCommon/ControllerEmu/Control/Control.h"
#include "InputCommon/ControllerEmu/ControlGroup/ControlGroup.h"
#include "InputCommon/ControllerEmu/ControllerEmu.h"
#include "InputCommon/ControllerEmu/StickGate.h"
#include "InputCommon/ControllerInterface/ControllerInterface.h"
#include "InputCommon/ControllerInterface/CoreDevice.h"
#include "InputCommon/ControllerInterface/DualShockUDPClient/DualShockUDPClient.h"
#include "InputCommon/ControllerInterface/MappingCommon.h"
#include "InputCommon/GCPadStatus.h"
#include "InputCommon/InputConfig.h"
#include "UICommon/GameFile.h"

// Some Wii headers bring in Windows.h: drop the macros that clash with our names
#ifdef _WIN32
#undef TEXT
#undef DrawText
#undef DrawIcon
#undef DrawState
#endif

using Sound = BigPictureAudio::Sound;
namespace Prefs = BigPicturePrefs;

namespace
{
// Theme (validated mock-up "Mode manette")
// Theme colours (changed by ApplyTheme)
QColor BG(13, 11, 26);
QColor SURFACE(23, 20, 43);
QColor SURFACE_DEEP(18, 15, 36);
QColor RAISED(34, 29, 61);
QColor LINE(46, 40, 80);
QColor TEXT(244, 241, 255);
QColor TEXT_SOFT(185, 178, 214);
QColor TEXT_DIM(141, 133, 179);
QColor ACCENT(139, 108, 255);
QColor ACCENT_SOFT(201, 185, 255);

struct Palette
{
  QColor bg, surface, deep, raised, line, text, soft, dim, accent, accent_soft;
};

Palette PaletteFor(BigPicturePrefs::Theme theme)
{
  using T = BigPicturePrefs::Theme;
  switch (theme)
  {
  case T::IndigoGameCube:  // the indigo console
    return {{38, 31, 96},     {52, 44, 122},    {44, 37, 108},    {66, 56, 146},
            {88, 77, 172},    {248, 246, 255},  {210, 204, 244},  {166, 158, 222},
            {160, 146, 255},  {222, 214, 255}};
  case T::Spice:  // Spice Orange: orange like the console, black like its lid
    return {{240, 124, 20},   {226, 108, 10},   {232, 116, 14},   {252, 146, 48},
            {255, 176, 96},   {255, 255, 255},  {255, 236, 214},  {255, 212, 168},
            {28, 25, 30},     {66, 30, 0}};
  case T::JetBlack:  // Jet Black
    return {{6, 6, 8},        {20, 20, 23},     {12, 12, 14},     {34, 34, 39},
            {52, 52, 60},     {242, 242, 246},  {172, 172, 182},  {122, 122, 134},
            {196, 198, 210},  {228, 229, 236}};
  case T::Platinum:  // Platinum (silver)
    return {{206, 209, 216},  {188, 192, 202},  {197, 200, 208},  {174, 178, 190},
            {150, 154, 168},  {20, 21, 28},     {62, 64, 80},     {98, 101, 118},
            {84, 66, 186},    {72, 56, 170}};
  case T::PearlWhite:  // Pearl White
    return {{244, 243, 247},  {231, 230, 237},  {238, 237, 243},  {219, 218, 228},
            {198, 197, 210},  {26, 25, 36},     {78, 77, 98},     {120, 119, 142},
            {122, 104, 228},  {104, 86, 210}};
  default:
    return {{13, 11, 26},     {23, 20, 43},     {18, 15, 36},     {34, 29, 61},
            {46, 40, 80},     {244, 241, 255},  {185, 178, 214},  {141, 133, 179},
            {139, 108, 255},  {201, 185, 255}};
  }
}
const QColor OK_GREEN(91, 214, 154);
const QColor WARN(255, 180, 71);
const QColor DANGER(255, 180, 163);

constexpr int POLL_INTERVAL_MS = 16;
constexpr qint64 REPEAT_DELAY_MS = 350;
constexpr qint64 REPEAT_RATE_MS = 85;
constexpr int STICK_THRESHOLD = 60;
constexpr int SLOT_COUNT = 8;

constexpr u32 Bit(int action)
{
  return 1u << action;
}

enum Glyph
{
  G_HOME,
  G_LIBRARY,
  G_HEART,
  G_CAMERA,
  G_CARD,
  G_BARS,
  G_PAD,
  G_SLIDERS,
  G_MONITOR,
  G_POWER,
  G_PLAY,
  G_SAVE,
  G_LOAD,
  G_GEAR,
  G_CODE,
  G_DISC,
  G_EXIT,
  G_PLAYERS,
  G_LINK,
  G_CLOCK,
  G_CUBE,
  G_WINDOW,
  G_SPARK,
  G_SOUND,
  G_CHIP,
  G_WRENCH,
  G_CONSOLE,
  G_SYSTEM,
};

QColor WithAlpha(QColor c, qreal a);
QColor Shifted(const QColor& c, qreal turn);
bool IsWii(const UICommon::GameFile& game);

// Dates follow the language of the controller mode
QLocale UiLocale()
{
  return Settings::GetQSettings().value(QStringLiteral("bigpicture/lang"), 0).toInt() == 1 ?
             QLocale(QLocale::English) :
             QLocale();
}


// BIGPICTURE_PROF=1: time spent in named parts of a frame
struct ProfStage
{
  const char* name;
  QElapsedTimer t;
  explicit ProfStage(const char* n) : name(n)
  {
    if (Enabled())
      t.start();
  }
  static bool Enabled()
  {
    static const bool on = qEnvironmentVariableIsSet("BIGPICTURE_PROF");
    return on;
  }
  ~ProfStage()
  {
    if (!Enabled())
      return;
    static QHash<QString, qint64> sums;
    static QHash<QString, int> counts;
    const QString key = QString::fromLatin1(name);
    sums[key] += t.nsecsElapsed();
    if (++counts[key] >= 60)
    {
      fprintf(stderr, "STAGE %s %.2f ms\n", name, sums[key] / 60 / 1e6);
      sums[key] = 0;
      counts[key] = 0;
    }
  }
};

qreal EaseOut(qreal t)
{
  t = std::clamp<qreal>(t, 0, 1);
  return 1 - (1 - t) * (1 - t) * (1 - t);
}

qreal EaseInOut(qreal t)
{
  t = std::clamp<qreal>(t, 0, 1);
  return t < 0.5 ? 4 * t * t * t : 1 - std::pow(-2 * t + 2, 3) / 2;
}

// Deterministic pseudo-random in [0, 1) for the background effects.
qreal Hash01(int i, int salt)
{
  u32 x = static_cast<u32>(i) * 747796405u + static_cast<u32>(salt) * 2891336453u;
  x ^= x >> 16;
  x *= 0x7feb352du;
  x ^= x >> 15;
  x *= 0x846ca68bu;
  x ^= x >> 16;
  return (x & 0xFFFFFF) / static_cast<qreal>(0x1000000);
}

QPainterPath CubePath(qreal s)
{
  // Isometric cube outline centred on (0, 0), "size" s.
  const qreal h = s * 0.5;
  QPainterPath p;
  p.moveTo(0, -h);
  p.lineTo(h * 0.87, -h * 0.5);
  p.lineTo(h * 0.87, h * 0.5);
  p.lineTo(0, h);
  p.lineTo(-h * 0.87, h * 0.5);
  p.lineTo(-h * 0.87, -h * 0.5);
  p.closeSubpath();
  p.moveTo(0, 0);
  p.lineTo(h * 0.87, -h * 0.5);
  p.moveTo(0, 0);
  p.lineTo(-h * 0.87, -h * 0.5);
  p.moveTo(0, 0);
  p.lineTo(0, h);
  return p;
}

// Group codes as in BigPictureGroup(): GameCube groups as is, then 100 + Wii Remote group,
// 200 + Nunchuk group, 300 + Classic Controller group.
constexpr int SW(WiimoteEmu::WiimoteGroup g)
{
  return 100 + static_cast<int>(g);
}
constexpr int SN(WiimoteEmu::NunchukGroup g)
{
  return 200 + static_cast<int>(g);
}
constexpr int SC(WiimoteEmu::ClassicGroup g)
{
  return 300 + static_cast<int>(g);
}

using SetupStep = BigPictureWindow::WizardStep;

constexpr SetupStep SETUP_STEPS[] = {
    {int(PadGroup::Buttons), 0, "Appuie sur A", "Le gros bouton vert.", "A", -1, false},
    {int(PadGroup::Buttons), 1, "Appuie sur B", "Le petit bouton rouge, en bas à gauche de A.", "B", -1,
     false},
    {int(PadGroup::Buttons), 2, "Appuie sur X", "Le bouton à droite de A.", "X", -1, false},
    {int(PadGroup::Buttons), 3, "Appuie sur Y", "Le bouton au-dessus de A.", "Y", -1, false},
    {int(PadGroup::Buttons), 4, "Appuie sur Z", "Le bouton violet au-dessus de la gâchette R.", "Z",
     -1, false},
    {int(PadGroup::Buttons), 5, "Appuie sur START", "Le bouton au centre de la manette.",
     "Start-Pause", -1, false},
    {int(PadGroup::MainStick), 0, "Stick principal vers le haut", "Pousse-le à fond puis relâche.",
     "Control_Stick-U", 1, true},
    {int(PadGroup::MainStick), 3, "Stick principal vers la droite", "Pousse-le à fond puis relâche.",
     "Control_Stick-R", 2, true},
    {int(PadGroup::CStick), 0, "Stick C vers le haut", "Le petit stick jaune.", "C-Stick-U", 1, true},
    {int(PadGroup::CStick), 3, "Stick C vers la droite", "Le petit stick jaune.", "C-Stick-R", 2, true},
    {int(PadGroup::Triggers), 2, "Enfonce L à fond", "Jusqu'au clic.", "L", 0, false},
    {int(PadGroup::Triggers), 3, "Enfonce R à fond", "Jusqu'au clic.", "R", 1, false},
    {int(PadGroup::DPad), 0, "Croix : haut", "La croix directionnelle, sous le stick.", "D-Pad-U", -1,
     false},
    {int(PadGroup::DPad), 1, "Croix : bas", "La croix directionnelle, sous le stick.", "D-Pad-D", -1,
     false},
    {int(PadGroup::DPad), 2, "Croix : gauche", "La croix directionnelle, sous le stick.", "D-Pad-L",
     -1, false},
    {int(PadGroup::DPad), 3, "Croix : droite", "La croix directionnelle, sous le stick.", "D-Pad-R",
     -1, false},
};

using WGrp = WiimoteEmu::WiimoteGroup;
using NGrp = WiimoteEmu::NunchukGroup;
using CGrp = WiimoteEmu::ClassicGroup;

constexpr SetupStep WIIMOTE_STEPS[] = {
    {SW(WGrp::Buttons), 0, "Appuie sur A", "Le gros bouton rond de la Wiimote.", "Wii-A", -1, false},
    {SW(WGrp::Buttons), 1, "Appuie sur B", "La gâchette sous la Wiimote.", "Wii-B", -1, false},
    {SW(WGrp::Buttons), 2, "Appuie sur 1", "En bas de la Wiimote.", "Wii-1", -1, false},
    {SW(WGrp::Buttons), 3, "Appuie sur 2", "Tout en bas de la Wiimote.", "Wii-2", -1, false},
    {SW(WGrp::Buttons), 4, "Appuie sur −", "À gauche du bouton HOME.", "Wii-Minus", -1, false},
    {SW(WGrp::Buttons), 5, "Appuie sur +", "À droite du bouton HOME.", "Wii-Plus", -1, false},
    {SW(WGrp::Buttons), 6, "Appuie sur HOME", "Au centre de la Wiimote.", "Wii-Home", -1, false},
    {SW(WGrp::DPad), 0, "Croix : haut", "La croix en haut de la Wiimote.", "Wii-D-Pad-U", -1, false},
    {SW(WGrp::DPad), 1, "Croix : bas", "La croix en haut de la Wiimote.", "Wii-D-Pad-D", -1, false},
    {SW(WGrp::DPad), 2, "Croix : gauche", "La croix en haut de la Wiimote.", "Wii-D-Pad-L", -1,
     false},
    {SW(WGrp::DPad), 3, "Croix : droite", "La croix en haut de la Wiimote.", "Wii-D-Pad-R", -1,
     false},
    {SW(WGrp::Point), 0, "Pointeur vers le haut", "Le stick qui vise l'écran, à fond puis relâche.",
     "Wii-Control_Stick-U", 1, true},
    {SW(WGrp::Point), 3, "Pointeur vers la droite", "Le même stick, vers la droite.",
     "Wii-Control_Stick-R", 2, true},
    {SW(WGrp::Shake), 0, "Secouer la Wiimote", "Le bouton qui fera le geste de secouer.",
     "", 1, false, 2},
};

constexpr SetupStep NUNCHUK_STEPS[] = {
    {SN(NGrp::Buttons), 0, "Appuie sur C", "Le petit bouton rond du Nunchuk.", "Wii-C", -1, false},
    {SN(NGrp::Buttons), 1, "Appuie sur Z", "La grande gâchette du Nunchuk.", "Wii-Z", -1, false},
    {SN(NGrp::Stick), 0, "Stick du Nunchuk vers le haut", "Pousse-le à fond puis relâche.",
     "Wii-Control_Stick-U", 1, true},
    {SN(NGrp::Stick), 3, "Stick du Nunchuk vers la droite", "Pousse-le à fond puis relâche.",
     "Wii-Control_Stick-R", 2, true},
};

constexpr SetupStep CLASSIC_STEPS[] = {
    {SC(CGrp::Buttons), 0, "Appuie sur a", "À droite des quatre boutons.", "WCC-A", -1, false},
    {SC(CGrp::Buttons), 1, "Appuie sur b", "En bas des quatre boutons.", "WCC-B", -1, false},
    {SC(CGrp::Buttons), 2, "Appuie sur x", "En haut des quatre boutons.", "WCC-X", -1, false},
    {SC(CGrp::Buttons), 3, "Appuie sur y", "À gauche des quatre boutons.", "WCC-Y", -1, false},
    {SC(CGrp::Triggers), 2, "Enfonce L à fond", "La gâchette de gauche.", "WCC-L", 0, false},
    {SC(CGrp::Triggers), 3, "Enfonce R à fond", "La gâchette de droite.", "WCC-R", 1, false},
    {SC(CGrp::Buttons), 4, "Appuie sur ZL", "Le bouton à côté de L.", "WCC-ZL", -1, false},
    {SC(CGrp::Buttons), 5, "Appuie sur ZR", "Le bouton à côté de R.", "WCC-ZR", -1, false},
    {SC(CGrp::Buttons), 6, "Appuie sur −", "Au centre, à gauche de HOME.", "Wii-Minus", -1, false},
    {SC(CGrp::Buttons), 7, "Appuie sur +", "Au centre, à droite de HOME.", "Wii-Plus", -1, false},
    {SC(CGrp::Buttons), 8, "Appuie sur HOME", "Au centre de la manette.", "Wii-Home", -1, false},
    {SC(CGrp::LeftStick), 0, "Stick gauche vers le haut", "Pousse-le à fond puis relâche.",
     "Wii-Control_Stick-U", 1, true},
    {SC(CGrp::LeftStick), 3, "Stick gauche vers la droite", "Pousse-le à fond puis relâche.",
     "Wii-Control_Stick-R", 2, true},
    {SC(CGrp::RightStick), 0, "Stick droit vers le haut", "Pousse-le à fond puis relâche.",
     "Wii-Control_Stick-U", 1, true},
    {SC(CGrp::RightStick), 3, "Stick droit vers la droite", "Pousse-le à fond puis relâche.",
     "Wii-Control_Stick-R", 2, true},
    {SC(CGrp::DPad), 0, "Croix : haut", "La croix de la manette classique.", "Wii-D-Pad-U", -1,
     false},
    {SC(CGrp::DPad), 1, "Croix : bas", "La croix de la manette classique.", "Wii-D-Pad-D", -1,
     false},
    {SC(CGrp::DPad), 2, "Croix : gauche", "La croix de la manette classique.", "Wii-D-Pad-L", -1,
     false},
    {SC(CGrp::DPad), 3, "Croix : droite", "La croix de la manette classique.", "Wii-D-Pad-R", -1,
     false},
};
constexpr int SETUP_STEP_COUNT = static_cast<int>(std::size(SETUP_STEPS));

ControllerEmu::EmulatedController* PadController(int port)
{
  return Pad::GetConfig()->GetController(port);
}

// "`Left Y-`" -> "`Left Y+`"
std::string FlipAxis(std::string expr)
{
  for (size_t i = expr.size(); i-- > 0;)
  {
    if (expr[i] == '+' || expr[i] == '-')
    {
      expr[i] = expr[i] == '+' ? '-' : '+';
      break;
    }
  }
  return expr;
}

// The external frontend tried before this mode existed routed hotkeys through a DSU server
// ("DSUClient/1/GC"). Without that program, those hotkeys are dead: restore the defaults.
void CleanupLegacyFrontendConfig()
{
  namespace DSU = ciface::DualShockUDPClient::Settings;
  const std::string legacy_entry = "GC:127.0.0.1:26760;";
  std::string servers = Config::Get(DSU::SERVERS);
  if (const size_t pos = servers.find(legacy_entry); pos != std::string::npos)
  {
    servers.erase(pos, legacy_entry.size());
    Config::SetBase(DSU::SERVERS, servers);
    if (servers.empty())
      Config::SetBase(DSU::SERVERS_ENABLED, false);
  }

  auto* hotkeys = HotkeyManagerEmu::GetConfig()->GetController(0);
  if (hotkeys && hotkeys->GetDefaultDevice().source == "DSUClient")
  {
    const auto lock = ControllerEmu::EmulatedController::GetStateLock();
    hotkeys->LoadDefaults(g_controller_interface);
    hotkeys->UpdateReferences(g_controller_interface);
    HotkeyManagerEmu::GetConfig()->SaveConfig();
  }
}

QString RegionName(DiscIO::Region region)
{
  switch (region)
  {
  case DiscIO::Region::NTSC_J:
    return QCoreApplication::translate("BigPictureWindow", "Japon");
  case DiscIO::Region::NTSC_U:
    return QCoreApplication::translate("BigPictureWindow", "Amérique");
  case DiscIO::Region::PAL:
    return QCoreApplication::translate("BigPictureWindow", "Europe");
  case DiscIO::Region::NTSC_K:
    return QCoreApplication::translate("BigPictureWindow", "Corée");
  default:
    return QString();
  }
}

QString LastPlayedKey(const QString& path)
{
  return QStringLiteral("bigpicture/lastplayed/") + QString::number(qHash(path), 16);
}

// Pause menu entries
enum PauseItem
{
  PAUSE_RESUME,
  PAUSE_SAVE,
  PAUSE_LOAD,
  PAUSE_QUICK,
  PAUSE_CHEATS,
  PAUSE_SETTINGS,
  PAUSE_DISC,
  PAUSE_SCREENSHOT,
  PAUSE_QUIT,
};
}  // namespace

// Small click-through window used to show notifications over a running game.
class NotifierWidget final : public QWidget
{
public:
  explicit NotifierWidget(std::function<void(QPainter&)> paint)
      : QWidget(nullptr, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint |
                             Qt::WindowTransparentForInput | Qt::WindowDoesNotAcceptFocus),
        m_paint(std::move(paint))
  {
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_ShowWithoutActivating);
  }

protected:
  void paintEvent(QPaintEvent*) override
  {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    m_paint(painter);
  }

private:
  std::function<void(QPainter&)> m_paint;
};

// ================================================================== lifecycle

BigPictureWindow::BigPictureWindow(const GameListModel& model, QWidget* parent)
    : QWidget(parent), m_model(model)
{
  setWindowTitle(tr("Dolphin - Mode manette"));
  setWindowFlags(Qt::Window | Qt::FramelessWindowHint);
  setAttribute(Qt::WA_TranslucentBackground);  // the pause menu shows the game behind it
  setFocusPolicy(Qt::StrongFocus);
  setCursor(Qt::BlankCursor);
  setMouseTracking(true);
  m_cursor_timer = new QTimer(this);
  m_cursor_timer->setSingleShot(true);
  m_cursor_timer->setInterval(2500);
  connect(m_cursor_timer, &QTimer::timeout, this, [this] { setCursor(Qt::BlankCursor); });

  const QString res_dir =
      QString::fromStdString(File::GetSysDirectory() + "Resources/BigPicture/");

  // Button icons, pre-rendered from the original SVG files (see LICENSES.txt).
  const QDir icon_dir(res_dir + QStringLiteral("png"));
  for (const QString& file : icon_dir.entryList({QStringLiteral("*.png")}, QDir::Files))
  {
    QPixmap pixmap(icon_dir.filePath(file));
    if (!pixmap.isNull())
      m_icons.insert(QFileInfo(file).completeBaseName(), pixmap);
  }

  const auto load_font = [&](const QString& file) {
    const int id = QFontDatabase::addApplicationFont(res_dir + QStringLiteral("Fonts/") + file);
    const QStringList families =
        id >= 0 ? QFontDatabase::applicationFontFamilies(id) : QStringList{};
    return families.isEmpty() ? QStringLiteral("Segoe UI") : families.front();
  };
  m_display_family = load_font(QStringLiteral("SpaceGrotesk.ttf"));
  m_text_family = load_font(QStringLiteral("Inter.ttf"));
  m_logo_family = load_font(QStringLiteral("GameCube.ttf"));

  const QStringList favorites =
      Settings::GetQSettings().value(QStringLiteral("bigpicture/favorites")).toStringList();
  m_favorites = QSet<QString>(favorites.begin(), favorites.end());

  m_audio = std::make_unique<BigPictureAudio>();

  BigPictureSettingsHost host;
  host.configure_controller = [this](int port) {
    QTimer::singleShot(0, this, [this, port] { StartSetup(port); });
  };
  host.open_classic = [this] { QTimer::singleShot(0, this, [this] { emit ClassicRequested(); }); };
  host.remap_control = [this](int port, int group, int index, int mirror, bool flip,
                              const QString& prompt) {
    QTimer::singleShot(0, this, [=, this] { StartRemap(port, group, index, mirror, flip, prompt); });
  };
  host.calibrate_stick = [this](int port, int group) {
    QTimer::singleShot(0, this, [this, port, group] { StartCalibration(port, group); });
  };
  host.open_memory_cards = [this] { QTimer::singleShot(0, this, [this] { OpenMemcards(); }); };
  host.test_controller = [this](int port) {
    QTimer::singleShot(0, this, [this, port] {
      m_test_port = port;
      m_test_start_since = -1;
      m_mode_before_players = m_mode;
      BeginTransition(0);
      m_mode = Mode::PadTest;
    });
  };
  host.device_diagnostic = [this] {
    QTimer::singleShot(0, this, [this] {
      m_test_port = 0;
      m_test_start_since = -1;
      m_mode_before_players = m_mode;
      BeginTransition(0);
      m_mode = Mode::DeviceDiag;
    });
  };
  host.configure_wiimote = [this](int port) {
    QTimer::singleShot(0, this, [this, port] { StartWiiSetup(port); });
  };
  host.check_updates = [this] { QTimer::singleShot(0, this, [this] { CheckUpdates(false); }); };
  host.test_wiimote = [this](int port) {
    QTimer::singleShot(0, this, [this, port] {
      m_test_port = port;
      m_test_start_since = -1;
      m_mode_before_players = m_mode;
      BeginTransition(0);
      m_mode = Mode::WiiTest;
    });
  };
  host.sync_now = [this] { QTimer::singleShot(0, this, [this] { SyncSaves(true); }); };
  host.install_drivers = [this] {
    QTimer::singleShot(0, this, [this] {
      if (BigPictureDriver::DevicesNeedingDriver().empty())
      {
        Toast(tr("Branche la manette en USB : aucun pilote à installer"));
        return;
      }
      m_mode_before_driver = m_mode;
      InstallDrivers();
    });
  };
  host.notify = [this](const QString& text) { Toast(text); };
  host.interface_changed = [this] { ApplyPreferences(); };
  m_settings_host = host;
  {
    // A font of the user's own for the cross-bar interface (not shipped with Dolphin)
    QDirIterator fonts(QString::fromStdString(File::GetUserPath(D_USER_IDX)) +
                           QStringLiteral("BigPicture/Fonts"),
                       {QStringLiteral("*.ttf"), QStringLiteral("*.otf")}, QDir::Files);
    while (fonts.hasNext() && m_xmb_family.isEmpty())
    {
      const int id = QFontDatabase::addApplicationFont(fonts.next());
      const QStringList families = id >= 0 ? QFontDatabase::applicationFontFamilies(id) : QStringList();
      if (!families.isEmpty())
        m_xmb_family = families.first();
    }
  }
  ApplyBigPictureLanguage();
  m_settings = BuildBigPictureSettings(host);
  m_quick_settings = BuildBigPictureQuickSettings();

  // Controllers: automatic switching and hot plug
  m_device_timer = new QTimer(this);
  m_device_timer->setInterval(60);
  connect(m_device_timer, &QTimer::timeout, this, &BigPictureWindow::PollDevices);
  m_device_timer->start();
  connect(&Settings::Instance(), &Settings::DevicesChanged, this,
          &BigPictureWindow::OnDevicesChanged);
  for (const std::string& d : g_controller_interface.GetAllDeviceStrings())
    m_known_devices << QString::fromStdString(d);

  // Sleep of the PC / console: pause and save the game first
  BigPictureDisplay::InstallPowerNotifications([this](bool suspend) {
    if (suspend)
      OnSystemSuspend();
    else
      OnSystemResume();
  });
#ifdef HAVE_BIGPICTURE_DBUS
  QDBusConnection::systemBus().connect(
      QStringLiteral("org.freedesktop.login1"), QStringLiteral("/org/freedesktop/login1"),
      QStringLiteral("org.freedesktop.login1.Manager"), QStringLiteral("PrepareForSleep"), this,
      SLOT(OnPrepareForSleep(bool)));
  TakeSleepInhibitor();
#endif

  m_notifier = new NotifierWidget([this](QPainter& p) {
    const qreal a = std::min<qreal>(1, std::min(m_notify_t / 0.3, (3.0 - m_notify_t) / 0.25));
    const QRectF r = QRectF(m_notifier->rect()).adjusted(8, 8, -8, -8);
    p.setOpacity(std::clamp<qreal>(a, 0, 1));
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(SURFACE.red(), SURFACE.green(), SURFACE.blue(), 235));
    p.drawRoundedRect(r, r.height() / 2, r.height() / 2);
    p.setBrush(ACCENT);
    p.drawEllipse(QPointF(r.left() + r.height() / 2, r.center().y()), 7, 7);
    QFont font(m_text_family);
    font.setPixelSize(int(r.height() * 0.34));
    font.setWeight(QFont::DemiBold);
    p.setFont(font);
    p.setPen(TEXT);
    p.drawText(r.adjusted(r.height(), 0, -20, 0), Qt::AlignVCenter, m_notify_text);
  });

  m_clock.start();

  m_poll_timer = new QTimer(this);
  m_poll_timer->setInterval(POLL_INTERVAL_MS);
  connect(m_poll_timer, &QTimer::timeout, this, &BigPictureWindow::PollController);

  m_game_timer = new QTimer(this);
  m_game_timer->setInterval(30);
  connect(m_game_timer, &QTimer::timeout, this, &BigPictureWindow::PollInGame);

  m_anim_timer = new QTimer(this);
  m_anim_timer->setInterval(16);
  m_anim_timer->setTimerType(Qt::PreciseTimer);
  connect(m_anim_timer, &QTimer::timeout, this, &BigPictureWindow::Tick);

  m_setup_timer = new QTimer(this);
  m_setup_timer->setInterval(10);
  connect(m_setup_timer, &QTimer::timeout, this, &BigPictureWindow::UpdateSetup);

  // Devices are enumerated asynchronously at startup: check a bit later whether port 1 works.
  m_setup_check_timer = new QTimer(this);
  m_setup_check_timer->setSingleShot(true);
  m_setup_check_timer->setInterval(2500);
  connect(m_setup_check_timer, &QTimer::timeout, this, [this] {
    if (m_active && isVisible() && m_mode == Mode::Library && NeedsSetup())
      StartSetup(0);
  });

  m_rebuild_timer = new QTimer(this);
  m_rebuild_timer->setSingleShot(true);
  m_rebuild_timer->setInterval(150);
  connect(m_rebuild_timer, &QTimer::timeout, this, &BigPictureWindow::RebuildList);

  connect(&m_model, &QAbstractItemModel::rowsInserted, this, &BigPictureWindow::ScheduleRebuild);
  connect(&m_model, &QAbstractItemModel::rowsRemoved, this, &BigPictureWindow::ScheduleRebuild);
  connect(&m_model, &QAbstractItemModel::modelReset, this, &BigPictureWindow::ScheduleRebuild);
  connect(&m_model, &QAbstractItemModel::dataChanged, this, [this] {
    // Covers are often downloaded after the game was added to the list.
    m_cover_cache.clear();
    m_banner_cache.clear();
    m_ambient_cache.clear();
    ScheduleRebuild();
  });

  ApplyPreferences();
  RebuildList();
}

BigPictureWindow::~BigPictureWindow()
{
  BigPictureDisplay::RestoreHdr();
  delete m_notifier;
}

void BigPictureWindow::ApplyTheme()
{
  const Palette pal = PaletteFor(Prefs::GetTheme());
  BG = pal.bg;
  SURFACE = pal.surface;
  SURFACE_DEEP = pal.deep;
  RAISED = pal.raised;
  LINE = pal.line;
  TEXT = pal.text;
  TEXT_SOFT = pal.soft;
  TEXT_DIM = pal.dim;
  ACCENT = pal.accent;
  ACCENT_SOFT = pal.accent_soft;
  if (Prefs::GetTheme() == Prefs::Theme::GameColor && m_ambient.isValid())
  {
    // Accent follows the selected game's cover colour.
    ACCENT = m_ambient;
    ACCENT_SOFT = m_ambient.lighter(150);
  }
}

void BigPictureWindow::ApplyPreferences()
{
  if (const bool xmb = Prefs::XmbLayout(); xmb != m_xmb)
  {
    // The other interface, from where we are (normally the settings)
    const bool in_settings =
        m_mode == Mode::Library && (m_xmb ? m_xmb_settings : m_section == Section::Settings);
    m_xmb = xmb;
    m_rail_focus = false;
    m_hero_focus = false;
    m_filter_focus = false;
    m_xmb_options = false;
    if (xmb)
    {
      m_xmb_settings = in_settings;
      m_section = Section::Home;
      if (!in_settings)
        XmbApplyColumn();
    }
    else
    {
      m_xmb_settings = false;
      m_filter = 0;
      m_section = in_settings ? Section::Settings : Section::Home;
      m_tab = in_settings ? Tab::Settings : Tab::Recent;
      m_rail_y = -1;
      ApplyTab();
    }
  }
  if (ApplyBigPictureLanguage())
  {
    // Every label of the settings was built in the other language: build them again, once
    // the setting that is being changed has finished its work.
    QTimer::singleShot(0, this, [this] {
      m_settings = BuildBigPictureSettings(m_settings_host);
      m_quick_settings = BuildBigPictureQuickSettings();
      m_settings_cat = std::clamp(m_settings_cat, 0, std::max(0, int(m_settings.size()) - 1));
      update();
    });
  }
  m_view = Prefs::GetView();
  m_effect = Prefs::GetEffect();
  m_transition = Prefs::GetTransition();
  ApplyTheme();
  m_audio->SetVolumes(Prefs::MusicEnabled() ? Prefs::MusicVolume() / 100.0f : 0.0f,
                      Prefs::SfxVolume() / 100.0f);
  update();
}

void BigPictureWindow::Open()
{
  setCursor(Qt::BlankCursor);  // shown again as soon as the mouse moves
  QTimer::singleShot(1200, this, [this] {
    if (m_active && Core::IsUninitialized(Core::System::GetInstance()))
      SyncSaves(false);
  });
  // The controller mode's CRT shaders were removed: don't leave Dolphin pointing at them.
  if (Config::Get(Config::GFX_ENHANCE_POST_SHADER).rfind("crt_manette", 0) == 0)
    Config::SetBaseOrCurrent(Config::GFX_ENHANCE_POST_SHADER, std::string());
  m_resume_known.clear();
  m_resume_shot_path.clear();
  m_hd_known.clear();
  {
    // Shaders (once): compiled before the game starts, behind the gauge of the loading
    // screen, instead of in the middle of the game; background compilation on every core
    // the PC can spare instead of a single one.
    QSettings& qs = Settings::GetQSettings();
    if (!qs.value(QStringLiteral("bigpicture/shaders_v2"), false).toBool())
    {
      qs.setValue(QStringLiteral("bigpicture/shaders_v2"), true);
      Config::SetBaseOrCurrent(Config::GFX_WAIT_FOR_SHADERS_BEFORE_STARTING, true);
      Config::SetBaseOrCurrent(Config::GFX_SHADER_COMPILER_THREADS, -1);
      Config::SetBaseOrCurrent(Config::GFX_SHADER_PRECOMPILER_THREADS, -1);
    }
  }
  static bool s_cleaned_up = false;
  if (!s_cleaned_up)
  {
    s_cleaned_up = true;
    CleanupLegacyFrontendConfig();
  }
  m_active = true;
  m_game_timer->stop();
  // Ignore buttons that are still held (e.g. the one used to quit the game).
  m_prev_held = ~0u;
  m_last_tick = m_clock.elapsed();

  QTimer::singleShot(1500, this, [this] { CheckDrivers(); });

  static bool s_checked_updates = false;
  if (!s_checked_updates && Prefs::CheckUpdatesOnStart())
  {
    s_checked_updates = true;
    QTimer::singleShot(6000, this, [this] { CheckUpdates(true); });
  }

  if (!m_intro_done && Prefs::IntroEnabled())
  {
    m_mode = Mode::Intro;
    m_intro_t = 0;
    QTimer::singleShot(250, this, [this] { m_audio->Play(Sound::Startup); });
  }
  else
  {
    m_intro_done = true;
    m_mode = Mode::Library;
    m_overlay_t = 0;
    m_trans_t = 1;
    m_audio->StartMusic();
    m_setup_check_timer->start();
  }

  showFullScreen();
  raise();
  activateWindow();
  setFocus();
  m_poll_timer->start();
  m_anim_timer->start();
}

void BigPictureWindow::Suspend()
{
  if (m_mode == Mode::Setup)
    FinishSetup(false);
  m_poll_timer->stop();
  m_anim_timer->stop();
  m_audio->StopMusic();
  hide();
}

void BigPictureWindow::Close()
{
  m_active = false;
  m_game_timer->stop();
  Suspend();
}

void BigPictureWindow::OnEmulationStateChanged(Core::State state)
{
  if (!m_active)
    return;

  switch (state)
  {
  case Core::State::Starting:
    if (m_mode == Mode::Launching)
      break;  // keep the loading screen until the first frames
    [[fallthrough]];
  case Core::State::Running:
    if (m_mode == Mode::Closing)
      break;  // the game is being stopped behind the black veil
    if (m_mode == Mode::Launching && m_cancelling)
      break;  // cancelled: it stops right away
    if (m_mode == Mode::Launching)
    {
      // Reveal the game smoothly: the menu fades away over the running game.
      m_mode = Mode::FadingOut;
      m_fade_out = 0;
      m_home_was_down = true;
      break;
    }
    if (m_mode == Mode::FadingOut)
      break;
    if (m_mode == Mode::Pause)
    {
      // Resumed from elsewhere (hotkey, menu): close the pause menu.
      m_mode = Mode::InGame;
      Suspend();
    }
    else if (m_mode != Mode::InGame)
    {
      m_mode = Mode::InGame;
      Suspend();
    }
    m_home_was_down = true;
    m_game_timer->start();
    break;
  case Core::State::Paused:
    break;
  case Core::State::Uninitialized:
    m_game_timer->stop();
    m_cancelling = false;
    VideoCommon::LoadingProgress::Clear();
    BigPictureDisplay::RestoreHdr();
    if (m_mode == Mode::InGame || m_mode == Mode::Pause || m_mode == Mode::Launching ||
        m_mode == Mode::FadingOut || m_mode == Mode::Closing)
    {
      m_pause_settings = false;
      QTimer::singleShot(0, this, [this] {
        if (m_active)
        {
          setWindowOpacity(1.0);
          Open();
          m_fade_in = 0;  // fade in from black: no flash of the desktop
        }
      });
    }
    break;
  default:
    break;
  }
}

void BigPictureWindow::ScheduleRebuild()
{
  m_rebuild_timer->start();
}

void BigPictureWindow::RebuildList()
{
  m_all.clear();
  std::map<std::string, size_t> first_disc;  // game ID -> entry index

  const int title_column = static_cast<int>(GameListModel::Column::Title);
  const int rows = m_model.rowCount(QModelIndex());
  std::vector<int> later_discs;

  const auto make_entry = [&](int row, std::shared_ptr<const UICommon::GameFile> game) {
    Entry entry;
    entry.game = std::move(game);
    entry.path = QString::fromStdString(entry.game->GetFilePath());
    entry.discs << entry.path;
    entry.title = m_model.data(m_model.index(row, title_column), Qt::DisplayRole).toString();
    if (entry.title.isEmpty())
      entry.title = QString::fromStdString(entry.game->GetFileName());
    return entry;
  };

  for (int row = 0; row < rows; ++row)
  {
    if (!m_model.ShouldDisplayGameListItem(row))
      continue;
    auto game = m_model.GetGameFile(row);
    if (!game)
      continue;
    if (game->GetDiscNumber() > 0)
    {
      later_discs.push_back(row);
      continue;
    }
    if (!game->GetGameID().empty())
      first_disc.emplace(game->GetGameID(), m_all.size());
    m_all.push_back(make_entry(row, game));
  }

  // Multi-disc games: a single entry, Dolphin finds the other disc when booting.
  for (int row : later_discs)
  {
    auto game = m_model.GetGameFile(row);
    const auto it = first_disc.find(game->GetGameID());
    if (it != first_disc.end())
      m_all[it->second].discs << QString::fromStdString(game->GetFilePath());
    else
      m_all.push_back(make_entry(row, game));
  }

  std::sort(m_all.begin(), m_all.end(), [](const Entry& a, const Entry& b) {
    return QString::localeAwareCompare(a.title, b.title) < 0;
  });

  ApplyTab();
}

void BigPictureWindow::ApplyTab()
{
  QString selected_path;
  if (const Entry* sel = Selected())
    selected_path = sel->path;

  m_entries.clear();
  const QSettings& settings = Settings::GetQSettings();
  switch (m_tab)
  {
  case Tab::All:
    if (m_filter == 0 || m_section != Section::Library)
    {
      m_entries = m_all;
    }
    else
    {
      for (const Entry& e : m_all)
      {
        if (IsWii(*e.game) == (m_filter == 2))
          m_entries.push_back(e);
      }
    }
    break;
  case Tab::Favorites:
    for (const Entry& e : m_all)
    {
      if (m_favorites.contains(e.path))
        m_entries.push_back(e);
    }
    break;
  case Tab::Recent:
  {
    if (!m_xmb && settings.value(QStringLiteral("bigpicture/sort_home"), 1).toInt() != 1)
    {
      // Home sorted by name or by time played: every game
      m_entries = m_all;
      m_home_all = false;
      break;
    }
    std::vector<std::pair<qint64, Entry>> recent;
    for (const Entry& e : m_all)
    {
      const qint64 when = settings.value(LastPlayedKey(e.path), 0).toLongLong();
      if (when > 0)
        recent.emplace_back(when, e);
    }
    std::sort(recent.begin(), recent.end(),
              [](const auto& a, const auto& b) { return a.first > b.first; });
    for (auto& [when, e] : recent)
      m_entries.push_back(std::move(e));
    // Home: the games played, most recent first, then the others
    m_home_all = m_entries.empty();
    if (!m_xmb)
    {
      QSet<QString> seen;
      for (const Entry& e : m_entries)
        seen.insert(e.path);
      for (const Entry& e : m_all)
      {
        if (!seen.contains(e.path))
          m_entries.push_back(e);
      }
    }
    break;
  }
  case Tab::Settings:
    break;
  }

  // Sorting (not the "Recent" tab, which is already by date)
  const int sort = m_tab == Tab::Recent && m_xmb ?
                       0 :
                   m_tab == Tab::Recent ?
                       (settings.value(QStringLiteral("bigpicture/sort_home"), 1).toInt() == 2 ? 2 : 0) :
                       settings.value(QStringLiteral("bigpicture/sort"), 0).toInt();
  if (sort != 0)
  {
    static TimePlayed s_played;
    s_played.Reload();
    std::map<QString, qint64> key;
    for (const Entry& e : m_entries)
    {
      key[e.path] = sort == 1 ?
                        settings.value(LastPlayedKey(e.path), 0).toLongLong() :
                        std::chrono::duration_cast<std::chrono::seconds>(
                            s_played.GetTimePlayed(e.game->GetGameID()))
                            .count();
    }
    std::stable_sort(m_entries.begin(), m_entries.end(), [&key](const Entry& a, const Entry& b) {
      return key[a.path] > key[b.path];
    });
  }

  m_selected = 0;
  for (size_t i = 0; i < m_entries.size(); ++i)
  {
    if (m_entries[i].path == selected_path)
      m_selected = static_cast<int>(i);
  }
  m_focus.assign(m_entries.size(), 0.0);
  if (!m_focus.empty())
    m_focus[m_selected] = 1.0;
  m_scroll = std::max(0, m_selected - 2) * 248.0;
  m_row_first = std::max(0, m_selected - 3);
  m_row_scroll = m_row_first;
  m_grid_first = std::max(0, m_selected / 6 - 1);
  m_grid_scroll = m_grid_first;
  if (m_entries.empty() && m_section == Section::Library && !m_xmb)
    m_filter_focus = true;
  else if (m_entries.empty())
    m_filter_focus = false;
  m_list_scroll = std::max(0, m_selected - 3);
  m_hero_t = 0;
  update();
}

const BigPictureWindow::Entry* BigPictureWindow::Selected() const
{
  if (m_selected < 0 || m_selected >= static_cast<int>(m_entries.size()))
    return nullptr;
  return &m_entries[m_selected];
}

void BigPictureWindow::SetSelected(int index)
{
  const int count = static_cast<int>(m_entries.size());
  index = std::clamp(index, 0, std::max(0, count - 1));
  if (index == m_selected || count == 0)
    return;
  m_selected = index;
  m_hero_t = 0;
  m_audio->Play(Sound::Move);
}

void BigPictureWindow::Toast(const QString& text)
{
  m_toast = text;
  m_toast_t = 2.6;
}

void BigPictureWindow::SetMode(Mode mode)
{
  if (mode == Mode::Menu || mode == Mode::ConfirmQuit || mode == Mode::Pause)
    m_overlay_t = 0;
  m_mode = mode;
}

// ================================================================== input

void BigPictureWindow::PollController()
{
  // While a game loads, the game window may have the focus: B still cancels.
  if (!m_active || !isVisible() || (!isActiveWindow() && m_mode != Mode::Launching))
    return;
  if (m_mode == Mode::Setup || m_mode == Mode::InGame || m_mode == Mode::Remap ||
      m_mode == Mode::FadingOut || m_mode == Mode::Closing)
    return;
  if (m_mode == Mode::PadTest || m_mode == Mode::WiiTest || m_mode == Mode::DeviceDiag)
  {
    // Every button is being tested: hold START for one second to leave.
    const GCPadStatus st = Pad::GetStatus(m_test_port);
    const qint64 t = m_clock.elapsed();
    if (st.button & PAD_BUTTON_START)
    {
      if (m_test_start_since < 0)
        m_test_start_since = t;
      else if (t - m_test_start_since > 1000)
      {
        m_test_start_since = -1;
        m_audio->Play(Sound::Back);
        BeginTransition(-1);
        m_mode = m_mode_before_players;
        m_prev_held = ~0u;
      }
    }
    else
    {
      // A short press on START turns the Wii Remote (sideways / standing)
      if (m_mode == Mode::WiiTest && m_test_start_since >= 0 && t - m_test_start_since < 400 &&
          BigPictureWiiExtension(m_test_port) != 2)
      {
        BigPictureSetWiiSideways(m_test_port, !BigPictureWiiSideways(m_test_port));
        m_audio->Play(Sound::Toggle);
      }
      m_test_start_since = -1;
    }
    return;
  }

  const GCPadStatus pad = Pad::GetStatus(0);

  u32 held = 0;
  const int x = static_cast<int>(pad.stickX) - GCPadStatus::MAIN_STICK_CENTER_X;
  const int y = static_cast<int>(pad.stickY) - GCPadStatus::MAIN_STICK_CENTER_Y;
  if ((pad.button & PAD_BUTTON_UP) || y > STICK_THRESHOLD)
    held |= Bit(int(Action::Up));
  if ((pad.button & PAD_BUTTON_DOWN) || y < -STICK_THRESHOLD)
    held |= Bit(int(Action::Down));
  if ((pad.button & PAD_BUTTON_LEFT) || x < -STICK_THRESHOLD)
    held |= Bit(int(Action::Left));
  if ((pad.button & PAD_BUTTON_RIGHT) || x > STICK_THRESHOLD)
    held |= Bit(int(Action::Right));
  if (pad.button & PAD_BUTTON_A)
    held |= Bit(int(Action::Accept));
  if (pad.button & PAD_BUTTON_B)
    held |= Bit(int(Action::Back));
  if (pad.button & PAD_BUTTON_START)
    held |= Bit(int(Action::Menu));
  if ((pad.button & PAD_TRIGGER_L) || pad.triggerLeft > 200)
    held |= Bit(int(Action::PageUp));
  if ((pad.button & PAD_TRIGGER_R) || pad.triggerRight > 200)
    held |= Bit(int(Action::PageDown));
  if (pad.button & PAD_BUTTON_Y)
    held |= Bit(int(Action::Favorite));
  if (pad.button & PAD_BUTTON_X)
    held |= Bit(int(Action::Options));
  if (pad.button & PAD_TRIGGER_Z)
    held |= Bit(int(Action::Sort));

  // In the menus, A / B / X / Y follow the letters printed on the controller: in a game they
  // keep the GameCube layout (by position), but on a Nintendo-layout pad (Pro, Joy-Con,
  // 8BitDo in Switch mode) the letters sit elsewhere than on an Xbox pad.
  if (auto* port0 = PadController(0))
  {
    const std::string dev_str = port0->GetDefaultDevice().ToString();
    std::string lower = dev_str;
    std::transform(lower.begin(), lower.end(), lower.begin(),
                   [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    const auto has = [&lower](const char* w) { return lower.find(w) != std::string::npos; };
    const auto device = g_controller_interface.FindDevice(port0->GetDefaultDevice());
    if (device && !has("gamecube"))
    {
      const auto down = [&device](const char* name) {
        const auto* in = device->FindInput(name);
        return in && in->GetState() > 0.5;
      };
      bool a = false, b = false, xb = false, yb = false, found = false;
      if (device->FindInput("Button A") && device->FindInput("Button B"))
      {
        // Named by their letters (XInput)
        a = down("Button A"), b = down("Button B"), xb = down("Button X"), yb = down("Button Y");
        found = true;
      }
      else if (device->FindInput("Button S") && device->FindInput("Button E"))
      {
        // Named by position (SDL, Switch 2): which letters sit where depends on the pad
        const bool nintendo = has("switch") || has("pro controller") || has("joy-con") ||
                              lower.rfind("switch2/", 0) == 0;
        const bool s_ = down("Button S"), e_ = down("Button E"), w_ = down("Button W"),
                   n_ = down("Button N");
        a = nintendo ? e_ : s_;
        b = nintendo ? s_ : e_;
        xb = nintendo ? n_ : w_;
        yb = nintendo ? w_ : n_;
        found = true;
      }
      if (found)
      {
        held &= ~(Bit(int(Action::Accept)) | Bit(int(Action::Back)) |
                  Bit(int(Action::Options)) | Bit(int(Action::Favorite)));
        if (a)
          held |= Bit(int(Action::Accept));
        if (b)
          held |= Bit(int(Action::Back));
        if (xb)
          held |= Bit(int(Action::Options));
        if (yb)
          held |= Bit(int(Action::Favorite));
      }
    }
  }

  // Option: A/B and X/Y swapped in the menus only (never in a game)
  if (m_swap_menu_buttons)
  {
    const auto swap = [&held](Action p, Action q) {
      const bool hp = held & Bit(int(p)), hq = held & Bit(int(q));
      held &= ~(Bit(int(p)) | Bit(int(q)));
      if (hp)
        held |= Bit(int(q));
      if (hq)
        held |= Bit(int(p));
    };
    swap(Action::Accept, Action::Back);
    swap(Action::Options, Action::Favorite);
  }

  const qint64 now = m_clock.elapsed();

  // C-stick in the library: jump by letter (or by 10 games when not sorted by name)
  if (m_mode == Mode::Library && !m_entries.empty() && !m_filter_focus && !m_xmb_settings &&
      !m_xmb_options && (!m_xmb || m_xmb_col >= 5) &&
      (m_section == Section::Home || m_section == Section::Library ||
       m_section == Section::Favorites))
  {
    const int cx = static_cast<int>(pad.substickX) - GCPadStatus::C_STICK_CENTER_X;
    const int cy = static_cast<int>(pad.substickY) - GCPadStatus::C_STICK_CENTER_Y;
    const bool list = m_view == Prefs::View::List && m_section != Section::Home;
    const int v = m_xmb || m_section != Section::Home || list ? -cy : cx;  // grid, list: down = forward
    const int dir = v > STICK_THRESHOLD ? 1 : v < -STICK_THRESHOLD ? -1 : 0;
    if (dir != 0 && (m_jump_dir != dir || now - m_jump_last > 260))
    {
      m_jump_dir = dir;
      m_jump_last = now;
      JumpLetter(dir);
    }
    else if (dir == 0)
    {
      m_jump_dir = 0;
    }
  }

  for (int a = 0; a < int(Action::Count); ++a)
  {
    const bool is_held = held & Bit(a);
    const bool was_held = m_prev_held & Bit(a);
    if (is_held && !was_held)
    {
      m_held_since[a] = m_last_repeat[a] = now;
      Press(static_cast<Action>(a));
    }
    else if (is_held && was_held && a <= int(Action::Right))
    {
      // Held longer, it speeds up: 85 ms, then 40 ms after 1.2 s, 20 ms after 2.5 s
      const qint64 held_for = now - m_held_since[a];
      const qint64 rate = held_for > 2500 ? 20 : held_for > 1200 ? 40 : REPEAT_RATE_MS;
      if (held_for > REPEAT_DELAY_MS && now - m_last_repeat[a] > rate)
      {
        m_last_repeat[a] = now;
        Press(static_cast<Action>(a));
      }
    }
  }
  m_prev_held = held;
}

// While a game runs: the Home button (or START + Z) opens the pause menu.
void BigPictureWindow::PollInGame()
{
  if (!m_active || m_mode != Mode::InGame)
    return;
  auto& system = Core::System::GetInstance();
  if (Core::GetState(system) != Core::State::Running)
    return;

  // Which button opens our menu (SteamOS keeps Guide for its own menu)
  int choice = Settings::GetQSettings().value(QStringLiteral("bigpicture/menu_button"), 0).toInt();
  std::shared_ptr<ciface::Core::Device> device;
  {
    ControllerEmu::EmulatedController* ctrl =
        system.IsWii() ? Wiimote::GetConfig()->GetController(0) : PadController(0);
    if (ctrl)
      device = g_controller_interface.FindDevice(ctrl->GetDefaultDevice());
  }
  const auto down = [&device](const char* name) {
    if (!device)
      return false;
    const auto* input = device->FindInput(name);
    return input && input->GetState() > 0.5;
  };
  bool held_button = false;  // a button that games also use: hold it in Wii games
  if (choice == 0 || choice == 1)
    held_button |= down("Guide") || down("Home");
#ifndef _WIN32
  if (choice == 0)
    held_button |= down("Back");
#endif
  if (choice == 2)
    held_button |= down("Back");
  if (choice == 3)
    held_button |= down("Thumb L") && down("Thumb R");
  const GCPadStatus status = Pad::GetStatus(0);
  const bool combo = (choice == 0 || choice == 4) && (status.button & PAD_BUTTON_START) &&
                     (status.button & PAD_TRIGGER_Z);

  if (system.IsWii())
  {
    // The Wii has its own HOME menu: a short press goes to the game, hold to open ours.
    const qint64 now = m_clock.elapsed();
    if (held_button && m_home_down_since < 0)
      m_home_down_since = now;
    if (!held_button)
      m_home_down_since = -1;
    const bool held = m_home_down_since >= 0 && now - m_home_down_since > 700;
    if ((held || combo) && !m_home_was_down)
    {
      m_home_was_down = true;
      OpenPause();
      return;
    }
    m_home_was_down = held || combo;
    return;
  }
  const bool open = held_button || combo;
  if (open && !m_home_was_down)
    OpenPause();
  m_home_was_down = open;
}

bool BigPictureWindow::QuitFromHotkey()
{
  if (!m_active || m_mode != Mode::InGame ||
      Core::IsUninitialized(Core::System::GetInstance()))
    return false;
  // Same path as "Quitter le jeu": a picture and a resume point first, then the fade out.
  OpenPause();
  QTimer::singleShot(450, this, [this] {
    if (m_mode == Mode::Pause)
      QuitGame();
  });
  return true;
}

void BigPictureWindow::QuitGame()
{
  m_audio->Play(Sound::Back);
  SaveResume();
  Config::SetCurrent(Config::MAIN_CONFIRM_ON_STOP, false);
  // Fade to black over the paused game, then stop: the menu comes back from black.
  m_mode = Mode::Closing;
  m_close_t = 0;
  m_stop_sent = false;
}

void BigPictureWindow::keyPressEvent(QKeyEvent* event)
{
  if (m_mode == Mode::Setup)
  {
    if (event->key() == Qt::Key_Escape && !event->isAutoRepeat())
      FinishSetup(false);
    return;
  }
  if (m_mode == Mode::Remap)
  {
    if (event->key() == Qt::Key_Escape && !event->isAutoRepeat())
      FinishRemap(false);
    return;
  }
  if (event->key() == Qt::Key_F9 && m_mode == Mode::Library && Selected() &&
      qEnvironmentVariableIsSet("BIGPICTURE_PROF"))
  {
    // (development) the quick menu without a game, to look at its drawing
    m_running_entry = *Selected();
    m_mode = Mode::Pause;
    m_overlay_t = 0;
    m_pause_index = 0;
    m_pause_settings = false;
    return;
  }
  if (m_mode == Mode::DeviceDiag && (event->key() == Qt::Key_Left || event->key() == Qt::Key_Right))
  {
    m_diag_index += event->key() == Qt::Key_Right ? 1 : -1;
    update();
    return;
  }
  if (m_mode == Mode::PadTest || m_mode == Mode::WiiTest || m_mode == Mode::DeviceDiag)
  {
    if (event->key() == Qt::Key_Escape && !event->isAutoRepeat())
    {
      BeginTransition(-1);
      m_mode = m_mode_before_players;
    }
    return;
  }
  const bool repeat = event->isAutoRepeat();
  const auto once = [&](Action a) {
    if (!repeat)
      Press(a);
  };
  switch (event->key())
  {
  case Qt::Key_Up:
    Press(Action::Up);
    break;
  case Qt::Key_Down:
    Press(Action::Down);
    break;
  case Qt::Key_Left:
    Press(Action::Left);
    break;
  case Qt::Key_Right:
    Press(Action::Right);
    break;
  case Qt::Key_Return:
  case Qt::Key_Enter:
  case Qt::Key_Space:
    once(Action::Accept);
    break;
  case Qt::Key_Escape:
  case Qt::Key_Backspace:
    once(Action::Back);
    break;
  case Qt::Key_Tab:
  case Qt::Key_F1:
    once(Action::Menu);
    break;
  case Qt::Key_PageUp:
  case Qt::Key_Q:
    once(Action::PageUp);
    break;
  case Qt::Key_PageDown:
  case Qt::Key_E:
    once(Action::PageDown);
    break;
  case Qt::Key_F:
    once(Action::Favorite);
    break;
  case Qt::Key_S:
    once(Action::Sort);
    break;
  case Qt::Key_O:
  case Qt::Key_X:
    once(Action::Options);
    break;
  default:
    QWidget::keyPressEvent(event);
  }
}

void BigPictureWindow::Press(Action action)
{
  if (m_mode == Mode::Intro)
  {
    // Any button skips the intro.
    if (action == Action::Accept || action == Action::Back || action == Action::Menu)
      m_intro_t = std::max<qreal>(m_intro_t, 0.92);
    return;
  }
  HandleAction(action);
  update();
}

void BigPictureWindow::ToggleFavorite()
{
  const Entry* sel = Selected();
  if (!sel)
    return;
  const bool added = !m_favorites.contains(sel->path);
  if (added)
    m_favorites.insert(sel->path);
  else
    m_favorites.remove(sel->path);
  Settings::GetQSettings().setValue(QStringLiteral("bigpicture/favorites"),
                                    QStringList(m_favorites.begin(), m_favorites.end()));
  m_audio->Play(Sound::Toggle);
  Toast(added ? tr("Ajouté aux favoris") : tr("Retiré des favoris"));
  if (m_tab == Tab::Favorites)
    ApplyTab();
}

void BigPictureWindow::HandleAction(Action action)
{
  // The side bar: Left from the first column, or B, gives it the focus; Up / Down move in it
  // (the sections, then "classic interface" and "quit"); B there offers to quit.
  const bool rail_mode = !m_xmb && (m_mode == Mode::Library || m_mode == Mode::Stats ||
                                    (m_mode == Mode::Gallery && !m_shot_view));
  if (!rail_mode && m_mode != Mode::ConfirmQuit && m_mode != Mode::Menu)
    m_rail_focus = false;
  if (m_rail_focus && rail_mode)
  {
    const int sections = static_cast<int>(Section::Count);
    switch (action)
    {
    case Action::Up:
    case Action::Down:
    {
      const int next = std::clamp(m_rail_index + (action == Action::Down ? 1 : -1), 0, sections + 1);
      if (next == m_rail_index)
        return;
      m_rail_index = next;
      if (next < sections && next != static_cast<int>(m_section))
      {
        m_mode = Mode::Library;
        GoSection(static_cast<Section>(next), action == Action::Down ? 1 : -1);
        m_rail_focus = true;
      }
      else
      {
        m_audio->Play(Sound::Move);
      }
      return;
    }
    case Action::Right:
    case Action::Accept:
      if (m_rail_index == sections && action == Action::Accept)
      {
        m_audio->Play(Sound::Confirm);
        emit ClassicRequested();
        return;
      }
      if (m_rail_index == sections + 1 && action == Action::Accept)
      {
        m_audio->Play(Sound::Confirm);
        SetMode(Mode::ConfirmQuit);
        return;
      }
      m_rail_focus = false;
      m_audio->Play(Sound::Move);
      return;
    case Action::Back:
      m_audio->Play(Sound::Back);
      SetMode(Mode::ConfirmQuit);
      return;
    case Action::Menu:
    case Action::PageUp:
    case Action::PageDown:
      m_rail_focus = false;
      break;
    default:
      return;
    }
  }
  else if (action == Action::Left && rail_mode && CanEnterRail())
  {
    FocusRail();
    return;
  }
  // Captures and statistics are sections of the side bar: L / R still change section there.
  if ((action == Action::PageUp || action == Action::PageDown) && !m_xmb &&
      (m_mode == Mode::Stats || (m_mode == Mode::Gallery && !m_shot_view)))
  {
    m_mode = Mode::Library;
    StepSection(action == Action::PageDown ? 1 : -1);
    return;
  }
  switch (m_mode)
  {
  case Mode::Launching:
    if (action == Action::Back)
      CancelLaunch();
    break;
  case Mode::Library:
    if (m_xmb && !m_xmb_settings)
      HandleXmb(action);
    else if (m_xmb && action == Action::Back && m_settings_in_items)
      XmbReturn();  // straight back to the bar, without a stop on the list of categories
    else if (m_tab == Tab::Settings)
      HandleSettings(action);
    else
      HandleLibrary(action);
    break;
  case Mode::Menu:
    HandleMenu(action);
    break;
  case Mode::GameSettings:
    HandleSettings(action);
    break;
  case Mode::Memcard:
    HandleMemcard(action);
    break;
  case Mode::WiiSaves:
    HandleWiiSaves(action);
    break;
  case Mode::Gallery:
    HandleGallery(action);
    break;
  case Mode::Stats:
    HandleStats(action);
    break;
  case Mode::WiiPair:
    HandleWiiPair(action);
    break;
  case Mode::Players:
    if (action == Action::Back || action == Action::Menu)
    {
      m_audio->Play(Sound::Back);
      BeginTransition(-1);
      SaveBigPictureSettings();
      m_mode = m_mode_before_players;
    }
    else if (action == Action::Options)
    {
      // Back to a single player: ports 2-4 off.
      for (int port = 1; port < 4; ++port)
        Config::SetBaseOrCurrent(Config::GetInfoForSIDevice(port),
                                 SerialInterface::SIDEVICE_NONE);
      m_audio->Play(Sound::Erase);
    }
    break;
  case Mode::ChooseDisc:
  {
    const int n = static_cast<int>(m_choose_entry.discs.size());
    if (action == Action::Left || action == Action::Up)
    {
      m_choose_disc = std::max(0, m_choose_disc - 1);
      m_audio->Play(Sound::Move);
    }
    else if (action == Action::Right || action == Action::Down)
    {
      m_choose_disc = std::min(n - 1, m_choose_disc + 1);
      m_audio->Play(Sound::Move);
    }
    else if (action == Action::Accept)
    {
      Launch(m_choose_entry, m_choose_disc, false);
    }
    else if (action == Action::Back)
    {
      m_audio->Play(Sound::Cancel);
      m_mode = Mode::Library;
    }
    break;
  }
  case Mode::ConfirmDriver:
    if (action == Action::Accept && !m_driver_busy)
    {
      m_audio->Play(Sound::Confirm);
      InstallDrivers();
    }
    else if (action == Action::Back && !m_driver_busy)
    {
      m_audio->Play(Sound::Cancel);
      BeginTransition(0);
      m_mode = m_mode_before_driver;
    }
    break;
  case Mode::ConfirmUpdate:
    if (action == Action::Accept && !m_update_busy)
    {
      m_update_busy = true;
      m_audio->Play(Sound::Confirm);
      Toast(tr("Téléchargement de la mise à jour…"));
      BigPictureUpdater::Install(this, m_update_url, [this](bool ok, const QString& error) {
        m_update_busy = false;
        if (!ok)
        {
          m_audio->Play(Sound::Error);
          Toast(error);
          m_mode = Mode::Library;
          return;
        }
        Toast(tr("Installation… Dolphin va redémarrer"));
        QTimer::singleShot(800, this, [this] { emit QuitRequested(); });
      });
    }
    else if (action == Action::Back && !m_update_busy)
    {
      m_audio->Play(Sound::Cancel);
      BeginTransition(0);
      m_mode = Mode::Library;
    }
    break;
  case Mode::Calibrate:
    if (action == Action::Accept)
      FinishCalibration(true);
    else if (action == Action::Back)
      FinishCalibration(false);
    break;
  case Mode::Pause:
    if (m_pause_settings)
      HandleSettings(action);
    else
      HandlePause(action);
    break;
  case Mode::ConfirmQuit:
    if (action == Action::Accept)
    {
      m_audio->Play(Sound::Confirm);
      m_mode = Mode::Library;
      emit QuitRequested();
    }
    else if (action == Action::Back)
    {
      m_audio->Play(Sound::Cancel);
      BeginTransition(0);
      m_mode = Mode::Library;
    }
    break;
  default:
    break;
  }
}

void BigPictureWindow::HandleLibrary(Action action)
{
  if (m_xmb)
    return;
  if (action == Action::PageDown || action == Action::PageUp)
  {
    StepSection(action == Action::PageDown ? 1 : -1);
    return;
  }
  if (action == Action::Menu)
  {
    m_audio->Play(Sound::MenuOpen);
    SetMode(Mode::Menu);
    m_menu_index = 0;
    return;
  }
  if (m_section == Section::Saves || m_section == Section::Pads)
  {
    HandleLanding(action);
    return;
  }

  const bool home = m_section == Section::Home;
  const bool list = !home && m_view == Prefs::View::List;
  const bool grid = !home && !list;
  constexpr int COLS = 6;
  const int count = static_cast<int>(m_entries.size());
  const Entry* sel = Selected();
  const int buttons = sel ? static_cast<int>(HeroButtons(*sel).size()) : 0;
  const auto focus_buttons = [&] {
    if (!sel)
      return;
    m_hero_focus = true;
    m_hero_button = 0;
    m_audio->Play(Sound::Move);
  };
  const auto move_button = [&](int dir) {
    const int next = std::clamp(m_hero_button + dir, 0, std::max(0, buttons - 1));
    if (next != m_hero_button)
    {
      m_hero_button = next;
      m_audio->Play(Sound::Move);
    }
  };

  switch (action)
  {
  case Action::Right:
  case Action::Left:
  {
    const int dir = action == Action::Right ? 1 : -1;
    if (m_filter_focus)
    {
      const int next = std::clamp(m_filter + dir, 0, 2);
      if (next != m_filter)
      {
        m_filter = next;
        m_audio->Play(Sound::Move);
        ApplyTab();
      }
      break;
    }
    if (m_hero_focus)
    {
      if (home)
      {
        move_button(dir);
      }
      else if (dir < 0)
      {
        m_hero_focus = false;
        m_audio->Play(Sound::Move);
      }
      break;
    }
    if (list)
      break;
    if (grid)
    {
      const int col = m_selected % COLS;
      if (dir > 0 && (col == COLS - 1 || m_selected == count - 1))
        focus_buttons();
      else if (dir > 0 || col > 0)
        SetSelected(m_selected + dir);
      break;
    }
    SetSelected(m_selected + dir);
    break;
  }
  case Action::Down:
    if (m_filter_focus)
    {
      if (count > 0)
      {
        m_filter_focus = false;
        m_audio->Play(Sound::Move);
      }
      break;
    }
    if (m_hero_focus)
    {
      if (home)
      {
        m_hero_focus = false;
        m_audio->Play(Sound::Move);
      }
      else
      {
        move_button(1);
      }
      break;
    }
    if (grid)
    {
      if (m_selected + COLS < count)
        SetSelected(m_selected + COLS);
      else if (m_selected / COLS < (count - 1) / COLS)
        SetSelected(count - 1);
    }
    else if (list)
    {
      SetSelected(m_selected + 1);
    }
    break;
  case Action::Up:
    if (m_filter_focus)
      break;
    if (m_hero_focus)
    {
      if (!home)
        move_button(-1);
      break;
    }
    if (home)
    {
      focus_buttons();
    }
    else if ((grid && m_selected < COLS) || (list && m_selected == 0))
    {
      if (m_section == Section::Library)
      {
        m_filter_focus = true;
        m_audio->Play(Sound::Move);
      }
    }
    else
    {
      SetSelected(m_selected - (grid ? COLS : 1));
    }
    break;
  case Action::Accept:
    if (m_filter_focus)
    {
      if (count > 0)
      {
        m_filter_focus = false;
        m_audio->Play(Sound::Confirm);
      }
      else
      {
        m_audio->Play(Sound::Error);
      }
    }
    else if (sel)
    {
      if (m_hero_focus)
      {
        const auto hero = HeroButtons(*sel);
        ActivateHero(hero[std::clamp(m_hero_button, 0, int(hero.size()) - 1)]);
      }
      else if (HasResume(*sel))
      {
        Launch(*sel, 0, true);
      }
      else
      {
        StartNewGame(*sel);
      }
    }
    else
    {
      m_audio->Play(Sound::Error);
    }
    break;
  case Action::Sort:
    CycleSort();
    break;
  case Action::Favorite:
    if (sel)
      ToggleFavorite();
    break;
  case Action::Options:
    if (sel)
      OpenGameSettings();
    break;
  case Action::Back:
    m_audio->Play(Sound::Back);
    if (m_hero_focus && !home)
      m_hero_focus = false;
    else if (m_filter_focus && count > 0)
      m_filter_focus = false;
    else if (m_hero_focus)
      m_hero_focus = false;
    else
      FocusRail();
    break;
  default:
    break;
  }
}

void BigPictureWindow::HandleSettings(Action action)
{
  const int cats = static_cast<int>(Cats().size());
  m_settings_cat = std::clamp(m_settings_cat, 0, std::max(0, cats - 1));
  auto& items = Cats()[m_settings_cat].items;
  const int count = static_cast<int>(items.size());

  // L / R still switch tabs in the library.
  if ((action == Action::PageUp || action == Action::PageDown) && !m_pause_settings &&
      m_mode != Mode::GameSettings)
  {
    SaveBigPictureSettings();
    HandleLibrary(action);
    return;
  }

  if (!m_settings_in_items)
  {
    switch (action)
    {
    case Action::Down:
      if (m_settings_cat < cats - 1)
      {
        m_settings_cat++;
        m_settings_item = 0;
        m_settings_scroll = 0;
        m_audio->Play(Sound::Move);
      }
      break;
    case Action::Up:
      if (m_settings_cat > 0)
      {
        m_settings_cat--;
        m_settings_item = 0;
        m_settings_scroll = 0;
        m_audio->Play(Sound::Move);
      }
      break;
    case Action::Right:
    case Action::Accept:
      m_settings_in_items = true;
      m_settings_item = 0;
      m_audio->Play(Sound::Confirm);
      break;
    case Action::Back:
      SaveBigPictureSettings();
      m_audio->Play(Sound::Back);
      BeginTransition(-1);
      if (m_mode == Mode::GameSettings)
      {
        if (m_game_layer)
          m_game_layer->Save();
        m_game_layer.reset();
        m_game_settings.clear();
        m_settings_cat = 0;
        m_mode = m_mode_before_game_settings;
        Toast(tr("Réglages du jeu enregistrés"));
      }
      else if (m_pause_settings)
      {
        m_pause_settings = false;
      }
      else
      {
        FocusRail();
      }
      break;
    case Action::Menu:
      if (!m_pause_settings)
      {
        m_audio->Play(Sound::MenuOpen);
        SetMode(Mode::Menu);
        m_menu_index = 0;
      }
      break;
    default:
      break;
    }
    return;
  }

  BigPictureSettingItem& item = items[std::clamp(m_settings_item, 0, std::max(0, count - 1))];
  switch (action)
  {
  case Action::Down:
    if (m_settings_item < count - 1)
    {
      m_settings_item++;
      m_audio->Play(Sound::Move);
    }
    break;
  case Action::Up:
    if (m_settings_item > 0)
    {
      m_settings_item--;
      m_audio->Play(Sound::Move);
    }
    break;
  case Action::Left:
  case Action::Right:
    if (item.kind == BigPictureSettingItem::Kind::Action)
    {
      if (action == Action::Left)
      {
        m_settings_in_items = false;
        m_audio->Play(Sound::Back);
      }
      break;
    }
    item.change(action == Action::Right ? 1 : -1);
    m_audio->Play(Sound::Toggle);
    break;
  case Action::Accept:
    if (item.activate)
      item.activate();
    m_audio->Play(item.kind == BigPictureSettingItem::Kind::Action ? Sound::Confirm :
                                                                      Sound::Toggle);
    break;
  case Action::Back:
    m_settings_in_items = false;
    m_audio->Play(Sound::Back);
    SaveBigPictureSettings();
    if (m_pause_settings && m_quick)
    {
      BeginTransition(-1);
      m_pause_settings = false;
      m_quick = false;
    }
    break;
  case Action::Options:
    if (item.clear)
    {
      item.clear();
      m_audio->Play(Sound::Erase);
    }
    break;
  default:
    break;
  }
}

void BigPictureWindow::HandleMenu(Action action)
{
  constexpr int ITEMS = 4;
  switch (action)
  {
  case Action::Down:
    m_menu_index = (m_menu_index + 1) % ITEMS;
    m_audio->Play(Sound::Move);
    break;
  case Action::Up:
    m_menu_index = (m_menu_index + ITEMS - 1) % ITEMS;
    m_audio->Play(Sound::Move);
    break;
  case Action::Back:
  case Action::Menu:
    m_audio->Play(Sound::Back);
    BeginTransition(0);
    m_mode = Mode::Library;
    break;
  case Action::Accept:
    m_audio->Play(Sound::Confirm);
    BeginTransition(0);
    m_mode = Mode::Library;
    switch (m_menu_index)
    {
    case 1:
      LaunchWiiMenu();
      break;
    case 2:
      emit ClassicRequested();
      break;
    case 3:
      SetMode(Mode::ConfirmQuit);
      break;
    default:
      break;
    }
    break;
  default:
    break;
  }
}

// ================================================================== pause menu

std::vector<int> BigPictureWindow::PauseItems() const
{
  std::vector<int> items = {PAUSE_RESUME, PAUSE_SAVE, PAUSE_LOAD, PAUSE_QUICK};
  if (m_running_entry.game)
    items.push_back(PAUSE_CHEATS);
  items.push_back(PAUSE_SETTINGS);
  if (m_running_entry.discs.size() > 1)
    items.push_back(PAUSE_DISC);
  items.push_back(PAUSE_SCREENSHOT);
  items.push_back(PAUSE_QUIT);
  return items;
}

QString BigPictureWindow::PauseShotPath() const
{
  return QString::fromStdString(File::GetUserPath(D_SCREENSHOTS_IDX) +
                                SConfig::GetInstance().GetGameID() + "/bigpicture_pause.png");
}

QString BigPictureWindow::SlotThumbPath(int slot) const
{
  return QString::fromStdString(File::GetUserPath(D_STATESAVES_IDX) +
                                SConfig::GetInstance().GetGameID()) +
         QStringLiteral(".s%1.png").arg(slot, 2, 10, QLatin1Char('0'));
}

void BigPictureWindow::LoadSlotThumbs()
{
  for (int s = 1; s <= SLOT_COUNT; ++s)
    m_slot_thumbs[s] = QPixmap(SlotThumbPath(s));
}

void BigPictureWindow::OpenPause()
{
  auto& system = Core::System::GetInstance();
  // Capture the current image for the save-state thumbnails, then pause.
  QFile::remove(PauseShotPath());
  Core::SaveScreenShot("bigpicture_pause");
  m_game_aspect = GameAspect();
  // The capture is taken from the next frame the game shows: the game is paused as soon as
  // that frame has been picked up (writing the picture goes on by itself), so the game stops
  // within a frame or two instead of waiting for the file.
  {
    const int token = ++m_pause_token;
    auto* poll = new QTimer(this);
    poll->setTimerType(Qt::PreciseTimer);
    poll->setInterval(4);
    auto tries = std::make_shared<int>(0);
    const bool movie = Config::Get(Config::MAIN_MOVIE_DUMP_FRAMES);
    connect(poll, &QTimer::timeout, this, [this, poll, token, tries, movie] {
      if (m_mode != Mode::Pause || token != m_pause_token)
      {
        poll->deleteLater();
        return;
      }
      const bool taken = !movie && g_frame_dumper && !g_frame_dumper->IsFrameDumping();
      if (taken || ++*tries > (movie ? 30 : 75))
      {
        poll->deleteLater();
        Core::SetState(Core::System::GetInstance(), Core::State::Paused);
      }
    });
    poll->start();
  }
  (void)system;
  LoadSlotThumbs();
  m_mode = Mode::Pause;
  m_overlay_t = 0;
  m_pause_index = 0;
  m_pause_settings = false;
  m_prev_held = ~0u;
  m_last_tick = m_clock.elapsed();
  showFullScreen();
  raise();
  activateWindow();
  setFocus();
  m_poll_timer->start();
  m_anim_timer->start();
  m_audio->Play(Sound::MenuOpen);
}

void BigPictureWindow::Resume()
{
  SaveBigPictureSettings();
  m_mode = Mode::InGame;
  m_pause_settings = false;
  m_poll_timer->stop();
  m_anim_timer->stop();
  hide();
  m_home_was_down = true;
  Core::SetState(Core::System::GetInstance(), Core::State::Running);
  emit ResumeRequested();
}

void BigPictureWindow::HandlePause(Action action)
{
  const std::vector<int> items = PauseItems();
  const int n = static_cast<int>(items.size());
  m_pause_index = std::clamp(m_pause_index, 0, n - 1);
  const int item = items[m_pause_index];
  auto& system = Core::System::GetInstance();

  switch (action)
  {
  case Action::Down:
    m_pause_index = (m_pause_index + 1) % n;
    m_audio->Play(Sound::Move);
    break;
  case Action::Up:
    m_pause_index = (m_pause_index + n - 1) % n;
    m_audio->Play(Sound::Move);
    break;
  case Action::Left:
  case Action::Right:
    if (item == PAUSE_SAVE || item == PAUSE_LOAD)
    {
      m_slot = (m_slot - 1 + (action == Action::Right ? 1 : -1) + SLOT_COUNT) % SLOT_COUNT + 1;
      m_audio->Play(Sound::Toggle);
    }
    break;
  case Action::Back:
  case Action::Menu:
    m_audio->Play(Sound::Back);
    Resume();
    break;
  case Action::Accept:
    switch (item)
    {
    case PAUSE_RESUME:
      m_audio->Play(Sound::Confirm);
      Resume();
      break;
    case PAUSE_SAVE:
      State::Save(system, static_cast<u32>(m_slot));
      {
        const QString thumb = SlotThumbPath(m_slot);
        QFile::remove(thumb);
        QFile::copy(PauseShotPath(), thumb);
        m_slot_thumbs[m_slot] = QPixmap(thumb);
      }
      m_audio->Play(Sound::SaveState);
      Toast(tr("État sauvegardé dans l'emplacement %1").arg(m_slot));
      break;
    case PAUSE_LOAD:
      if (State::GetUnixTimeOfSlot(static_cast<u32>(m_slot)) == 0)
      {
        m_audio->Play(Sound::Error);
        Toast(tr("L'emplacement %1 est vide").arg(m_slot));
        break;
      }
      m_audio->Play(Sound::LoadState);
      State::Load(system, static_cast<u32>(m_slot));
      QTimer::singleShot(300, this, [this] {
        if (m_mode == Mode::Pause)
          Resume();
      });
      break;
    case PAUSE_SETTINGS:
      m_audio->Play(Sound::Confirm);
      BeginTransition(1);
      m_pause_settings = true;
      m_quick = false;
      m_settings_cat = 0;
      for (size_t i = 0; i < m_settings.size(); ++i)
      {
        if (m_settings[i].name == tr("Graphismes"))
          m_settings_cat = static_cast<int>(i);
      }
      m_settings_in_items = false;
      break;
    case PAUSE_DISC:
    {
      m_disc = (m_disc + 1) % static_cast<int>(m_running_entry.discs.size());
      const std::string path = m_running_entry.discs[m_disc].toStdString();
      system.GetDVDInterface().ChangeDisc(Core::CPUThreadGuard{system}, path);
      m_audio->Play(Sound::Confirm);
      Toast(tr("Disque %1 inséré").arg(m_disc + 1));
      break;
    }
    case PAUSE_SCREENSHOT:
      Core::SaveScreenShot();
      m_audio->Play(Sound::Confirm);
      Toast(tr("Capture d'écran enregistrée"));
      break;
    case PAUSE_QUIT:
      QuitGame();
      break;
    case PAUSE_QUICK:
      m_audio->Play(Sound::Confirm);
      BeginTransition(1);
      m_pause_settings = true;
      m_quick = true;
      m_settings_cat = 0;
      m_settings_item = 0;
      m_settings_in_items = true;
      break;
    case PAUSE_CHEATS:
      if (m_running_entry.game)
        OpenGameSettingsFor(m_running_entry, true);
      break;
    default:
      break;
    }
    break;
  default:
    break;
  }
}

// ================================================================== animation

void BigPictureWindow::BeginTransition(int direction)
{
  if (m_transition == Prefs::Transition::None || !isVisible() || m_trans_t < 1)
    return;
  m_trans_from = RenderScene();  // the screen as it is, before the change
  m_trans_dir = direction;
  m_trans_t = 0;
}

void BigPictureWindow::Tick()
{
  const qint64 now = m_clock.elapsed();
  const qreal dt = std::clamp((now - m_last_tick) / 1000.0, 0.0, 0.1);
  m_last_tick = now;
  m_time += dt;
  // Captures and statistics are screens of their own: back from an overlay, show them again
  if (m_xmb)
  {
  }
  else if (m_mode == Mode::Library && m_section == Section::Shots)
    m_mode = Mode::Gallery;
  else if (m_mode == Mode::Library && m_section == Section::Stats)
    m_mode = Mode::Stats;

  // Exponential smoothing, frame-rate independent.
  const auto approach = [dt](qreal& value, qreal target, qreal speed) {
    value += (target - value) * (1 - std::exp(-speed * dt));
    if (std::abs(target - value) < 0.0005)
      value = target;
  };

  if (m_mode == Mode::Intro)
  {
    m_intro_t += dt / (Prefs::GetIntroStyle() == Prefs::IntroStyle::GameCube ? 4.6 : 3.0);
    if (m_intro_t >= 1)
    {
      m_intro_done = true;
      m_mode = Mode::Library;
      m_trans_from = m_frame;
      m_trans_dir = 0;
      m_trans_t = m_frame.isNull() ? 1 : 0;
      m_frame = {};
      m_audio->StartMusic();
      m_setup_check_timer->start();
    }
  }

  if (m_mode == Mode::FadingOut)
  {
    m_fade_out = std::min<qreal>(1, m_fade_out + dt / 0.45);
    setWindowOpacity(1.0 - EaseInOut(m_fade_out));
    if (m_fade_out >= 1)
    {
      m_mode = Mode::InGame;
      Suspend();
      setWindowOpacity(1.0);
      m_game_timer->start();
      emit ResumeRequested();
      return;
    }
  }
  if (m_mode == Mode::Remap && now - m_remap_started > 8000)
  {
    Toast(tr("Aucune touche détectée"));
    FinishRemap(false);
  }
  if (m_mode == Mode::Calibrate)
    UpdateCalibration();
  if (m_fade_in < 1)
    m_fade_in = std::min<qreal>(1, m_fade_in + dt / 0.6);
  if (m_cancelling)
    m_cancel_t = std::min<qreal>(1, m_cancel_t + dt / 0.5);
  if (m_mode == Mode::Closing)
  {
    m_close_t = std::min<qreal>(1, m_close_t + dt / 0.9);
    if (m_close_t >= 1 && !m_stop_sent)
    {
      m_stop_sent = true;
      emit StopRequested();
    }
  }
  if (Prefs::GetTheme() == Prefs::Theme::GameColor && m_ambient.isValid())
  {
    ACCENT = m_ambient;
    ACCENT_SOFT = m_ambient.lighter(150);
  }

  for (size_t i = 0; i < m_focus.size(); ++i)
    approach(m_focus[i], static_cast<int>(i) == m_selected ? 1.0 : 0.0, 14);
  approach(m_scroll, std::max(0, m_selected - 2) * 248.0, 10);
  approach(m_list_scroll, std::max(0, m_selected - 3), 10);
  m_hero_t = std::min<qreal>(1, m_hero_t + dt / 0.35);
  m_overlay_t = std::min<qreal>(1, m_overlay_t + dt / 0.28);
  if (m_trans_t < 1)
    m_trans_t = std::min<qreal>(1, m_trans_t + dt / 0.38);
  if (m_toast_t > 0)
    m_toast_t = std::max<qreal>(0, m_toast_t - dt);

  if (m_settings_in_items || m_pause_settings || m_tab == Tab::Settings)
    approach(m_settings_scroll, std::max(0, m_settings_item - 5), 12);

  // Ambient glow follows the selected game's cover colour.
  QColor target = SURFACE;
  if (const Entry* sel = Selected(); sel && m_tab != Tab::Settings)
    target = AmbientFor(*sel);
  if (!m_ambient.isValid())
    m_ambient = target;
  const qreal k = 1 - std::exp(-4 * dt);
  m_ambient = QColor::fromRgbF(
      static_cast<float>(m_ambient.redF() + (target.redF() - m_ambient.redF()) * k),
      static_cast<float>(m_ambient.greenF() + (target.greenF() - m_ambient.greenF()) * k),
      static_cast<float>(m_ambient.blueF() + (target.blueF() - m_ambient.blueF()) * k));

  update();
}

// ================================================================== assets

QPixmap BigPictureWindow::CoverFor(const Entry& entry, const QSize& size)
{
  const QString key = entry.path + QStringLiteral("@%1x%2").arg(size.width()).arg(size.height());
  const auto it = m_cover_cache.constFind(key);
  if (it != m_cover_cache.constEnd())
    return *it;

  QPixmap pixmap;
  const auto& cover = entry.game->GetCoverImage();
  if (!cover.empty() &&
      pixmap.loadFromData(cover.buffer.data(), static_cast<uint>(cover.buffer.size())))
  {
    pixmap = pixmap.scaled(size * devicePixelRatioF(), Qt::IgnoreAspectRatio,
                           Qt::SmoothTransformation);
    // Rounded corners are cut once here: clipping at every frame is slow
    {
      QImage rounded(pixmap.size(), QImage::Format_ARGB32_Premultiplied);
      rounded.fill(Qt::transparent);
      QPainter rp(&rounded);
      rp.setRenderHint(QPainter::Antialiasing);
      const qreal radius = std::min(pixmap.width(), pixmap.height()) * 0.045;
      QPainterPath path;
      path.addRoundedRect(QRectF(rounded.rect()), radius, radius);
      rp.setClipPath(path);
      rp.drawPixmap(0, 0, pixmap);
      rp.end();
      pixmap = QPixmap::fromImage(rounded);
    }
    pixmap.setDevicePixelRatio(devicePixelRatioF());
  }
  else
  {
    pixmap = QPixmap();
  }
  if (m_cover_cache.size() > 400)
    m_cover_cache.clear();
  m_cover_cache.insert(key, pixmap);
  return pixmap;
}

QPixmap BigPictureWindow::BannerFor(const Entry& entry, const QSize& size)
{
  const QString key = entry.path + QStringLiteral("@%1x%2").arg(size.width()).arg(size.height());
  const auto it = m_banner_cache.constFind(key);
  if (it != m_banner_cache.constEnd())
    return *it;

  QPixmap pixmap;
  const auto& banner = entry.game->GetBannerImage();
  if (!banner.empty())
  {
    pixmap = ToQPixmap(banner).scaled(size * devicePixelRatioF(), Qt::IgnoreAspectRatio,
                                      Qt::SmoothTransformation);
    pixmap.setDevicePixelRatio(devicePixelRatioF());
  }
  if (m_banner_cache.size() > 400)
    m_banner_cache.clear();
  m_banner_cache.insert(key, pixmap);
  return pixmap;
}

QColor BigPictureWindow::AmbientFor(const Entry& entry)
{
  const auto it = m_ambient_cache.constFind(entry.path);
  if (it != m_ambient_cache.constEnd())
    return *it;

  QColor color(47, 123, 216);  // default: GameCube indigo-blue
  QImage image;
  const auto& cover = entry.game->GetCoverImage();
  const auto& banner = entry.game->GetBannerImage();
  if (!cover.empty())
    image.loadFromData(cover.buffer.data(), static_cast<int>(cover.buffer.size()));
  else if (!banner.empty())
    image = ToQPixmap(banner).toImage();
  if (!image.isNull())
  {
    const QImage px = image.scaled(1, 1, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    color = px.pixelColor(0, 0);
    int h, s, v;
    color.getHsv(&h, &s, &v);
    color = QColor::fromHsv(std::max(h, 0), std::clamp(s + 40, 90, 230), std::clamp(v, 120, 220));
  }
  m_ambient_cache.insert(entry.path, color);
  return color;
}

QString BigPictureWindow::PlayInfo(const Entry& entry) const
{
  QStringList parts;
  const qint64 last =
      Settings::GetQSettings().value(LastPlayedKey(entry.path), 0).toLongLong();
  if (last > 0)
  {
    const QDate day = QDateTime::fromSecsSinceEpoch(last).date();
    const qint64 days = day.daysTo(QDate::currentDate());
    if (days == 0)
      parts << tr("Dernière partie aujourd'hui");
    else if (days == 1)
      parts << tr("Dernière partie hier");
    else
      parts << tr("Dernière partie il y a %1 jours").arg(days);
  }
  else
  {
    parts << tr("Jamais lancé");
  }

  static TimePlayed s_time_played;
  static qint64 s_reloaded = -1;
  const qint64 now = QDateTime::currentSecsSinceEpoch();
  if (now - s_reloaded > 5)
  {
    s_time_played.Reload();
    s_reloaded = now;
  }
  const auto minutes = std::chrono::duration_cast<std::chrono::minutes>(
                           s_time_played.GetTimePlayed(entry.game->GetGameID()))
                           .count();
  if (minutes >= 60)
    parts << tr("%1 h %2 de jeu").arg(minutes / 60).arg(minutes % 60, 2, 10, QLatin1Char('0'));
  else if (minutes > 0)
    parts << tr("%1 min de jeu").arg(minutes);
  if (entry.discs.size() > 1)
    parts << tr("%1 disques").arg(entry.discs.size());
  return parts.join(QStringLiteral("  ·  "));
}

QString BigPictureWindow::ControllerName() const
{
  auto* pad = PadController(0);
  if (!pad)
    return {};
  const auto& dq = pad->GetDefaultDevice();
  if (!g_controller_interface.FindDevice(dq))
    return {};
  QString name = QString::fromStdString(dq.name);
  if (name.contains(QStringLiteral("GameCube"), Qt::CaseInsensitive))
    return tr("Manette GameCube");
  if (name.contains(QStringLiteral("Keyboard"), Qt::CaseInsensitive))
    return tr("Clavier");
  if (name.size() > 28)
    name = name.left(26) + QStringLiteral("…");
  return name;
}

// ================================================================== drawing helpers

// The lettering of the logo (GameCube.ttf)
QFont BigPictureWindow::LogoFont(int px) const
{
  QFont font(m_logo_family);
  font.setPixelSize(std::max(1, int(px * 0.92)));
  font.setHintingPreference(QFont::PreferNoHinting);
  // all capitals: the lowercase letters of this font are another, irregular set
  font.setCapitalization(QFont::AllUppercase);
  return font;
}

QFont BigPictureWindow::Font(bool display, int px, int weight) const
{
  // The cross-bar interface uses the font the user placed in BigPicture/Fonts, if any
  QFont font(m_xmb && !m_xmb_family.isEmpty() ? m_xmb_family :
             display                          ? m_display_family :
                                                m_text_family);
  font.setPixelSize(std::max(1, px));
  font.setWeight(static_cast<QFont::Weight>(weight));
  font.setHintingPreference(QFont::PreferNoHinting);
  return font;
}

namespace
{
// The Wii Classic Controller look for the GameCube icon names used by the menus
QString WiiIconName(const QString& name)
{
  static const QHash<QString, QString> map = {
      {QStringLiteral("A"), QStringLiteral("WCC-A")},
      {QStringLiteral("B"), QStringLiteral("WCC-B")},
      {QStringLiteral("X"), QStringLiteral("WCC-X")},
      {QStringLiteral("Y"), QStringLiteral("WCC-Y")},
      // As on the Classic Controller Pro: the GameCube triggers sit where ZL / ZR are, and Z
      // is a shoulder button like R.
      {QStringLiteral("L"), QStringLiteral("WCC-ZL")},
      {QStringLiteral("R"), QStringLiteral("WCC-ZR")},
      {QStringLiteral("Z"), QStringLiteral("WCC-R")},
      {QStringLiteral("Start-Pause"), QStringLiteral("Wii-Plus")},
  };
  if (const auto it = map.constFind(name); it != map.constEnd())
    return it.value();
  // Sticks: "l" (left) and "r" (right), like the letter buttons
  if (name.startsWith(QStringLiteral("Control_Stick")))
    return QStringLiteral("WCC-LS");
  if (name.startsWith(QStringLiteral("C-Stick")))
    return QStringLiteral("WCC-RS");
  if (name.startsWith(QStringLiteral("D-Pad")))
    return QStringLiteral("Wii-D-Pad");
  if (name.startsWith(QStringLiteral("L-")))
    return QStringLiteral("WCC-ZL");
  if (name.startsWith(QStringLiteral("R-")))
    return QStringLiteral("WCC-ZR");
  if (name.startsWith(QStringLiteral("Z-")))
    return QStringLiteral("WCC-R");
  return name;
}
}  // namespace

void BigPictureWindow::DrawIcon(QPainter& painter, const QString& name_in, const QRectF& rect)
{
  const QString& name = name_in;
  const bool real_buttons = m_mode == Mode::PadTest || m_mode == Mode::WiiTest ||
                            m_mode == Mode::Remap || m_mode == Mode::Calibrate ||
                            m_mode == Mode::Setup;
  if (m_icon_style == 4 && !real_buttons)
    return;  // "no icons" chosen in the settings
  // Clean drawn icons, in the style chosen in the settings (the testers and the remap keep
  // the pictures of the real GameCube buttons)
  if (m_mode != Mode::PadTest && m_mode != Mode::WiiTest && m_mode != Mode::Remap &&
      m_mode != Mode::Calibrate && m_mode != Mode::Setup &&
      DrawFlatIcon(painter, m_icon_style, name, rect))
  {
    return;
  }
  // Icon style chosen in the settings (the testers and the remap keep the real buttons)
  if (m_wii_icons && m_mode != Mode::PadTest && m_mode != Mode::WiiTest &&
      m_mode != Mode::Remap && m_mode != Mode::Calibrate && m_mode != Mode::Setup)
  {
    const QString mapped = WiiIconName(name);
    const bool stick = mapped == QStringLiteral("WCC-LS") || mapped == QStringLiteral("WCC-RS");
    if (stick)
    {
      // "l" / "r" with arrows beside them: the directions this stick does here
      const qsizetype dash = name.lastIndexOf(QLatin1Char('-'));
      QString dir = dash > 0 ? name.mid(dash + 1) : QString();
      if (dir.isEmpty() || dir.contains(QRegularExpression(QStringLiteral("[^UDLR]"))) ||
          dir.size() > 2)
        dir = QStringLiteral("LR");  // no direction given: left / right
      const qreal side = std::min(rect.width(), rect.height());
      const QRectF ir(rect.center().x() - side * 0.32, rect.center().y() - side * 0.32,
                      side * 0.64, side * 0.64);
      DrawIconRaw(painter, mapped, ir);
      painter.save();
      painter.setPen(QPen(QColor(230, 226, 245), std::max<qreal>(2.0, side * 0.06), Qt::SolidLine,
                          Qt::RoundCap, Qt::RoundJoin));
      painter.setBrush(Qt::NoBrush);
      const qreal a = side * 0.07;  // half-size of a chevron
      for (const QChar ch : dir)
      {
        const QPointF c = rect.center();
        const qreal off = side * 0.43;
        QPointF tip, b1, b2;
        if (ch == QLatin1Char('L'))
          tip = c + QPointF(-off - a * 0.5, 0), b1 = tip + QPointF(a, -a), b2 = tip + QPointF(a, a);
        else if (ch == QLatin1Char('R'))
          tip = c + QPointF(off + a * 0.5, 0), b1 = tip + QPointF(-a, -a), b2 = tip + QPointF(-a, a);
        else if (ch == QLatin1Char('U'))
          tip = c + QPointF(0, -off - a * 0.5), b1 = tip + QPointF(-a, a), b2 = tip + QPointF(a, a);
        else
          tip = c + QPointF(0, off + a * 0.5), b1 = tip + QPointF(-a, -a), b2 = tip + QPointF(a, -a);
        painter.drawPolyline(QPolygonF({b1, tip, b2}));
      }
      painter.restore();
      return;
    }
    if (mapped != name)
    {
      DrawIconRaw(painter, mapped, rect);
      // "D-Pad-UL", "Control_Stick-R"…: dots on the arms the GameCube icon would highlight
      const qsizetype dash = name.lastIndexOf(QLatin1Char('-'));
      const QString dir = dash > 0 ? name.mid(dash + 1) : QString();
      if (!dir.isEmpty() && dir.size() <= 2 &&
          !dir.contains(QRegularExpression(QStringLiteral("[^UDLR]"))) &&
          (name.startsWith(QStringLiteral("D-Pad")) || name.contains(QStringLiteral("Stick"))))
      {
        const qreal side = std::min(rect.width(), rect.height());
        for (const QChar ch : dir)
        {
          const QPointF v = ch == QLatin1Char('U') ? QPointF(0, -1) :
                            ch == QLatin1Char('D') ? QPointF(0, 1) :
                            ch == QLatin1Char('L') ? QPointF(-1, 0) :
                                                     QPointF(1, 0);
          DrawDpadDot(painter, rect.center() + v * (side * 0.33), side * 0.1);
        }
      }
      return;
    }
  }
  DrawIconRaw(painter, name, rect);
}

void BigPictureWindow::DrawIconRaw(QPainter& painter, const QString& name, const QRectF& rect)
{
  const auto it = m_icons.constFind(name);
  if (it == m_icons.constEnd())
    return;
  // Keep the icon's proportions inside the rectangle.
  const QSizeF size = QSizeF(it->size()).scaled(rect.size(), Qt::KeepAspectRatio);
  const QRectF target(rect.center().x() - size.width() / 2, rect.center().y() - size.height() / 2,
                      size.width(), size.height());
  painter.drawPixmap(target, *it, QRectF(it->rect()));
}

void BigPictureWindow::DrawHints(QPainter& painter,
                                 const std::vector<std::pair<QString, QString>>& left,
                                 const std::vector<std::pair<QString, QString>>& right)
{
  if (m_icon_style == 4 && m_mode != Mode::PadTest && m_mode != Mode::WiiTest &&
      m_mode != Mode::Remap && m_mode != Mode::Calibrate && m_mode != Mode::Setup)
  {
    return;  // "no icons": the menu without the buttons nor their help
  }
  const qreal k = height() / 1080.0;
  const QFont font = Font(false, int(20 * k), 400);
  painter.setFont(font);
  const QFontMetricsF fm(font);
  const qreal icon = 52 * k;
  const qreal y = height() - 38 * k - icon / 2;

  // A click on a hint does what its button does
  const auto hint_action = [](const QString& name) -> std::optional<Action> {
    if (name == QStringLiteral("A"))
      return Action::Accept;
    if (name == QStringLiteral("B"))
      return Action::Back;
    if (name == QStringLiteral("X"))
      return Action::Options;
    if (name == QStringLiteral("Y"))
      return Action::Favorite;
    if (name == QStringLiteral("Z"))
      return Action::Sort;
    if (name == QStringLiteral("Start-Pause"))
      return Action::Menu;
    if (name == QStringLiteral("L"))
      return Action::PageUp;
    if (name == QStringLiteral("R"))
      return Action::PageDown;
    if (name.endsWith(QStringLiteral("-U")))
      return Action::Up;
    if (name.endsWith(QStringLiteral("-D")))
      return Action::Down;
    if (name.endsWith(QStringLiteral("-L")))
      return Action::Left;
    if (name.endsWith(QStringLiteral("-R")))
      return Action::Right;
    return std::nullopt;
  };
  const auto hint_hit = [&](const QString& name, const QRectF& r) {
    if (const auto a = hint_action(name))
      AddHit(r, [this, a] { HandleAction(*a); });
  };

  const qreal margin = m_hint_margin > 0 ? m_hint_margin : 80 * k;
  qreal x = margin;
  for (const auto& [btn, label] : left)
  {
    const qreal x0 = x;
    DrawIcon(painter, btn, QRectF(x, y - icon / 2, icon, icon));
    x += icon + 12 * k;
    painter.setPen(TEXT_SOFT);
    painter.drawText(QRectF(x, y - icon / 2, 600 * k, icon), Qt::AlignVCenter, label);
    x += fm.horizontalAdvance(label);
    hint_hit(btn, QRectF(x0, y - icon / 2, x - x0, icon));
    x += 36 * k;
  }

  x = width() - margin;
  for (auto it = right.rbegin(); it != right.rend(); ++it)
  {
    const qreal x1 = x;
    const qreal tw = fm.horizontalAdvance(it->second);
    painter.setPen(TEXT_SOFT);
    painter.drawText(QRectF(x - tw, y - icon / 2, tw + 2, icon), Qt::AlignVCenter, it->second);
    x -= tw + 10 * k + icon;
    DrawIcon(painter, it->first, QRectF(x, y - icon / 2, icon, icon));
    hint_hit(it->first, QRectF(x, y - icon / 2, x1 - x, icon));
    x -= 36 * k;
  }
}

qreal BigPictureWindow::DrawPillButton(QPainter& painter, qreal x, qreal y, const QString& icon,
                                       const QString& label, bool primary, qreal alpha,
                                       qreal forced_width)
{
  const qreal k = height() / 1080.0;
  const QFont font = Font(false, int((primary ? 24 : 22) * k), primary ? 600 : 500);
  const QFontMetricsF fm(font);
  // no icon: no room kept for one
  const qreal icon_size = icon.isEmpty() && forced_width <= 0 ? -14 * k : (primary ? 40 : 36) * k;
  const qreal h = 68 * k;
  const qreal w = forced_width > 0 ?
                      forced_width :
                      16 * k + icon_size + 14 * k + fm.horizontalAdvance(label) + 32 * k;
  const QRectF r(x, y, w, h);
  painter.save();
  painter.setOpacity(painter.opacity() * alpha);
  painter.setPen(Qt::NoPen);
  if (primary)
  {
    // soft glow under the main button
    QColor glow = ACCENT;
    for (int i = 3; i >= 1; --i)
    {
      glow.setAlphaF(0.07f);
      painter.setBrush(glow);
      painter.drawRoundedRect(r.adjusted(-i * 5 * k, -i * 4 * k + 6 * k, i * 5 * k, i * 6 * k),
                              (16 + i * 5) * k, (16 + i * 5) * k);
    }
  }
  painter.setBrush(primary ? ACCENT : RAISED);
  painter.drawRoundedRect(r, 16 * k, 16 * k);
  if (!icon.isEmpty())
    DrawIcon(painter, icon, QRectF(x + 16 * k, y + (h - icon_size) / 2, icon_size, icon_size));
  painter.setFont(font);
  painter.setPen(primary ? BG : TEXT);
  painter.drawText(QRectF(x + 16 * k + icon_size + 14 * k, y, w, h), Qt::AlignVCenter, label);
  painter.restore();
  return w;
}

void BigPictureWindow::DrawToast(QPainter& painter)
{
  if (m_toast_t <= 0 || m_toast.isEmpty())
    return;
  const qreal k = height() / 1080.0;
  const qreal a = std::min<qreal>(1, std::min(m_toast_t / 0.3, (2.6 - m_toast_t) / 0.25));
  const QFont font = Font(false, int(22 * k), 500);
  const qreal w = QFontMetricsF(font).horizontalAdvance(m_toast) + 64 * k;
  const qreal y = height() - 150 * k + (1 - EaseOut(a)) * 24 * k;
  const QRectF r((width() - w) / 2, y, w, 60 * k);
  painter.save();
  painter.setOpacity(a);
  painter.setPen(Qt::NoPen);
  painter.setBrush(TEXT);
  painter.drawRoundedRect(r, 30 * k, 30 * k);
  painter.setFont(font);
  painter.setPen(BG);
  painter.drawText(r, Qt::AlignCenter, m_toast);
  painter.restore();
}

// ================================================================== frame composition

QPixmap BigPictureWindow::FramedShot(const QPixmap& source, const QSizeF& size, qreal radius)
{
  const qreal dpr = devicePixelRatioF();
  const QSize px(qRound(size.width() * dpr), qRound(size.height() * dpr));
  if (source.isNull() || px.isEmpty())
    return {};
  const QString key = QStringLiteral("%1@%2x%3r%4")
                          .arg(source.cacheKey())
                          .arg(px.width())
                          .arg(px.height())
                          .arg(qRound(radius * dpr));
  const auto it = m_framed_cache.constFind(key);
  if (it != m_framed_cache.constEnd())
    return *it;
  QImage out(px, QImage::Format_ARGB32_Premultiplied);
  out.fill(Qt::transparent);
  {
    QPainter p(&out);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    QPainterPath clip;
    clip.addRoundedRect(QRectF(out.rect()), radius * dpr, radius * dpr);
    p.setClipPath(clip);
    const QSizeF fill = QSizeF(source.size()).scaled(QSizeF(px), Qt::KeepAspectRatioByExpanding);
    p.drawPixmap(QRectF((px.width() - fill.width()) / 2, (px.height() - fill.height()) / 2,
                        fill.width(), fill.height()),
                 source, QRectF(source.rect()));
  }
  QPixmap pixmap = QPixmap::fromImage(out);
  pixmap.setDevicePixelRatio(dpr);
  if (m_framed_cache.size() > 24)
    m_framed_cache.clear();
  m_framed_cache.insert(key, pixmap);
  return pixmap;
}

QPixmap BigPictureWindow::RenderScene()
{
  const qreal dpr = devicePixelRatioF();
  QPixmap frame(size() * dpr);
  frame.setDevicePixelRatio(dpr);
  frame.fill(Qt::transparent);
  QPainter p(&frame);
  p.setRenderHint(QPainter::Antialiasing);
  p.setRenderHint(QPainter::SmoothPixmapTransform);
  p.setRenderHint(QPainter::TextAntialiasing);
  DrawScene(p);
  return frame;
}

void BigPictureWindow::paintEvent(QPaintEvent*)
{
  // BIGPICTURE_PROF=1 prints the average time of a frame
  static const bool s_prof = qEnvironmentVariableIsSet("BIGPICTURE_PROF");
  QElapsedTimer prof;
  if (s_prof)
    prof.start();

  m_hits.clear();
  m_icon_style =
      std::clamp(Settings::GetQSettings().value(QStringLiteral("bigpicture/icons"), 0).toInt(), 0, 4);
  m_wii_icons = m_icon_style == 1;
  m_swap_menu_buttons =
      Settings::GetQSettings().value(QStringLiteral("bigpicture/swap_menu_buttons"), false).toBool();

  const bool in_transition = m_trans_t < 1 && !m_trans_from.isNull();
  const bool fade = m_transition != Prefs::Transition::Slide && m_transition != Prefs::Transition::Zoom;

  QPainter painter(this);
  painter.setRenderHint(QPainter::SmoothPixmapTransform);
  if (!in_transition || fade)
  {
    // The usual case: the scene is drawn straight into the window (in 4K, an intermediate
    // picture would cost two more passes over the whole screen at every frame).
    if (m_mode == Mode::Pause || m_mode == Mode::Closing)
    {
      // Only these let the game show through
      painter.setCompositionMode(QPainter::CompositionMode_Source);
      painter.fillRect(rect(), Qt::transparent);
      painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
    }
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::TextAntialiasing);
    painter.save();
    DrawScene(painter);
    painter.restore();
    if (in_transition)
    {
      painter.setOpacity(1 - EaseInOut(m_trans_t));
      painter.drawPixmap(0, 0, m_trans_from);
    }
    if (s_prof)
    {
      static qint64 sum = 0;
      static int n = 0;
      sum += prof.nsecsElapsed();
      if (++n == 60)
      {
        fprintf(stderr, "PROF frame %.2f ms\n", sum / 60 / 1e6);
        sum = 0;
        n = 0;
      }
    }
    return;
  }

  // Slide and zoom move the new screen too: it is drawn apart, then both are composed
  m_frame = RenderScene();
  painter.setCompositionMode(QPainter::CompositionMode_Source);
  painter.fillRect(rect(), Qt::transparent);
  painter.setCompositionMode(QPainter::CompositionMode_SourceOver);

  const qreal e = EaseInOut(m_trans_t);
  const qreal w = width();
  switch (m_transition)
  {
  case Prefs::Transition::Slide:
  {
    const qreal dir = m_trans_dir == 0 ? 1 : m_trans_dir;
    painter.setOpacity(1 - e * 0.6);
    painter.drawPixmap(QPointF(-dir * w * e * 0.35, 0), m_trans_from);
    painter.setOpacity(e);
    painter.drawPixmap(QPointF(dir * w * (1 - e) * 0.35, 0), m_frame);
    break;
  }
  case Prefs::Transition::Zoom:
  {
    const QPointF c = rect().center();
    painter.save();
    painter.translate(c);
    painter.scale(1 + 0.06 * e, 1 + 0.06 * e);
    painter.translate(-c);
    painter.setOpacity(1 - e);
    painter.drawPixmap(0, 0, m_trans_from);
    painter.restore();
    painter.save();
    painter.translate(c);
    painter.scale(0.95 + 0.05 * e, 0.95 + 0.05 * e);
    painter.translate(-c);
    painter.setOpacity(e);
    painter.drawPixmap(0, 0, m_frame);
    painter.restore();
    break;
  }
  default:  // Fade
    painter.drawPixmap(0, 0, m_frame);
    painter.setOpacity(1 - e);
    painter.drawPixmap(0, 0, m_trans_from);
    break;
  }
}

void BigPictureWindow::DrawScene(QPainter& painter)
{
  ProfStage ps_scene("scene");
  if (m_mode == Mode::Intro)
  {
    painter.fillRect(rect(), BG);
    DrawIntro(painter);
    return;
  }
  if (m_mode == Mode::Pause || m_mode == Mode::Closing)
  {
    DrawPause(painter);
    DrawToast(painter);
    if (m_mode == Mode::Closing)
    {
      QColor veil = Qt::black;
      veil.setAlphaF(static_cast<float>(EaseInOut(m_close_t)));
      painter.fillRect(rect(), veil);
    }
    return;
  }

  // (every screen below starts with its background, which covers the whole window)
  if (m_mode == Mode::Setup)
  {
    DrawBackground(painter);
    DrawSetup(painter);
    return;
  }
  if (m_mode == Mode::Remap)
  {
    DrawBackground(painter);
    DrawRemap(painter);
    return;
  }
  if (m_mode == Mode::Calibrate)
  {
    DrawBackground(painter);
    DrawCalibration(painter);
    return;
  }
  if (m_mode == Mode::Players)
  {
    DrawBackground(painter);
    DrawPlayers(painter);
    DrawToast(painter);
    return;
  }
  if (m_mode == Mode::PadTest)
  {
    DrawBackground(painter);
    DrawPadTest(painter);
    return;
  }
  if (m_mode == Mode::WiiTest)
  {
    DrawBackground(painter);
    DrawWiiTest(painter);
    return;
  }
  if (m_mode == Mode::DeviceDiag)
  {
    DrawBackground(painter);
    DrawDeviceDiag(painter);
    DrawToast(painter);
    update();  // live
    return;
  }
  if (m_mode == Mode::WiiSaves)
  {
    DrawBackground(painter);
    if (m_xmb)
      DrawHeader(painter, QString(), QString());
    else
      DrawTopBar(painter);
    DrawWiiSaves(painter);
    DrawToast(painter);
    return;
  }
  if (m_mode == Mode::Gallery)
  {
    if (m_shot_view)
    {
      painter.fillRect(rect(), Qt::black);
      DrawGallery(painter);
    }
    else if (m_xmb)
    {
      DrawXmbBackground(painter);
      DrawHeader(painter, tr("Captures"), QString());
      DrawGallery(painter);
    }
    else
    {
      DrawBackground(painter);
      DrawRail(painter);
      BeginContent(painter);
      DrawHeader(painter, tr("Captures"), QString());
      DrawGallery(painter);
      EndContent(painter);
    }
    DrawToast(painter);
    return;
  }
  if (m_mode == Mode::Stats && m_xmb)
  {
    DrawXmbBackground(painter);
    DrawHeader(painter, tr("Statistiques"), QString());
    DrawStats(painter);
    return;
  }
  if (m_mode == Mode::Stats)
  {
    DrawBackground(painter);
    DrawRail(painter);
    BeginContent(painter);
    DrawHeader(painter, tr("Statistiques"), QString());
    DrawStats(painter);
    EndContent(painter);
    return;
  }
  if (m_mode == Mode::WiiPair)
  {
    DrawBackground(painter);
    DrawTopBar(painter);
    DrawWiiPair(painter);
    DrawToast(painter);
    update();  // live status
    return;
  }
  if (m_mode == Mode::ChooseDisc)
  {
    DrawBackground(painter);
    DrawTopBar(painter);
    DrawChooseDisc(painter);
    return;
  }
  if (m_mode == Mode::ConfirmDriver)
  {
    DrawBackground(painter);
    DrawTopBar(painter);
    DrawDialog(painter,
               m_driver_busy ? tr("Installation du pilote… (confirme dans Windows)") :
                               tr("%1 branchée : installer son pilote USB ? (une seule fois)")
                                   .arg(m_driver_devices),
               {{QStringLiteral("A"), tr("Installer")}, {QStringLiteral("B"), tr("Plus tard")}});
    DrawToast(painter);
    return;
  }
  if (m_mode == Mode::ConfirmUpdate)
  {
    DrawBackground(painter);
    DrawTopBar(painter);
    DrawDialog(painter,
               m_update_busy ? tr("Téléchargement en cours…") :
                               tr("Nouvelle version disponible"),
               {{QStringLiteral("A"), tr("Installer")}, {QStringLiteral("B"), tr("Plus tard")}});
    DrawToast(painter);
    return;
  }
  if (m_mode == Mode::Memcard)
  {
    DrawBackground(painter);
    DrawMemcards(painter);
    DrawToast(painter);
    return;
  }
  if (m_mode == Mode::GameSettings)
  {
    DrawBackground(painter);
    DrawSettings(painter, 190 * height() / 1080.0);
    DrawToast(painter);
    return;
  }
  if (m_mode == Mode::Launching || m_mode == Mode::FadingOut)
  {
    // Loading screen: the cover in the middle, a spinner, then the game fades in behind.
    const qreal k = height() / 1080.0;
    DrawBackground(painter);
    // The game's disc turning, at its real size: 12 cm for the Wii, 8 cm for the GameCube
    // (the frame also holds the disc's reflection, so that the texts start below it)
    const QRectF cr((width() - 400 * k) / 2, height() / 2.0 - 300 * k, 400 * k, 470 * k);
    if (m_running_entry.game)
      DrawDisc(painter, m_running_entry, QPointF(cr.center().x(), cr.top() + 200 * k), 196 * k);
    painter.setFont(Font(true, int(36 * k), 700));
    painter.setPen(TEXT);
    painter.drawText(QRectF(0, cr.bottom() + 30 * k, width(), 50 * k), Qt::AlignCenter,
                     m_running_entry.title);
    namespace LP = VideoCommon::LoadingProgress;
    const auto phase = static_cast<LP::Phase>(LP::s_phase.load());
    const quint64 total = LP::s_total.load();
    const quint64 done = std::min<quint64>(LP::s_done.load(), total);
    if (m_mode == Mode::Launching && !m_cancelling && phase != LP::Phase::None && total > 0)
    {
      // Gauge: shader compilation, then custom textures
      const qreal fraction = static_cast<qreal>(done) / static_cast<qreal>(total);
      const QRectF bar((width() - 520 * k) / 2, cr.bottom() + 118 * k, 520 * k, 12 * k);
      painter.setFont(Font(false, int(21 * k), 500));
      painter.setPen(TEXT_SOFT);
      const QString what = phase == LP::Phase::Shaders ? tr("Compilation des shaders") :
                                                         tr("Préchargement des textures HD");
      painter.drawText(QRectF(bar.left(), bar.top() - 44 * k, bar.width(), 34 * k),
                       Qt::AlignLeft | Qt::AlignVCenter, what);
      painter.drawText(QRectF(bar.left(), bar.top() - 44 * k, bar.width(), 34 * k),
                       Qt::AlignRight | Qt::AlignVCenter,
                       QStringLiteral("%1 / %2 · %3 %")
                           .arg(done)
                           .arg(total)
                           .arg(static_cast<int>(fraction * 100)));
      painter.setPen(Qt::NoPen);
      painter.setBrush(RAISED);
      painter.drawRoundedRect(bar, bar.height() / 2, bar.height() / 2);
      if (fraction > 0)
      {
        painter.setBrush(ACCENT);
        const QRectF fill(bar.left(), bar.top(), std::max(bar.height(), bar.width() * fraction),
                          bar.height());
        painter.drawRoundedRect(fill, bar.height() / 2, bar.height() / 2);
      }
    }
    else
    {
      // spinner (the disc already turns when there is one)
      const QPointF sc(width() / 2.0, cr.bottom() + 130 * k);
      for (int i = 0; i < (m_running_entry.game ? 0 : 12); ++i)
      {
        const qreal a = i * std::numbers::pi / 6 + m_time * 5;
        QColor c = TEXT;
        c.setAlphaF(static_cast<float>(0.15 + 0.85 * (i / 11.0)));
        painter.setPen(QPen(c, 4 * k, Qt::SolidLine, Qt::RoundCap));
        painter.drawLine(QPointF(sc.x() + std::cos(a) * 12 * k, sc.y() + std::sin(a) * 12 * k),
                         QPointF(sc.x() + std::cos(a) * 22 * k, sc.y() + std::sin(a) * 22 * k));
      }
      if (m_cancelling)
      {
        painter.setFont(Font(false, int(21 * k), 500));
        painter.setPen(TEXT_SOFT);
        painter.drawText(QRectF(0, sc.y() + 40 * k, width(), 34 * k), Qt::AlignCenter,
                         tr("Retour au menu…"));
      }
    }
    if (m_mode == Mode::Launching && !m_cancelling)
      DrawHints(painter, {}, {{QStringLiteral("B"), tr("Annuler")}});
    if (m_cancelling)
    {
      QColor veil = Qt::black;
      veil.setAlphaF(static_cast<float>(0.6 * EaseInOut(std::min<qreal>(1, m_cancel_t))));
      painter.fillRect(rect(), veil);
    }
    return;
  }

  if (m_xmb)
  {
    if (m_xmb_settings)
    {
      DrawXmbBackground(painter);
      QString crumb;
      if (m_settings_cat >= 0 && m_settings_cat < static_cast<int>(m_settings.size()))
        crumb = QStringLiteral("›  ") + m_settings[m_settings_cat].name;
      DrawHeader(painter, tr("Réglages"), crumb);
      DrawSettings(painter, 104 * height() / 1080.0);
      m_hint_margin = 0;
    }
    else
    {
      DrawXmb(painter);
      if (m_mode == Mode::Library)
        DrawJumpLetter(painter);
    }
  }
  else
  {
  DrawBackground(painter);
  DrawRail(painter);
  BeginContent(painter);
  if (m_section == Section::Settings)
  {
    QString crumb;
    if (m_settings_cat >= 0 && m_settings_cat < static_cast<int>(m_settings.size()))
      crumb = QStringLiteral("›  ") + m_settings[m_settings_cat].name;
    DrawHeader(painter, tr("Réglages"), crumb);
    DrawSettings(painter, 104 * height() / 1080.0);
  }
  else if (m_section == Section::Saves || m_section == Section::Pads)
  {
    DrawLanding(painter);
  }
  else if (m_section == Section::Shots)
  {
    DrawHeader(painter, tr("Captures"), QString());
    DrawGallery(painter);
  }
  else if (m_section == Section::Stats)
  {
    DrawHeader(painter, tr("Statistiques"), QString());
    DrawStats(painter);
  }
  else if (m_section == Section::Home)
  {
    if (m_entries.empty())
    {
      DrawHeader(painter, tr("Accueil"), QString());
      DrawEmpty(painter);
    }
    else
    {
      DrawHome(painter);
    }
  }
  else if (m_view == Prefs::View::List && !m_entries.empty())
  {
    DrawHeader(painter, m_section == Section::Library ? tr("Bibliothèque") : tr("Favoris"),
               QString());
    DrawList(painter);
  }
  else
  {
    DrawGrid(painter);
  }
  if (m_mode == Mode::Library)
    DrawJumpLetter(painter);
  EndContent(painter);
  }

  if (m_mode == Mode::Menu)
    DrawMenu(painter);
  else if (m_mode == Mode::ConfirmQuit)
    DrawDialog(painter, tr("Quitter Dolphin ?"),
               {{QStringLiteral("A"), tr("Quitter")}, {QStringLiteral("B"), tr("Annuler")}});
  DrawToast(painter);
  if (m_fade_in < 1)
  {
    QColor veil = Qt::black;
    veil.setAlphaF(static_cast<float>(1 - EaseInOut(m_fade_in)));
    painter.fillRect(rect(), veil);
  }
}

// ================================================================== background effects

void BigPictureWindow::DrawBackdrop(QPainter& painter, const QColor& c0q, const QColor& c1q,
                                    const QColor& glow, qreal strength, bool ribbon)
{
  // The whole background in one small picture, computed in floating point then stretched by
  // one smooth pass: cheap even in 4K, and no steps in the dark shades (fine noise is added
  // before rounding to 8 bits).
  const qreal W = QWidget::width(), H = height();
  const float t = static_cast<float>(m_time);
  const int BH = 300;
  const int BW = std::clamp(static_cast<int>(BH * W / std::max<qreal>(1, H)), 160, 960);
  const float aspect = static_cast<float>(BW) / BH;

  struct Blob
  {
    float x, y, r, a, c[3];
  };
  const QColor second = Shifted(glow, 0.10), third = Shifted(glow, -0.08);
  const float st = static_cast<float>(strength);
  const Blob blobs[] = {
      {0.76f + 0.05f * std::sin(t * 0.21f), 0.24f + 0.06f * std::cos(t * 0.17f), 0.62f, 0.42f * st,
       {glow.redF(), glow.greenF(), glow.blueF()}},
      {0.26f + 0.10f * std::sin(t * 0.13f + 1.0f), 0.90f + 0.05f * std::cos(t * 0.19f), 0.55f,
       0.26f * st, {second.redF(), second.greenF(), second.blueF()}},
      {0.52f + 0.20f * std::sin(t * 0.09f + 2.0f), 0.52f + 0.22f * std::cos(t * 0.11f + 1.0f), 0.40f,
       0.14f * st, {third.redF(), third.greenF(), third.blueF()}},
  };
  const float c0[3] = {c0q.redF(), c0q.greenF(), c0q.blueF()};
  const float c1[3] = {c1q.redF(), c1q.greenF(), c1q.blueF()};
  const bool flat = c0q == c1q;
  const float ink[3] = {TEXT.redF(), TEXT.greenF(), TEXT.blueF()};

  // The ribbons: per column, their upper edge and their thickness (in rows of the picture)
  constexpr int RIBBONS = 2;
  static std::vector<float> edge[RIBBONS], thick[RIBBONS], fold[RIBBONS];
  float top_min = 1e9f, bottom_max = -1e9f;
  if (ribbon)
  {
    for (int r = 0; r < RIBBONS; ++r)
    {
      edge[r].resize(BW);
      thick[r].resize(BW);
      fold[r].resize(BW);
      const float ph = r * 2.1f;
      for (int x = 0; x < BW; ++x)
      {
        const float u = (x + 0.5f) / BW;
        const float e = 0.585f + r * 0.035f + 0.085f * std::sin(u * 4.3f + t * 0.24f + ph) +
                        0.030f * std::sin(u * 9.4f - t * 0.17f + 1.3f + ph);
        const float w = (r == 0 ? 0.20f : 0.13f) *
                        (0.30f + 0.70f * (0.5f + 0.5f * std::sin(u * 3.2f - t * 0.15f + 0.7f + ph * 1.7f)));
        edge[r][x] = e * BH;
        thick[r][x] = std::max(1.5f, w * BH);
        fold[r][x] = u * 7.5f + t * 0.31f + ph;
        top_min = std::min(top_min, edge[r][x] - 4.0f);
        bottom_max = std::max(bottom_max, edge[r][x] + thick[r][x] + 1.0f);
      }
    }
  }

  ProfStage* ps_compute = new ProfStage("backdrop-compute");
  QImage buf(BW, BH, QImage::Format_RGB32);
  const quint32 frame_seed = 0x9E3779B9u ^ static_cast<quint32>(m_time * 60.0);
  const auto rows = [&](int y_begin, int y_end) {
  for (int y = y_begin; y < y_end; ++y)
  {
    quint32 seed = frame_seed + static_cast<quint32>(y) * 2654435761u;
    QRgb* row = reinterpret_cast<QRgb*>(buf.scanLine(y));
    const float v = (y + 0.5f) / BH;
    const bool in_band = ribbon && y >= top_min && y <= bottom_max;
    // The lights that reach this row
    int active[3], n_active = 0;
    for (int i = 0; i < 3; ++i)
    {
      if (st > 0 && std::abs(v - blobs[i].y) < blobs[i].r * 0.7072f)
        active[n_active++] = i;
    }
    for (int x = 0; x < BW; ++x)
    {
      const float u = (x + 0.5f) / BW;
      float c[3];
      if (flat)
      {
        c[0] = c0[0];
        c[1] = c0[1];
        c[2] = c0[2];
      }
      else
      {
        const float m = (u + v) * 0.5f;
        c[0] = c0[0] + (c1[0] - c0[0]) * m;
        c[1] = c0[1] + (c1[1] - c0[1]) * m;
        c[2] = c0[2] + (c1[2] - c0[2]) * m;
      }
      for (int k = 0; k < n_active; ++k)
      {
        const Blob& bl = blobs[active[k]];
        const float dx = (u - bl.x) * aspect, dy = v - bl.y;
        const float d2 = (dx * dx + dy * dy) / (bl.r * bl.r * 0.5f);
        if (d2 >= 1.0f)
          continue;
        const float w = (1 - d2) * (1 - d2) * bl.a;
        c[0] += (bl.c[0] - c[0]) * w;
        c[1] += (bl.c[1] - c[1]) * w;
        c[2] += (bl.c[2] - c[2]) * w;
      }
      if (in_band)
      {
        float light = 0;
        for (int r = RIBBONS - 1; r >= 0; --r)
        {
          const float d = y - edge[r][x];
          if (d < -4.0f || d > thick[r][x] + 1.0f)
            continue;
          const float gain = r == 0 ? 1.0f : 0.55f;
          // soft glow along the upper edge (the sharp thread is drawn over the picture)
          {
            const float f = 1.0f / (1.0f + d * d * 0.30f);
            light += gain * 0.20f * f * f;
          }
          // The cloth itself: lighter near the edge, with slow folds, fading out below.
          // Its borders are spread over one row, so that stretching the picture gives a
          // clean line and no steps.
          const float cover = std::clamp(d + 0.5f, 0.0f, 1.0f) *
                              std::clamp(thick[r][x] - d, 0.0f, 1.0f);
          if (cover > 0)
          {
            const float sdepth = std::clamp(d / thick[r][x], 0.0f, 1.0f);
            const float body = (1 - sdepth) * (1 - sdepth);
            // (a cheap sine: a parabola per half period)
            float ph = (fold[r][x] + sdepth * 5.2f) * 0.31830989f;
            ph -= 2.0f * std::floor(ph * 0.5f);  // 0..2
            const float half = ph < 1.0f ? ph : ph - 1.0f;
            const float sine = 4.0f * half * (1.0f - half) * (ph < 1.0f ? 1.0f : -1.0f);
            const float folds = 0.5f + 0.5f * sine;
            light += cover * gain *
                     (0.045f + 0.150f * body + 0.060f * folds * folds * (1 - sdepth));
          }
        }
        if (light > 0)
        {
          light = std::min(light, 0.6f);
          c[0] += (ink[0] - c[0]) * light;
          c[1] += (ink[1] - c[1]) * light;
          c[2] += (ink[2] - c[2]) * light;
        }
      }
      seed = seed * 1664525u + 1013904223u;
      const float noise = (seed >> 8) * (1.0f / 16777216.0f);
      const auto q = [noise](float value) {
        return std::clamp(static_cast<int>(value * 255.0f + noise), 0, 255);
      };
      row[x] = qRgb(q(c[0]), q(c[1]), q(c[2]));
    }
  }
  };
  {
    // A few threads share the rows
    const int n = std::clamp(static_cast<int>(std::thread::hardware_concurrency()) - 1, 1, 6);
    std::vector<std::thread> workers;
    for (int i = 1; i < n; ++i)
      workers.emplace_back(rows, BH * i / n, BH * (i + 1) / n);
    rows(0, BH / n);
    for (std::thread& w : workers)
      w.join();
  }
  delete ps_compute;
  ProfStage ps_scale("backdrop-scale");
  painter.save();
  painter.setRenderHint(QPainter::SmoothPixmapTransform);
  painter.setCompositionMode(QPainter::CompositionMode_Source);
  painter.drawImage(QRectF(0, 0, W, H), buf);
  painter.restore();
  if (ribbon)
  {
    // The bright thread on each ribbon's upper edge, drawn at the screen's own sharpness
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setBrush(Qt::NoBrush);
    const int n = 96;
    for (int r = RIBBONS - 1; r >= 0; --r)
    {
      const float ph = r * 2.1f;
      QPainterPath path;
      for (int i = 0; i <= n; ++i)
      {
        const float u = static_cast<float>(i) / n;
        const float e = 0.585f + r * 0.035f + 0.085f * std::sin(u * 4.3f + t * 0.24f + ph) +
                        0.030f * std::sin(u * 9.4f - t * 0.17f + 1.3f + ph);
        const QPointF p(u * W, e * H);
        if (i == 0)
          path.moveTo(p);
        else
          path.lineTo(p);
      }
      painter.setPen(QPen(WithAlpha(TEXT, r == 0 ? 0.42 : 0.24), std::max<qreal>(1.0, H / 900.0)));
      painter.drawPath(path);
    }
    painter.restore();
  }
}

void BigPictureWindow::DrawGlow(QPainter& painter, const QColor& glow, qreal strength)
{
  DrawBackdrop(painter, BG, BG, glow, strength * 0.72, false);
}

void BigPictureWindow::DrawBackground(QPainter& painter)
{
  if (m_xmb)
  {
    // The cross bar keeps its own background on every screen
    DrawXmbBackground(painter);
    return;
  }
  const qreal k = height() / 1080.0;
  const qreal t = m_time;
  const qreal W = QWidget::width(), H = height();
  QColor glow = m_ambient.isValid() ? m_ambient : ACCENT;
  if (m_tab == Tab::Settings && m_mode != Mode::Setup)
    glow = ACCENT;
  const QColor second = Shifted(glow, 0.10);

  switch (m_effect)
  {
  case Prefs::Effect::None:
    painter.fillRect(QRectF(0, 0, W, H), BG);
    break;

  case Prefs::Effect::Halo:
    DrawGlow(painter, glow, 1.0);
    break;

  case Prefs::Effect::Particles:
  {
    // Out-of-focus lights drifting up, on three depths
    DrawGlow(painter, glow, 0.6);
    constexpr int S = 64;
    const auto sprite = [](const QColor& c) {
      QImage img(S, S, QImage::Format_ARGB32_Premultiplied);
      img.fill(Qt::transparent);
      QPainter p(&img);
      QRadialGradient g(QPointF(S / 2.0, S / 2.0), S / 2.0);
      g.setColorAt(0, WithAlpha(c, 0.9));
      g.setColorAt(0.45, WithAlpha(c, 0.55));
      g.setColorAt(0.75, WithAlpha(c, 0.16));
      g.setColorAt(1, WithAlpha(c, 0));
      p.fillRect(img.rect(), g);
      return img;
    };
    const QImage sprites[] = {sprite(glow.lighter(150)), sprite(TEXT), sprite(second.lighter(140))};
    painter.save();
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    for (int i = 0; i < 84; ++i)
    {
      const qreal d = Hash01(i, 1);  // 0 = far, 1 = near
      const qreal size = (5 + d * d * 58) * k;
      const qreal speed = 0.006 + d * 0.022;
      const qreal x = std::fmod(Hash01(i, 2) + std::sin(t * (0.08 + Hash01(i, 7) * 0.16) + i) * 0.025 + 1.0,
                                1.0) * W;
      const qreal y = (1 - std::fmod(Hash01(i, 3) + t * speed, 1.0)) * (H + 2 * size) - size;
      const qreal twinkle = 0.6 + 0.4 * std::sin(t * (0.7 + Hash01(i, 5) * 1.6) + i);
      painter.setOpacity((0.52 - 0.38 * d) * twinkle);
      painter.drawImage(QRectF(x - size, y - size, 2 * size, 2 * size), sprites[i % 3]);
    }
    painter.restore();
    break;
  }

  case Prefs::Effect::Cubes:
  {
    // Solid little cubes turning in space, lit from above
    DrawGlow(painter, glow, 0.55);
    static constexpr int faces[6][4] = {{0, 4, 6, 2}, {1, 3, 7, 5}, {0, 1, 5, 4},
                                        {2, 6, 7, 3}, {0, 2, 3, 1}, {4, 5, 7, 6}};
    static constexpr qreal normals[6][3] = {{-1, 0, 0}, {1, 0, 0}, {0, -1, 0},
                                            {0, 1, 0},  {0, 0, -1}, {0, 0, 1}};
    painter.save();
    for (int i = 0; i < 10; ++i)
    {
      const qreal depth = 0.35 + Hash01(i, 7) * 0.65;
      const qreal size = (46 + Hash01(i, 8) * 96) * k * depth;
      const qreal x = std::fmod(Hash01(i, 9) + t * (0.003 + Hash01(i, 10) * 0.006), 1.0) * (W + 4 * size) -
                      2 * size;
      const qreal y = (1 - std::fmod(Hash01(i, 11) + t * (0.004 + depth * 0.008), 1.0)) * (H + 4 * size) -
                      2 * size;
      const qreal ax = t * (0.18 + Hash01(i, 12) * 0.3) + i, ay = t * (0.22 + Hash01(i, 13) * 0.3) + 2 * i;
      const auto rot = [&](qreal vx, qreal vy, qreal vz, qreal out[3]) {
        const qreal x1 = vx * std::cos(ay) + vz * std::sin(ay);
        const qreal z1 = -vx * std::sin(ay) + vz * std::cos(ay);
        out[0] = x1;
        out[1] = vy * std::cos(ax) - z1 * std::sin(ax);
        out[2] = vy * std::sin(ax) + z1 * std::cos(ax);
      };
      QPointF pts[8];
      for (int v = 0; v < 8; ++v)
      {
        qreal o[3];
        rot(v & 1 ? 1 : -1, v & 2 ? 1 : -1, v & 4 ? 1 : -1, o);
        pts[v] = QPointF(x + o[0] * size, y + o[1] * size);
      }
      const QColor base = i % 3 == 0 ? glow.lighter(130) : i % 3 == 1 ? TEXT : second.lighter(130);
      for (int f = 0; f < 6; ++f)
      {
        qreal n[3];
        rot(normals[f][0], normals[f][1], normals[f][2], n);
        if (n[2] >= 0)
          continue;  // turned away
        const qreal light = std::max<qreal>(0, -(n[0] * -0.35 + n[1] * 0.75 + n[2] * 0.56));
        QPolygonF poly;
        for (int c = 0; c < 4; ++c)
          poly << pts[faces[f][c]];
        painter.setBrush(WithAlpha(base, (0.05 + 0.17 * light) * depth));
        painter.setPen(QPen(WithAlpha(base, 0.34 * depth), 1.4 * k, Qt::SolidLine, Qt::RoundCap,
                            Qt::RoundJoin));
        painter.drawPolygon(poly);
      }
    }
    painter.restore();
    break;
  }

  case Prefs::Effect::Waves:
  {
    // Layers of water at the bottom of the screen
    DrawGlow(painter, glow, 0.6);
    painter.save();
    for (int i = 0; i < 5; ++i)
    {
      QPainterPath path;
      const qreal base = H * (0.60 + i * 0.08);
      const qreal amp = (22 + i * 9) * k;
      const qreal freq = 0.0020 / k * (1 + i * 0.22);
      const qreal phase = t * (0.30 + i * 0.10) * (i % 2 ? 1 : -1);
      for (int xi = 0; xi <= 96; ++xi)
      {
        const qreal x = W * xi / 96.0;
        const qreal y = base + std::sin(x * freq + phase) * amp +
                        std::sin(x * freq * 2.3 - phase * 0.7) * amp * 0.35;
        if (xi == 0)
          path.moveTo(x, y);
        else
          path.lineTo(x, y);
      }
      const QColor c = i % 2 ? glow.lighter(125) : second.lighter(125);
      painter.setBrush(Qt::NoBrush);
      painter.setPen(QPen(WithAlpha(c, 0.22 + 0.04 * i), (1.6 + i * 0.3) * k));
      painter.drawPath(path);
      path.lineTo(W, H);
      path.lineTo(0, H);
      path.closeSubpath();
      QLinearGradient g(0, base - amp, 0, H);
      g.setColorAt(0, WithAlpha(c, 0.10 + 0.02 * i));
      g.setColorAt(1, WithAlpha(c, 0.01));
      painter.fillPath(path, g);
    }
    painter.restore();
    break;
  }

  case Prefs::Effect::Cube3D:
  {
    DrawGlow(painter, glow, 0.55);
    // Big wireframe cube slowly turning, like the GameCube BIOS menu.
    const qreal ax = t * 0.21, ay = t * 0.33;
    const QPointF centre(W * 0.72, H * 0.42);
    const qreal size = 260 * k;
    const auto project = [&](qreal x, qreal y, qreal z, qreal s) {
      const qreal x1 = x * std::cos(ay) + z * std::sin(ay);
      const qreal z1 = -x * std::sin(ay) + z * std::cos(ay);
      const qreal y1 = y * std::cos(ax) - z1 * std::sin(ax);
      const qreal z2 = y * std::sin(ax) + z1 * std::cos(ax);
      const qreal persp = 3.2 / (3.2 + z2);
      return QPointF(centre.x() + x1 * s * persp, centre.y() + y1 * s * persp);
    };
    static constexpr int edges[12][2] = {{0, 1}, {1, 3}, {3, 2}, {2, 0}, {4, 5}, {5, 7},
                                         {7, 6}, {6, 4}, {0, 4}, {1, 5}, {2, 6}, {3, 7}};
    for (int pass = 0; pass < 2; ++pass)
    {
      const qreal s = pass == 0 ? size : size * 0.42;
      QPointF pts[8];
      for (int v = 0; v < 8; ++v)
        pts[v] = project(v & 1 ? 1 : -1, v & 2 ? 1 : -1, v & 4 ? 1 : -1, s);
      painter.setPen(QPen(WithAlpha(pass == 0 ? TEXT : glow.lighter(130), pass == 0 ? 0.10 : 0.26),
                          (pass == 0 ? 2.0 : 3.0) * k, Qt::SolidLine, Qt::RoundCap));
      for (const auto& e : edges)
        painter.drawLine(pts[e[0]], pts[e[1]]);
    }
    break;
  }

  case Prefs::Effect::Ribbons:
  {
    // Slow ribbons of light crossing the screen
    DrawGlow(painter, glow, 0.5);
    painter.save();
    painter.translate(W / 2, H / 2);
    painter.rotate(-11);
    painter.translate(-W / 2, -H / 2);
    const QColor cols[] = {glow.lighter(135), second.lighter(135), ACCENT_SOFT, Shifted(glow, -0.1).lighter(135)};
    for (int i = 0; i < 4; ++i)
    {
      const qreal cy = H * (0.20 + 0.20 * i);
      const qreal f = 0.0016 / k * (1 + i * 0.18);
      const qreal s = 0.16 + 0.05 * i;
      QPolygonF top, bottom;
      for (int xi = -8; xi <= 104; ++xi)
      {
        const qreal x = W * xi / 96.0;
        const qreal y = cy + std::sin(x * f + t * s + i * 1.7) * 90 * k +
                        std::sin(x * f * 0.5 - t * s * 0.6 + i) * 60 * k;
        const qreal th = (46 + 34 * std::sin(x * f * 0.7 + t * 0.3 + i * 2.0)) * k;
        top << QPointF(x, y);
        bottom.prepend(QPointF(x, y + th));
      }
      QPainterPath path;
      path.addPolygon(top + bottom);
      path.closeSubpath();
      QLinearGradient g(0, 0, W, 0);
      g.setColorAt(0, WithAlpha(cols[i], 0));
      g.setColorAt(0.35 + 0.1 * std::sin(t * 0.1 + i), WithAlpha(cols[i], 0.24));
      g.setColorAt(0.8, WithAlpha(cols[i], 0.10));
      g.setColorAt(1, WithAlpha(cols[i], 0));
      painter.fillPath(path, g);
    }
    painter.restore();
    break;
  }

  case Prefs::Effect::Grid:
  {
    // A floor of lines running towards the horizon
    DrawGlow(painter, glow, 0.5);
    const qreal horizon = H * 0.56;
    const qreal vx = W * 0.60;
    const QColor c = glow.lighter(140);
    painter.save();
    QLinearGradient hz(0, horizon - 120 * k, 0, horizon + 40 * k);
    hz.setColorAt(0, WithAlpha(c, 0));
    hz.setColorAt(0.75, WithAlpha(c, 0.16));
    hz.setColorAt(1, WithAlpha(c, 0));
    painter.fillRect(QRectF(0, horizon - 120 * k, W, 160 * k), hz);
    painter.setClipRect(QRectF(0, horizon, W, H - horizon));
    for (int j = -22; j <= 22; ++j)
    {
      QLinearGradient lg(0, horizon, 0, H);
      lg.setColorAt(0, WithAlpha(c, 0));
      lg.setColorAt(1, WithAlpha(c, 0.20));
      painter.setPen(QPen(QBrush(lg), 1.5 * k));
      painter.drawLine(QPointF(vx + j * 6 * k, horizon), QPointF(vx + j * 300 * k, H));
    }
    constexpr int ROWS = 14;
    const qreal move = std::fmod(t * 0.35, 1.0);
    for (int n = 0; n < ROWS; ++n)
    {
      const qreal d = (n + move) / ROWS;
      const qreal y = horizon + (H - horizon) * d * d;
      painter.setPen(QPen(WithAlpha(c, 0.22 * d), 1.5 * k));
      painter.drawLine(QPointF(0, y), QPointF(W, y));
    }
    painter.restore();
    break;
  }

  case Prefs::Effect::Stars:
  {
    // Flying slowly through a field of stars
    DrawGlow(painter, glow, 0.6);
    const QPointF c(W * 0.60, H * 0.45);
    const qreal reach = std::hypot(W, H) * 0.62;
    painter.save();
    for (int i = 0; i < 170; ++i)
    {
      const qreal a = Hash01(i, 2) * 2 * std::numbers::pi;
      const qreal phase = std::fmod(Hash01(i, 3) + t * (0.02 + Hash01(i, 4) * 0.06), 1.0);
      const qreal r0 = phase * phase * reach, r1 = r0 * (1 + 0.004 + 0.022 * phase);
      const QPointF dir(std::cos(a), std::sin(a));
      const QColor col = i % 5 == 0 ? glow.lighter(160) : TEXT;
      painter.setPen(QPen(WithAlpha(col, 0.15 + 0.6 * phase), (1.2 + 2.6 * phase) * k, Qt::SolidLine,
                          Qt::RoundCap));
      painter.drawLine(c + dir * r0, c + dir * r1);
    }
    painter.restore();
    break;
  }
  }
}

void BigPictureWindow::DrawIntro(QPainter& painter)
{
  if (Prefs::GetIntroStyle() == Prefs::IntroStyle::GameCube)
  {
    DrawIntroGameCube(painter);
    return;
  }
  const qreal k = height() / 1080.0;
  const qreal t = m_intro_t;
  const QPointF c(width() / 2.0, height() / 2.0 - 40 * k);

  // Soft glow growing behind the cube
  QRadialGradient g(c, 520 * k * (0.6 + 0.4 * EaseOut(t / 0.5)));
  QColor inner = ACCENT;
  inner.setAlphaF(static_cast<float>(0.30 * EaseOut(t / 0.4) * (1 - EaseInOut((t - 0.8) / 0.2))));
  QColor outer = ACCENT;
  outer.setAlphaF(0.0f);
  g.setColorAt(0, inner);
  g.setColorAt(1, outer);
  painter.fillRect(rect(), g);

  // The cube draws itself, then turns a quarter and settles.
  const qreal draw = EaseInOut(t / 0.45);
  const qreal spin = EaseOut((t - 0.25) / 0.35);
  const qreal size = 230 * k * (0.85 + 0.15 * spin);
  painter.save();
  painter.translate(c);
  painter.rotate(-90 * (1 - spin));
  QPen pen(TEXT, 7 * k);
  pen.setJoinStyle(Qt::RoundJoin);
  pen.setCapStyle(Qt::RoundCap);
  const QPainterPath cube = CubePath(size);
  const qreal len = cube.length() / pen.widthF();
  pen.setDashPattern({len * draw + 0.001, len + 1});
  painter.setPen(pen);
  painter.setOpacity(1 - EaseInOut((t - 0.85) / 0.15));
  painter.drawPath(cube);
  painter.restore();

  // Title
  const qreal title_a = EaseOut((t - 0.42) / 0.25) * (1 - EaseInOut((t - 0.85) / 0.15));
  QFont title = Font(true, int(84 * k), 700);
  title.setLetterSpacing(QFont::AbsoluteSpacing, -2 * k);
  painter.setFont(LogoFont(int(84 * k)));
  painter.setOpacity(title_a);
  painter.setPen(TEXT);
  painter.drawText(QRectF(0, c.y() + 170 * k + (1 - title_a) * 20 * k, width(), 100 * k),
                   Qt::AlignHCenter | Qt::AlignTop, QStringLiteral("Dolphin"));
  QFont sub = Font(false, int(22 * k), 600);
  sub.setLetterSpacing(QFont::AbsoluteSpacing, 4 * k);
  painter.setFont(sub);
  painter.setPen(ACCENT_SOFT);
  painter.drawText(QRectF(0, c.y() + 272 * k, width(), 40 * k), Qt::AlignHCenter,
                   tr("MODE MANETTE"));
  painter.setOpacity(1);
}

// ================================================================== library screens

void BigPictureWindow::DrawTopBar(QPainter& painter)
{
  const qreal k = height() / 1080.0;
  const qreal cy = 84 * k;

  // Logo: cube outline + name
  painter.save();
  painter.translate(100 * k, cy);
  QPen pen(TEXT, 2.5 * k);
  pen.setJoinStyle(Qt::RoundJoin);
  painter.setPen(pen);
  painter.setBrush(Qt::NoBrush);
  painter.drawPath(CubePath(38 * k));
  painter.restore();
  painter.setFont(LogoFont(int(30 * k)));
  painter.setPen(TEXT);
  painter.drawText(QRectF(136 * k, cy - 30 * k, 400 * k, 60 * k), Qt::AlignVCenter,
                   QStringLiteral("Dolphin"));

  // Clock
  const QString clock = QTime::currentTime().toString(QStringLiteral("HH:mm"));
  const QFont clock_font = Font(true, int(26 * k), 500);
  painter.setFont(clock_font);
  painter.setPen(TEXT);
  const qreal clock_w = QFontMetricsF(clock_font).horizontalAdvance(clock);
  const qreal clock_x = width() - 80 * k - clock_w;
  painter.drawText(QRectF(clock_x, cy - 30 * k, clock_w + 4, 60 * k), Qt::AlignVCenter, clock);

  DrawControllerChips(painter, clock_x - 28 * k, cy);
}

void BigPictureWindow::DrawHero(QPainter& painter, const Entry& sel, qreal left, qreal top,
                                qreal max_width)
{
  const qreal k = height() / 1080.0;
  const qreal e = EaseOut(m_hero_t);
  painter.save();
  painter.setOpacity(e);
  painter.translate((1 - e) * 26 * k, 0);

  qreal y = top;
  QStringList meta;
  const auto platform = sel.game->GetPlatform();
  meta << ((platform == DiscIO::Platform::WiiDisc || platform == DiscIO::Platform::WiiWAD) ?
               QStringLiteral("WII") :
               QStringLiteral("GAMECUBE"));
  const QString region = RegionName(sel.game->GetRegion()).toUpper();
  if (!region.isEmpty())
    meta << region;
  if (!sel.game->GetGameID().empty())
    meta << QString::fromStdString(sel.game->GetGameID());
  QFont meta_font = Font(false, int(18 * k), 600);
  meta_font.setLetterSpacing(QFont::AbsoluteSpacing, 1.5 * k);
  painter.setFont(meta_font);
  painter.setPen(ACCENT_SOFT);
  painter.drawText(QRectF(left, y, max_width, 28 * k), Qt::AlignVCenter,
                   meta.join(QStringLiteral("   ·   ")));
  y += 40 * k;

  const QString maker = QString::fromStdString(sel.game->GetLongMaker()).trimmed();
  const QString desc =
      QString::fromStdString(sel.game->GetDescription(UICommon::GameFile::Variant::LongAndNotCustom))
          .simplified();
  const bool has_desc = !maker.isEmpty() || !desc.isEmpty();

  // Title: up to two lines, shrinks if needed (a bit more with the description line, so the
  // buttons stay above the shelf).
  const QRectF title_box(left, y, max_width, (has_desc ? 140 : 170) * k);
  int title_px = int(76 * k);
  QFont title_font = Font(true, title_px, 700);
  title_font.setLetterSpacing(QFont::AbsoluteSpacing, -2 * k);
  QRectF needed;
  for (;;)
  {
    needed = QFontMetricsF(title_font)
                 .boundingRect(title_box, Qt::TextWordWrap | Qt::AlignLeft | Qt::AlignTop,
                               sel.title);
    if (needed.height() <= title_box.height() || title_px <= int(44 * k))
      break;
    title_px -= std::max(1, int(4 * k));
    title_font.setPixelSize(title_px);
  }
  painter.setFont(title_font);
  painter.setPen(TEXT);
  painter.drawText(title_box, Qt::TextWordWrap | Qt::AlignLeft | Qt::AlignTop, sel.title);
  y += std::min(needed.height(), title_box.height()) + 18 * k;

  painter.setFont(Font(false, int(22 * k), 400));
  painter.setPen(TEXT_SOFT);
  painter.drawText(QRectF(left, y, max_width, 32 * k), Qt::AlignVCenter, PlayInfo(sel));
  y += 44 * k;

  // The game's own short description, as on the console's menu: one line
  if (has_desc)
  {
    const QFont maker_font = Font(false, int(18 * k), 700);
    const QFont desc_font = Font(false, int(20 * k), 400);
    qreal x = left;
    if (!maker.isEmpty())
    {
      const QString m = maker.toUpper();
      painter.setFont(maker_font);
      painter.setPen(TEXT);
      painter.drawText(QRectF(x, y, max_width, 28 * k), Qt::AlignLeft | Qt::AlignVCenter, m);
      x += QFontMetricsF(maker_font).horizontalAdvance(m) + 18 * k;
    }
    if (!desc.isEmpty() && x < left + max_width - 80 * k)
    {
      painter.setFont(desc_font);
      painter.setPen(TEXT_SOFT);
      const qreal w = left + max_width - x;
      painter.drawText(QRectF(x, y, w, 28 * k), Qt::AlignLeft | Qt::AlignVCenter,
                       QFontMetricsF(desc_font).elidedText(desc, Qt::ElideRight, w));
    }
    y += 42 * k;
  }
  else
  {
    y += 8 * k;
  }

  qreal bx = left;
  const auto buttons = HeroButtons(sel);
  for (size_t i = 0; i < buttons.size(); ++i)
  {
    const int b = buttons[i];
    qreal w = 0;
    const qreal h = 68 * k;
    if (b == HERO_RESUME)
    {
      // Main button with the picture of the saved moment
      const QFont f1 = Font(false, int(22 * k), 600);
      const QFont f2 = Font(false, int(14 * k), 500);
      const QDateTime when = QFileInfo(ResumeStatePath(sel.game->GetGameID())).lastModified();
      const QString sub = tr("Sauvegarde auto · %1").arg(UiLocale().toString(when, QStringLiteral("d MMM, HH:mm")));
      const qreal tw = std::max(QFontMetricsF(f1).horizontalAdvance(tr("Reprendre")),
                                QFontMetricsF(f2).horizontalAdvance(sub));
      w = 10 * k + 84 * k + 12 * k + 36 * k + 12 * k + tw + 26 * k;
      const QRectF r(bx, y, w, h);
      w = DrawPillButton(painter, bx, y, QString(), QString(), true, 1.0, w);
      const QRectF thumb(bx + 10 * k, y + 10 * k, 84 * k, h - 20 * k);
      painter.save();
      QPainterPath clip;
      clip.addRoundedRect(thumb, 10 * k, 10 * k);
      painter.setClipPath(clip);
      const QPixmap& shot = ResumeShot(sel);
      if (!shot.isNull())
        painter.drawPixmap(thumb, shot, QRectF(shot.rect()));
      else
        painter.fillRect(thumb, SURFACE);
      painter.restore();
      DrawIcon(painter, QStringLiteral("A"),
               QRectF(thumb.right() + 12 * k, y + (h - 36 * k) / 2, 36 * k, 36 * k));
      const qreal tx = thumb.right() + 12 * k + 36 * k + 12 * k;
      painter.setPen(BG);
      painter.setFont(f1);
      painter.drawText(QRectF(tx, y + 8 * k, tw + 4, 30 * k), Qt::AlignVCenter, tr("Reprendre"));
      painter.setFont(f2);
      QColor sub_col = BG;
      sub_col.setAlphaF(0.75f);
      painter.setPen(sub_col);
      painter.drawText(QRectF(tx, y + 36 * k, tw + 4, 22 * k), Qt::AlignVCenter, sub);
      (void)r;
    }
    else
    {
      const bool primary = b == HERO_PLAY;
      const QString icon = b == HERO_PLAY ? QStringLiteral("A") :
                           b == HERO_NEW  ? QString() :
                           b == HERO_SETTINGS ? QStringLiteral("X") :
                                                QStringLiteral("Y");
      const QString label = b == HERO_PLAY     ? tr("Jouer") :
                            b == HERO_NEW      ? tr("Nouvelle partie") :
                            b == HERO_SETTINGS ? tr("Réglages") :
                            m_favorites.contains(sel.path) ? tr("Retirer des favoris") :
                                                             tr("Favori");
      w = DrawPillButton(painter, bx, y, icon, label, primary);
    }
    AddHit(QRectF(bx, y, w, h), [this, i] {
      m_hero_focus = true;
      m_hero_button = static_cast<int>(i);
      HandleAction(Action::Accept);
    });
    if (m_hero_focus && static_cast<int>(i) == m_hero_button)
    {
      painter.setPen(QPen(ACCENT_SOFT, 3 * k));
      painter.setBrush(Qt::NoBrush);
      painter.drawRoundedRect(QRectF(bx, y, w, h).adjusted(-6 * k, -6 * k, 6 * k, 6 * k), 21 * k,
                              21 * k);
    }
    bx += w + 14 * k;
  }
  painter.restore();
}

static void DrawStar(QPainter& painter, const QPointF& c, qreal k)
{
  QPainterPath star;
  for (int p = 0; p < 10; ++p)
  {
    const qreal rad = (p % 2 ? 4.5 : 10) * k;
    const qreal ang = -std::numbers::pi / 2 + p * std::numbers::pi / 5;
    const QPointF pt(c.x() + rad * std::cos(ang), c.y() + rad * std::sin(ang));
    if (p == 0)
      star.moveTo(pt);
    else
      star.lineTo(pt);
  }
  star.closeSubpath();
  painter.setPen(Qt::NoPen);
  painter.setBrush(QColor(13, 11, 26, 200));
  painter.drawEllipse(c, 16 * k, 16 * k);
  painter.setBrush(WARN);
  painter.drawPath(star);
}

void BigPictureWindow::DrawCoverShelf(QPainter& painter)
{
  const qreal k = height() / 1080.0;
  const qreal left = 80 * k;
  const Entry* sel = Selected();
  if (!sel)
    return;

  const bool resume = HasResume(*sel);
  DrawHero(painter, *sel, left, 216 * k, resume ? 1000 * k : 1150 * k);
  if (resume)
  {
    const qreal chh = 388 * k, cw = chh * ResumeAspect(*sel);
    DrawResumeCard(painter, *sel, QRectF(width() - 80 * k - cw, 168 * k, cw, chh));
  }

  // ---- Shelf
  const qreal label_y = 576 * k;
  const QString tab_title = m_tab == Tab::Recent    ? tr("Récemment joués") :
                            m_tab == Tab::Favorites ? tr("Favoris") :
                                                      tr("Tous les jeux");
  const QFont label_font = Font(true, int(28 * k), 600);
  painter.setFont(label_font);
  painter.setPen(TEXT);
  painter.drawText(QRectF(left, label_y, 800 * k, 40 * k), Qt::AlignVCenter, tab_title);
  const qreal lw = QFontMetricsF(label_font).horizontalAdvance(tab_title);
  painter.setFont(Font(false, int(20 * k), 400));
  painter.setPen(TEXT_DIM);
  painter.drawText(QRectF(left + lw + 14 * k, label_y + 3 * k, 800 * k, 40 * k), Qt::AlignVCenter,
                   tr("%1 / %2").arg(m_selected + 1).arg(m_entries.size()));

  // Sort order, on the right
  if (m_tab != Tab::Recent)
  {
    const int sort = Settings::GetQSettings().value(QStringLiteral("bigpicture/sort"), 0).toInt();
    const QString names[] = {tr("Nom"), tr("Dernière partie"), tr("Temps de jeu")};
    const QString current = names[std::clamp(sort, 0, 2)];
    const QFont bold = Font(false, int(18 * k), 600);
    const qreal bw = QFontMetricsF(bold).horizontalAdvance(current) + 32 * k;
    const qreal right = width() - 80 * k;
    const QRectF chip(right - bw, label_y + 4 * k, bw, 34 * k);
    painter.setPen(QPen(LINE, 1 * k));
    painter.setBrush(SURFACE);
    painter.drawRoundedRect(chip, 14 * k, 14 * k);
    painter.setFont(bold);
    painter.setPen(TEXT);
    painter.drawText(chip, Qt::AlignCenter, current);
    const QFont normal = Font(false, int(18 * k), 500);
    painter.setFont(normal);
    painter.setPen(TEXT_SOFT);
    const QString label = tr("Trier :");
    const qreal lw2 = QFontMetricsF(normal).horizontalAdvance(label);
    painter.drawText(QRectF(chip.left() - 12 * k - lw2, chip.top(), lw2 + 2, chip.height()),
                     Qt::AlignVCenter, label);
    DrawIcon(painter, QStringLiteral("Z"),
             QRectF(chip.left() - 12 * k - lw2 - 46 * k, chip.center().y() - 17 * k, 36 * k,
                    34 * k));
  }

  const qreal cw = 220 * k, ch = 308 * k;
  const qreal extra_w = 30 * k, extra_h = 42 * k;
  const qreal gap = 28 * k;
  const qreal step = cw + gap;
  const qreal bottom = 985 * k;
  const int count = static_cast<int>(m_entries.size());

  painter.save();
  painter.setClipRect(QRectF(0, 600 * k, width(), 400 * k));
  const int first = std::max(0, int(m_scroll * k / step) - 1);
  const int visible = int(width() / step) + 3;
  qreal offset = 0;  // extra width of focused covers before "first"
  for (int i = 0; i < first && i < count; ++i)
    offset += EaseOut(m_focus[i]) * extra_w;

  for (int i = first; i < std::min(count, first + visible); ++i)
  {
    const Entry& e = m_entries[i];
    const qreal f = EaseOut(m_focus[i]);
    const qreal w = cw + extra_w * f;
    const qreal h = ch + extra_h * f;
    const qreal x = left + i * step - m_scroll * k + offset;
    offset += f * extra_w;
    const QRectF r(x, bottom - h, w, h);
    if (r.right() < 0 || r.left() > width())
      continue;
    AddHit(r, [this, i] { ClickEntry(i); });

    // Shadow under the focused cover
    if (f > 0.01)
    {
      QRadialGradient sh(QPointF(r.center().x(), r.bottom()), r.width() * 0.8);
      QColor sc = m_ambient.isValid() ? m_ambient : ACCENT;
      sc.setAlphaF(static_cast<float>(0.35 * f));
      QColor so = sc;
      so.setAlphaF(0.0f);
      sh.setColorAt(0, sc);
      sh.setColorAt(1, so);
      painter.fillRect(r.adjusted(-60 * k, r.height() * 0.5, 60 * k, 40 * k), sh);
    }

    QPainterPath clip;
    clip.addRoundedRect(r, 16 * k, 16 * k);
    painter.setOpacity(0.72 + 0.28 * f);
    const QPixmap cover = CoverFor(e, QSize(int(cw + extra_w), int(ch + extra_h)));
    if (!cover.isNull())
    {
      painter.save();
      painter.setClipPath(clip, Qt::IntersectClip);
      painter.drawPixmap(r, cover, QRectF(cover.rect()));
      painter.restore();
    }
    else
    {
      painter.fillPath(clip, RAISED);
      const QPixmap banner = BannerFor(e, QSize(int(w - 28 * k), int((w - 28 * k) / 3)));
      if (!banner.isNull())
        painter.drawPixmap(QPointF(r.left() + 14 * k, r.top() + 18 * k), banner);
      painter.setFont(Font(true, int(24 * k), 700));
      painter.setPen(TEXT);
      painter.drawText(r.adjusted(20 * k, 20 * k, -20 * k, -20 * k),
                       Qt::AlignLeft | Qt::AlignBottom | Qt::TextWordWrap, e.title);
    }
    painter.setOpacity(1.0);
    if (m_favorites.contains(e.path))
      DrawStar(painter, QPointF(r.right() - 26 * k, r.top() + 26 * k), k);
    {
      // "HD" when a texture pack is installed for this game
      const QString id = QString::fromStdString(e.game->GetGameID());
      auto hd = m_hd_known.find(id);
      if (hd == m_hd_known.end())
        hd = m_hd_known.insert(id, HasTexturePack(e.game->GetGameID()));
      if (hd.value())
      {
        const QRectF chip(r.left() + 10 * k, r.top() + 10 * k, 44 * k, 26 * k);
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(10, 8, 20, 200));
        painter.drawRoundedRect(chip, 8 * k, 8 * k);
        painter.setFont(Font(false, int(14 * k), 800));
        painter.setPen(QColor(255, 255, 255));
        painter.drawText(chip, Qt::AlignCenter, QStringLiteral("HD"));
      }
    }
    if (f > 0.01)
    {
      const qreal pulse = 0.75 + 0.25 * std::sin(m_time * 3.2);
      QColor ring = TEXT;
      ring.setAlphaF(static_cast<float>(f * pulse));
      painter.setBrush(Qt::NoBrush);
      painter.setPen(QPen(ring, 4 * k));
      const qreal grow = 9 * k * f;
      painter.drawRoundedRect(r.adjusted(-grow, -grow, grow, grow), 22 * k, 22 * k);
    }
  }
  painter.restore();

  if (m_mode == Mode::Library)
  {
    const bool can_resume = HasResume(*sel);
    DrawHints(painter, {{QStringLiteral("Control_Stick"), tr("Naviguer")}, {QStringLiteral("C-Stick"), tr("Rapide")}},
              {{QStringLiteral("A"), m_hero_focus ? tr("Valider") :
                                     can_resume   ? tr("Reprendre") :
                                                    tr("Jouer")},
               {QStringLiteral("Y"), tr("Favori")},
               {QStringLiteral("B"), tr("Quitter")},
               {QStringLiteral("Start-Pause"), tr("Menu")}});
  }
}

void BigPictureWindow::DrawList(QPainter& painter)
{
  const qreal k = height() / 1080.0;
  const Entry* sel = Selected();
  if (!sel)
    return;

  // ---- Left: list of banners
  const qreal left = 80 * k;
  const qreal top = 170 * k;
  const qreal list_w = 1000 * k;
  const qreal row_h = 112 * k;
  const qreal view_h = height() - top - 110 * k;
  const int count = static_cast<int>(m_entries.size());

  painter.save();
  painter.setClipRect(QRectF(0, top - 10 * k, left + list_w + 40 * k, view_h + 20 * k));
  const int first = std::max(0, int(m_list_scroll) - 1);
  const int last = std::min(count, first + int(view_h / row_h) + 3);
  for (int i = first; i < last; ++i)
  {
    const Entry& e = m_entries[i];
    const qreal f = EaseOut(m_focus[i]);
    const qreal y = top + (i - m_list_scroll) * row_h;
    const QRectF r(left + f * 14 * k, y + 6 * k, list_w - f * 14 * k, row_h - 12 * k);
    AddHit(r.intersected(QRectF(0, top - 10 * k, left + list_w + 40 * k, view_h + 20 * k)),
           [this, i] { ClickEntry(i); });

    painter.setPen(Qt::NoPen);
    QColor bg = RAISED;
    bg.setAlphaF(static_cast<float>(0.45 + 0.55 * f));
    painter.setBrush(bg);
    painter.drawRoundedRect(r, 16 * k, 16 * k);

    // Banner (96x32 in the game, shown 3x)
    const QSizeF bsize(240 * k, 80 * k);
    const QRectF br(r.left() + 10 * k, r.center().y() - bsize.height() / 2, bsize.width(),
                    bsize.height());
    const QPixmap banner = BannerFor(e, bsize.toSize());
    QPainterPath bclip;
    bclip.addRoundedRect(br, 10 * k, 10 * k);
    painter.save();
    painter.setClipPath(bclip, Qt::IntersectClip);
    if (!banner.isNull())
      painter.drawPixmap(br, banner, QRectF(banner.rect()));
    else
      painter.fillRect(br, SURFACE_DEEP);
    painter.restore();

    painter.setOpacity(0.75 + 0.25 * f);
    painter.setFont(Font(true, int(26 * k), 600));
    painter.setPen(TEXT);
    const QFontMetricsF tfm(painter.font());
    const qreal text_x = br.right() + 26 * k;
    painter.drawText(QRectF(text_x, r.top() + 16 * k, r.right() - text_x - 70 * k, 40 * k),
                     Qt::AlignVCenter,
                     tfm.elidedText(e.title, Qt::ElideRight, r.right() - text_x - 70 * k));
    QStringList meta;
    const auto platform = e.game->GetPlatform();
    meta << ((platform == DiscIO::Platform::WiiDisc || platform == DiscIO::Platform::WiiWAD) ?
                 QStringLiteral("Wii") :
                 QStringLiteral("GameCube"));
    const QString region = RegionName(e.game->GetRegion());
    if (!region.isEmpty())
      meta << region;
    if (e.discs.size() > 1)
      meta << tr("%1 disques").arg(e.discs.size());
    painter.setFont(Font(false, int(19 * k), 400));
    painter.setPen(TEXT_SOFT);
    painter.drawText(QRectF(text_x, r.top() + 56 * k, 600 * k, 30 * k), Qt::AlignVCenter,
                     meta.join(QStringLiteral("  ·  ")));
    painter.setOpacity(1);
    if (m_favorites.contains(e.path))
      DrawStar(painter, QPointF(r.right() - 34 * k, r.center().y()), k);

    if (f > 0.01)
    {
      const qreal pulse = 0.75 + 0.25 * std::sin(m_time * 3.2);
      QColor ring = TEXT;
      ring.setAlphaF(static_cast<float>(f * pulse));
      painter.setBrush(Qt::NoBrush);
      painter.setPen(QPen(ring, 3.5 * k));
      painter.drawRoundedRect(r.adjusted(-3 * k, -3 * k, 3 * k, 3 * k), 18 * k, 18 * k);
    }
  }
  painter.restore();

  // Scrollbar
  if (count > 1)
  {
    const qreal track_x = left + list_w + 22 * k;
    painter.setPen(Qt::NoPen);
    painter.setBrush(SURFACE);
    painter.drawRoundedRect(QRectF(track_x, top, 6 * k, view_h), 3 * k, 3 * k);
    const qreal thumb_h = std::max<qreal>(40 * k, view_h * std::min(1.0, (view_h / row_h) / count));
    const qreal thumb_y = top + (view_h - thumb_h) * m_selected / std::max(1, count - 1);
    painter.setBrush(TEXT_DIM);
    painter.drawRoundedRect(QRectF(track_x, thumb_y, 6 * k, thumb_h), 3 * k, 3 * k);
  }

  // ---- Right: details of the selected game (no cover: the list already shows the banners)
  const qreal px = left + list_w + 80 * k;
  const qreal pw = width() - px - 80 * k;
  qreal y = top + 10 * k;
  if (HasResume(*sel))
  {
    // The resume point, like the covers view
    const QPixmap& shot = ResumeShot(*sel);
    const qreal aspect = shot.isNull() ? 16.0 / 9.0 : qreal(shot.width()) / shot.height();
    const qreal ch = std::min<qreal>(pw / aspect, 400 * k);
    const QRectF card(px, y, ch * aspect, ch);
    DrawResumeCard(painter, *sel, card);
    y = card.bottom() + 30 * k;
  }

  const qreal e = EaseOut(m_hero_t);
  painter.save();
  painter.setOpacity(e);
  painter.translate((1 - e) * 22 * k, 0);
  QFont tf = Font(true, int(36 * k), 700);
  painter.setFont(tf);
  painter.setPen(TEXT);
  const QRectF tbox(px, y, pw, 96 * k);
  painter.drawText(tbox, Qt::TextWordWrap | Qt::AlignLeft | Qt::AlignTop, sel->title);
  y += std::min<qreal>(QFontMetricsF(tf)
                           .boundingRect(tbox, Qt::TextWordWrap | Qt::AlignLeft, sel->title)
                           .height(),
                       96 * k) +
       10 * k;
  painter.setFont(Font(false, int(19 * k), 400));
  painter.setPen(TEXT_SOFT);
  painter.drawText(QRectF(px, y, pw, 30 * k), Qt::AlignLeft | Qt::AlignVCenter, PlayInfo(*sel));
  y += 46 * k;

  // The game's own short description, as on the console's menu
  const QString maker = QString::fromStdString(sel->game->GetLongMaker()).trimmed();
  const QString desc = QString::fromStdString(
                           sel->game->GetDescription(UICommon::GameFile::Variant::LongAndNotCustom))
                           .simplified();
  if (!maker.isEmpty())
  {
    painter.setFont(Font(false, int(19 * k), 600));
    painter.setPen(TEXT);
    painter.drawText(QRectF(px, y, pw, 28 * k), Qt::AlignLeft | Qt::AlignVCenter, maker);
    y += 34 * k;
  }
  if (!desc.isEmpty())
  {
    painter.setFont(Font(false, int(20 * k), 400));
    painter.setPen(TEXT_SOFT);
    const QRectF dbox(px, y, pw, std::max<qreal>(0, height() - 130 * k - y));
    painter.drawText(dbox, Qt::TextWordWrap | Qt::AlignLeft | Qt::AlignTop, desc);
  }
  painter.restore();

  if (m_mode == Mode::Library)
  {
    DrawHints(painter,
              {{QStringLiteral("Control_Stick-U"), QString()},
               {QStringLiteral("Control_Stick-D"), tr("Naviguer")},
               {QStringLiteral("C-Stick"), tr("Rapide")}},
              {{QStringLiteral("A"), HasResume(*sel) ? tr("Reprendre") : tr("Jouer")},
               {QStringLiteral("Y"), tr("Favori")},
               {QStringLiteral("B"), tr("Sections")},
               {QStringLiteral("Start-Pause"), tr("Menu")}});
  }
}

void BigPictureWindow::DrawEmpty(QPainter& painter)
{
  const qreal k = height() / 1080.0;
  painter.setFont(Font(true, int(44 * k), 700));
  painter.setPen(TEXT);
  QString title, help;
  if (m_tab == Tab::Favorites)
  {
    title = tr("Aucun favori pour l'instant");
    help = tr("Dans la bibliothèque, appuie sur Y sur un jeu pour l'ajouter ici.");
  }
  else if (m_tab == Tab::Recent)
  {
    title = tr("Aucun jeu lancé récemment");
    help = tr("Les jeux que tu lances depuis le mode manette apparaîtront ici.");
  }
  else
  {
    title = tr("Aucun jeu");
    help = tr("Ajoute un dossier de jeux depuis l'interface classique (Start > Interface "
              "classique).");
  }
  painter.drawText(QRectF(0, height() / 2.0 - 80 * k, width(), 70 * k), Qt::AlignCenter, title);
  painter.setFont(Font(false, int(24 * k), 400));
  painter.setPen(TEXT_SOFT);
  painter.drawText(QRectF(0, height() / 2.0, width(), 50 * k), Qt::AlignCenter, help);
  if (m_mode == Mode::Library)
  {
    DrawHints(painter, {{QStringLiteral("D-Pad-L"), tr("Sections")}},
              {{QStringLiteral("Start-Pause"), tr("Menu")}});
  }
}

// ================================================================== settings screen

void BigPictureWindow::DrawSettings(QPainter& painter, qreal top)
{
  const qreal k = height() / 1080.0;
  const bool rail = m_mode == Mode::Library;  // next to the side bar
  const qreal left = (rail ? 56 : 80) * k;
  const qreal cats_w = 280 * k;
  const qreal aside_w = 400 * k;
  const auto& all_cats = Cats();
  const int ncat = static_cast<int>(all_cats.size());
  m_settings_cat = std::clamp(m_settings_cat, 0, ncat - 1);

  if (m_pause_settings || m_mode == Mode::GameSettings)
  {
    QFont title = Font(true, int(48 * k), 700);
    painter.setFont(title);
    painter.setPen(TEXT);
    const QString text = m_mode == Mode::GameSettings ? m_game_settings_title : tr("Réglages");
    painter.drawText(QRectF(left, top - 110 * k, width() - 2 * left, 70 * k), Qt::AlignVCenter,
                     QFontMetricsF(title).elidedText(text, Qt::ElideRight, width() - 2 * left));
    if (m_mode == Mode::GameSettings)
    {
      painter.setFont(Font(false, int(20 * k), 400));
      painter.setPen(TEXT_SOFT);
      painter.drawText(QRectF(left, top - 46 * k, width(), 30 * k), Qt::AlignVCenter,
                       tr("« Global » suit les réglages généraux de Dolphin."));
    }
  }

  // Categories
  const qreal cat_h = 54 * k;
  for (int i = 0; i < ncat; ++i)
  {
    const QRectF r(left, top + 20 * k + i * (cat_h + 4 * k), cats_w, cat_h);
    const bool active = i == m_settings_cat;
    AddHit(r, [this, i] {
      if (m_settings_cat != i || m_settings_in_items)
        m_audio->Play(Sound::Move);
      m_settings_cat = i;
      m_settings_in_items = false;
      m_settings_item = 0;
      m_settings_scroll = 0;
    });
    if (active)
    {
      painter.setPen(Qt::NoPen);
      painter.setBrush(m_settings_in_items ? RAISED : TEXT);
      painter.drawRoundedRect(r, 14 * k, 14 * k);
    }
    painter.setFont(Font(false, int(19 * k), active ? 700 : 500));
    painter.setPen(active && !m_settings_in_items ? BG : (active ? TEXT : TEXT_SOFT));
    painter.drawText(r.adjusted(18 * k, 0, 0, 0), Qt::AlignVCenter, all_cats[i].name);
  }

  // Items
  const auto& items = all_cats[m_settings_cat].items;
  const int count = static_cast<int>(items.size());
  const qreal ix = left + cats_w + 38 * k;
  const qreal iw = width() - left - aside_w - 38 * k - ix;
  const qreal row_h = 62 * k;
  const qreal list_top = top + 34 * k;
  const qreal view_h = height() - list_top - 124 * k;
  DrawPanel(painter, QRectF(ix - 14 * k, list_top - 14 * k, iw + 28 * k, view_h + 28 * k), 24 * k);

  painter.save();
  painter.setClipRect(QRectF(ix - 12 * k, list_top - 6 * k, iw + 24 * k, view_h + 12 * k));
  const qreal scroll = m_settings_in_items ? m_settings_scroll : 0;
  for (int i = 0; i < count; ++i)
  {
    const BigPictureSettingItem& item = items[i];
    const qreal y = list_top + (i - scroll) * (row_h + 6 * k);
    if (y + row_h < list_top - 10 * k || y > list_top + view_h)
      continue;
    const QRectF r(ix, y, iw, row_h);
    const bool focused = m_settings_in_items && i == m_settings_item;
    // Value area of a choice: as wide as its text needs (the label gives way), then a
    // smaller font, so values are never cut ("Ubershaders (asynchrone)")
    const QFont label_font = Font(false, int(20 * k), focused ? 600 : 500);
    const qreal label_w = QFontMetricsF(label_font).horizontalAdvance(item.label);
    QString value_text;
    QFont value_font = Font(false, int(19 * k), 600);
    qreal vbox = 250 * k;
    if (item.kind == BigPictureSettingItem::Kind::Choice)
    {
      value_text = item.value ? item.value() : QString();
      const qreal room = std::max<qreal>(250 * k, r.width() - 28 * k - std::min(label_w, r.width() * 0.45) - 56 * k);
      int px = int(19 * k);
      qreal tw = QFontMetricsF(value_font).horizontalAdvance(value_text);
      while (tw + 70 * k > room && px > int(15 * k))
      {
        --px;
        value_font = Font(false, px, 600);
        tw = QFontMetricsF(value_font).horizontalAdvance(value_text);
      }
      vbox = std::clamp<qreal>(tw + 70 * k, 250 * k, room);
      value_text = QFontMetricsF(value_font).elidedText(value_text, Qt::ElideRight, vbox - 60 * k);
    }
    const qreal value_edge = 28 * k + vbox;
    AddHitAt(r.intersected(QRectF(ix - 20 * k, list_top - 6 * k, iw + 40 * k, view_h + 12 * k)),
             [this, i, r, value_edge](QPointF pos) {
               const bool was = m_settings_in_items && m_settings_item == i;
               m_settings_in_items = true;
               m_settings_item = i;
               // The value area on the right: its left half goes back, its right half forward
               if (pos.x() > r.right() - value_edge)
                 HandleAction(pos.x() < r.right() - value_edge / 2 ? Action::Left : Action::Right);
               else if (was)
                 HandleAction(Action::Accept);
               else
                 m_audio->Play(Sound::Move);
             });
    painter.setPen(Qt::NoPen);
    painter.setBrush(focused ? TEXT : WithAlpha(RAISED, 0.0));
    painter.drawRoundedRect(r, 14 * k, 14 * k);
    const QColor fg = focused ? BG : TEXT;
    painter.setFont(label_font);
    painter.setPen(fg);
    {
      const qreal right_room = item.kind == BigPictureSettingItem::Kind::Choice ?
                                   value_edge + 16 * k :
                                   item.kind == BigPictureSettingItem::Kind::Toggle ? 120 * k :
                                                                                      200 * k;
      const QRectF lr = r.adjusted(20 * k, 0, -right_room, 0);
      painter.drawText(lr, Qt::AlignVCenter,
                       QFontMetricsF(label_font).elidedText(item.label, Qt::ElideRight, lr.width()));
    }

    switch (item.kind)
    {
    case BigPictureSettingItem::Kind::Toggle:
    {
      const bool on = item.is_on && item.is_on();
      const QRectF sw(r.right() - 28 * k - 64 * k, r.center().y() - 18 * k, 64 * k, 36 * k);
      painter.setPen(Qt::NoPen);
      painter.setBrush(on ? ACCENT : (focused ? QColor(200, 196, 220) : LINE));
      painter.drawRoundedRect(sw, 18 * k, 18 * k);
      painter.setBrush(Qt::white);
      const qreal kx = on ? sw.right() - 32 * k : sw.left() + 4 * k;
      painter.drawEllipse(QRectF(kx, sw.top() + 4 * k, 28 * k, 28 * k));
      break;
    }
    case BigPictureSettingItem::Kind::Choice:
    {
      const QRectF vr(r.right() - 28 * k - vbox, r.top(), vbox, r.height());
      painter.setFont(value_font);
      painter.setPen(fg);
      painter.drawText(vr.adjusted(30 * k, 0, -30 * k, 0), Qt::AlignCenter, value_text);
      QPen arrow(fg, 2.5 * k);
      arrow.setCapStyle(Qt::RoundCap);
      arrow.setJoinStyle(Qt::RoundJoin);
      painter.setPen(arrow);
      painter.setBrush(Qt::NoBrush);
      const qreal cy = r.center().y();
      QPolygonF l, rr;
      l << QPointF(vr.left() + 12 * k, cy - 8 * k) << QPointF(vr.left() + 4 * k, cy)
        << QPointF(vr.left() + 12 * k, cy + 8 * k);
      rr << QPointF(vr.right() - 12 * k, cy - 8 * k) << QPointF(vr.right() - 4 * k, cy)
         << QPointF(vr.right() - 12 * k, cy + 8 * k);
      painter.drawPolyline(l);
      painter.drawPolyline(rr);
      break;
    }
    case BigPictureSettingItem::Kind::Action:
    {
      if (item.value)
      {
        painter.setFont(Font(false, int(18 * k), 500));
        painter.setPen(focused ? BG : TEXT_SOFT);
        painter.drawText(QRectF(r.right() - 400 * k, r.top(), 340 * k, r.height()),
                         Qt::AlignVCenter | Qt::AlignRight, item.value());
      }
      QPen arrow(fg, 2.5 * k);
      arrow.setCapStyle(Qt::RoundCap);
      painter.setPen(arrow);
      const qreal cx = r.right() - 36 * k, cy = r.center().y();
      QPolygonF chev;
      chev << QPointF(cx - 6 * k, cy - 10 * k) << QPointF(cx + 4 * k, cy)
           << QPointF(cx - 6 * k, cy + 10 * k);
      painter.drawPolyline(chev);
      break;
    }
    }
  }
  painter.restore();

  // What the focused option does, in a panel on the right
  {
    const QRectF aside(width() - left - aside_w, list_top - 14 * k, aside_w, view_h + 28 * k);
    DrawPanel(painter, aside, 24 * k);
    const qreal ax = aside.left() + 26 * k, aw = aside.width() - 52 * k;
    qreal y = aside.top() + 26 * k;
    QFont cap = Font(false, int(13 * k), 600);
    cap.setLetterSpacing(QFont::AbsoluteSpacing, 3 * k);
    painter.setFont(cap);
    painter.setPen(ACCENT_SOFT);
    painter.drawText(QRectF(ax, y, aw, 20 * k), Qt::AlignVCenter,
                     QFontMetricsF(cap).elidedText(all_cats[m_settings_cat].name.toUpper(),
                                                   Qt::ElideRight, aw));
    y += 34 * k;
    const bool on_item = m_settings_in_items && m_settings_item < count;
    const QString title = on_item ? items[m_settings_item].label : all_cats[m_settings_cat].name;
    const QFont tf = Font(true, int(30 * k), 700);
    painter.setFont(tf);
    painter.setPen(TEXT);
    const QRectF tb = QFontMetricsF(tf).boundingRect(QRectF(ax, y, aw, 150 * k),
                                                     Qt::TextWordWrap | Qt::AlignLeft | Qt::AlignTop,
                                                     title);
    painter.drawText(QRectF(ax, y, aw, 150 * k), Qt::TextWordWrap | Qt::AlignLeft | Qt::AlignTop, title);
    y += std::min<qreal>(tb.height(), 150 * k) + 16 * k;
    QString help;
    if (on_item)
      help = items[m_settings_item].help;
    else
      help = count == 1 ? tr("1 réglage") : tr("%1 réglages").arg(count);
    painter.setFont(Font(false, int(18 * k), 400));
    painter.setPen(TEXT_SOFT);
    painter.drawText(QRectF(ax, y, aw, aside.bottom() - y - 150 * k),
                     Qt::TextWordWrap | Qt::AlignLeft | Qt::AlignTop, help);
    if (on_item)
    {
      const BigPictureSettingItem& item = items[m_settings_item];
      QString value;
      if (item.kind == BigPictureSettingItem::Kind::Toggle)
        value = item.is_on && item.is_on() ? tr("Activé") : tr("Désactivé");
      else if (item.value)
        value = item.value();
      if (!value.isEmpty())
      {
        const QRectF vr(ax, aside.bottom() - 26 * k - 84 * k, aw, 84 * k);
        painter.setPen(Qt::NoPen);
        painter.setBrush(RAISED);
        painter.drawRoundedRect(vr, 14 * k, 14 * k);
        painter.setFont(Font(false, int(13 * k), 500));
        painter.setPen(TEXT_DIM);
        painter.drawText(QRectF(vr.left() + 16 * k, vr.top() + 12 * k, aw - 32 * k, 20 * k),
                         Qt::AlignVCenter, tr("Valeur actuelle"));
        const QFont vf = Font(false, int(20 * k), 600);
        painter.setFont(vf);
        painter.setPen(TEXT);
        painter.drawText(QRectF(vr.left() + 16 * k, vr.top() + 38 * k, aw - 32 * k, 32 * k),
                         Qt::AlignVCenter,
                         QFontMetricsF(vf).elidedText(value, Qt::ElideRight, aw - 32 * k));
      }
    }
  }

  if (m_mode == Mode::Library || m_mode == Mode::Pause || m_mode == Mode::GameSettings)
  {
    if (rail)
      m_hint_margin = 56 * k;
    if (m_settings_in_items)
    {
      std::vector<std::pair<QString, QString>> right = {
          {QStringLiteral("D-Pad-L"), QString()},
          {QStringLiteral("D-Pad-R"), tr("Modifier")},
          {QStringLiteral("A"), tr("Valider")}};
      if (m_settings_item < count && items[m_settings_item].clear)
        right.push_back({QStringLiteral("X"), tr("Effacer")});
      right.push_back({QStringLiteral("B"), m_xmb && m_mode == Mode::Library ? tr("Retour") : tr("Catégories")});
      DrawHints(painter,
                {{QStringLiteral("D-Pad-U"), QString()}, {QStringLiteral("D-Pad-D"), tr("Choisir")}},
                right);
    }
    else
    {
      DrawHints(painter,
                {{QStringLiteral("D-Pad-U"), QString()},
                 {QStringLiteral("D-Pad-D"), tr("Catégorie")}},
                {{QStringLiteral("A"), tr("Ouvrir")},
                 {QStringLiteral("B"), rail && !m_xmb ? tr("Sections") : tr("Retour")}});
    }
  }
}

// ================================================================== overlays

void BigPictureWindow::DrawMenu(QPainter& painter)
{
  m_hits.clear();  // the menu covers the screen under it
  const qreal k = height() / 1080.0;
  const qreal e = EaseOut(m_overlay_t);
  QColor shade(9, 7, 20);
  shade.setAlphaF(static_cast<float>(0.72 * e));
  painter.fillRect(rect(), shade);

  painter.save();
  painter.translate(-(1 - e) * 120 * k, 0);
  painter.setOpacity(e);
  const QRectF panel(0, 0, 700 * k, height());
  QColor panel_color = SURFACE;
  panel_color.setAlpha(245);
  painter.fillRect(panel, panel_color);

  QFont label = Font(false, int(18 * k), 600);
  label.setLetterSpacing(QFont::AbsoluteSpacing, 1.5 * k);
  painter.setFont(label);
  painter.setPen(ACCENT_SOFT);
  painter.drawText(QRectF(64 * k, 80 * k, 600 * k, 30 * k), Qt::AlignVCenter, tr("MENU"));
  painter.setFont(LogoFont(int(48 * k)));
  painter.setPen(TEXT);
  painter.drawText(QRectF(64 * k, 116 * k, 600 * k, 64 * k), Qt::AlignVCenter,
                   QStringLiteral("Dolphin"));

  const QString items[] = {tr("Retour"), tr("Menu Wii"), tr("Interface classique"),
                           tr("Quitter Dolphin")};
  constexpr int COUNT = 4;
  qreal y = 196 * k;
  for (int i = 0; i < COUNT; ++i)
  {
    if (i == COUNT - 1)
    {
      painter.fillRect(QRectF(64 * k, y + 2 * k, 572 * k, 1 * k), LINE);
      y += 12 * k;
    }
    // items slide in one after the other
    const qreal ie = EaseOut((m_overlay_t - i * 0.05) / 0.7);
    const QRectF r(64 * k - (1 - ie) * 40 * k, y, 572 * k, 64 * k);
    const bool active = i == m_menu_index;
    AddHit(r, [this, i] {
      m_menu_index = i;
      HandleAction(Action::Accept);
    });
    painter.setOpacity(e * ie);
    if (active)
    {
      painter.setPen(Qt::NoPen);
      painter.setBrush(ACCENT);
      painter.drawRoundedRect(r, 16 * k, 16 * k);
      DrawIcon(painter, QStringLiteral("A"),
               QRectF(r.right() - 24 * k - 36 * k, r.center().y() - 18 * k, 36 * k, 36 * k));
    }
    painter.setFont(Font(false, int(22 * k), active ? 600 : 500));
    painter.setPen(active ? BG : (i == COUNT - 1 ? DANGER : TEXT));
    painter.drawText(r.adjusted(28 * k, 0, -80 * k, 0), Qt::AlignVCenter, items[i]);
    y += 70 * k;
  }
  painter.setOpacity(e);

  const qreal icon = 36 * k;
  const qreal hy = height() - 80 * k - icon;
  painter.setFont(Font(false, int(20 * k), 400));
  painter.setPen(TEXT_SOFT);
  DrawIcon(painter, QStringLiteral("D-Pad-U"), QRectF(64 * k, hy, icon, icon));
  DrawIcon(painter, QStringLiteral("D-Pad-D"), QRectF(64 * k + icon + 4 * k, hy, icon, icon));
  painter.drawText(QRectF(64 * k + 2 * icon + 16 * k, hy, 200 * k, icon), Qt::AlignVCenter,
                   tr("Choisir"));
  DrawIcon(painter, QStringLiteral("A"), QRectF(300 * k, hy, icon, icon));
  painter.drawText(QRectF(300 * k + icon + 10 * k, hy, 200 * k, icon), Qt::AlignVCenter,
                   tr("Valider"));
  DrawIcon(painter, QStringLiteral("B"), QRectF(470 * k, hy, icon, icon));
  painter.drawText(QRectF(470 * k + icon + 10 * k, hy, 200 * k, icon), Qt::AlignVCenter,
                   tr("Retour"));
  painter.restore();
}

void BigPictureWindow::DrawDialog(QPainter& painter, const QString& title,
                                  const std::vector<std::pair<QString, QString>>& hints)
{
  m_hits.clear();
  const qreal k = height() / 1080.0;
  const qreal e = EaseOut(m_overlay_t);
  QColor shade(9, 7, 20);
  shade.setAlphaF(static_cast<float>(0.75 * e));
  painter.fillRect(rect(), shade);

  painter.save();
  const QPointF c = rect().center();
  painter.translate(c);
  const qreal s = 0.92 + 0.08 * e;
  painter.scale(s, s);
  painter.translate(-c);
  painter.setOpacity(e);
  const QRectF box((width() - 760 * k) / 2, (height() - 280 * k) / 2, 760 * k, 280 * k);
  painter.setPen(Qt::NoPen);
  painter.setBrush(SURFACE);
  painter.drawRoundedRect(box, 28 * k, 28 * k);

  painter.setFont(Font(true, int(40 * k), 700));
  painter.setPen(TEXT);
  painter.drawText(QRectF(box.left(), box.top() + 50 * k, box.width(), 70 * k), Qt::AlignCenter,
                   title);

  qreal total = 0;
  for (const auto& [btn, label] : hints)
    total += QFontMetricsF(Font(false, int(22 * k), 500)).horizontalAdvance(label) + 120 * k;
  qreal x = box.center().x() - (total - 16 * k) / 2;
  for (size_t i = 0; i < hints.size(); ++i)
  {
    x += DrawPillButton(painter, x, box.bottom() - 110 * k, hints[i].first, hints[i].second,
                        i == 0) +
         16 * k;
  }
  painter.restore();
}

void BigPictureWindow::DrawPause(QPainter& painter)
{
  m_hits.clear();  // the menu covers the screen under it
  const qreal k = height() / 1080.0;
  const qreal e = EaseOut(m_overlay_t);

  // The game stays visible behind a dark veil.
  QColor shade(9, 7, 20);
  shade.setAlphaF(static_cast<float>(0.72 * e));
  painter.fillRect(rect(), shade);

  if (m_pause_settings)
  {
    QColor deep(13, 11, 26);
    deep.setAlphaF(0.94f);
    painter.fillRect(rect(), deep);
    DrawSettings(painter, 190 * k);
    return;
  }

  if (m_xmb)
  {
    DrawPauseXmb(painter);
    return;
  }

  painter.save();
  painter.translate(-(1 - e) * 120 * k, 0);
  painter.setOpacity(e);
  painter.fillRect(QRectF(0, 0, 560 * k, height()), WithAlpha(SURFACE_DEEP, 0.95));
  painter.fillRect(QRectF(560 * k - std::max<qreal>(1, k), 0, std::max<qreal>(1, k), height()), LINE);

  QFont label = Font(false, int(14 * k), 600);
  label.setLetterSpacing(QFont::AbsoluteSpacing, 3 * k);
  painter.setFont(label);
  painter.setPen(ACCENT_SOFT);
  painter.setBrush(ACCENT_SOFT);
  painter.setPen(Qt::NoPen);
  painter.drawRoundedRect(QRectF(56 * k, 60 * k, 10 * k, 10 * k), 3 * k, 3 * k);
  painter.setPen(ACCENT_SOFT);
  painter.drawText(QRectF(76 * k, 50 * k, 460 * k, 30 * k), Qt::AlignVCenter,
                   tr("JEU EN PAUSE"));
  QFont title = Font(true, int(40 * k), 700);
  title.setLetterSpacing(QFont::AbsoluteSpacing, -1 * k);
  painter.setFont(title);
  painter.setPen(TEXT);
  painter.drawText(QRectF(56 * k, 88 * k, 476 * k, 104 * k),
                   Qt::TextWordWrap | Qt::AlignLeft | Qt::AlignTop,
                   m_running_entry.title.isEmpty() ? tr("Jeu en cours") : m_running_entry.title);

  const std::vector<int> items = PauseItems();
  if (m_running_entry.discs.size() > 1)
  {
    painter.setFont(Font(false, int(17 * k), 400));
    painter.setPen(TEXT_DIM);
    painter.drawText(QRectF(56 * k, 196 * k, 476 * k, 26 * k), Qt::AlignVCenter,
                     tr("Disque %1 / %2").arg(m_disc + 1).arg(m_running_entry.discs.size()));
  }
  qreal y = 244 * k;
  for (int i = 0; i < static_cast<int>(items.size()); ++i)
  {
    QString text;
    int glyph = G_PLAY;
    switch (items[i])
    {
    case PAUSE_RESUME:
      text = tr("Reprendre");
      break;
    case PAUSE_SAVE:
      glyph = G_SAVE;
      text = tr("Sauvegarder l'état");
      break;
    case PAUSE_LOAD:
      glyph = G_LOAD;
      text = tr("Charger un état");
      break;
    case PAUSE_SETTINGS:
      glyph = G_GEAR;
      text = tr("Tous les réglages");
      break;
    case PAUSE_QUICK:
      glyph = G_SLIDERS;
      text = tr("Réglages rapides");
      break;
    case PAUSE_CHEATS:
      glyph = G_CODE;
      text = tr("Codes de triche");
      break;
    case PAUSE_DISC:
      glyph = G_DISC;
      text = tr("Changer de disque (%1 / %2)").arg(m_disc + 1).arg(m_running_entry.discs.size());
      break;
    case PAUSE_SCREENSHOT:
      glyph = G_CAMERA;
      text = tr("Capture d'écran");
      break;
    case PAUSE_QUIT:
      glyph = G_EXIT;
      text = tr("Quitter le jeu");
      break;
    default:
      break;
    }
    if (items[i] == PAUSE_QUIT)
    {
      painter.fillRect(QRectF(56 * k, y + 4 * k, 476 * k, 1 * k), LINE);
      y += 14 * k;
    }
    const qreal ie = EaseOut((m_overlay_t - i * 0.05) / 0.7);
    const QRectF r(56 * k - (1 - ie) * 40 * k, y, 476 * k, 62 * k);
    const bool active = i == m_pause_index;
    AddHit(r, [this, i] {
      m_pause_index = i;
      HandleAction(Action::Accept);
    });
    painter.setOpacity(e * ie);
    if (active)
    {
      painter.setPen(Qt::NoPen);
      painter.setBrush(TEXT);
      painter.drawRoundedRect(r, 14 * k, 14 * k);
    }
    const QColor fg = active ? BG : (items[i] == PAUSE_QUIT ? DANGER : TEXT);
    DrawGlyph(painter, glyph, QRectF(r.left() + 18 * k, r.center().y() - 12 * k, 24 * k, 24 * k), fg);
    painter.setFont(Font(false, int(20 * k), active ? 700 : 500));
    painter.setPen(fg);
    painter.drawText(r.adjusted(58 * k, 0, 0, 0), Qt::AlignVCenter, text);
    if (active && (items[i] == PAUSE_SAVE || items[i] == PAUSE_LOAD))
    {
      DrawIcon(painter, QStringLiteral("D-Pad-L"),
               QRectF(r.right() - 140 * k, r.center().y() - 17 * k, 34 * k, 34 * k));
      painter.drawText(QRectF(r.right() - 104 * k, r.top(), 50 * k, r.height()), Qt::AlignCenter,
                       QString::number(m_slot));
      DrawIcon(painter, QStringLiteral("D-Pad-R"),
               QRectF(r.right() - 52 * k, r.center().y() - 17 * k, 34 * k, 34 * k));
    }
    else if (active)
    {
      DrawIcon(painter, QStringLiteral("A"),
               QRectF(r.right() - 16 * k - 34 * k, r.center().y() - 17 * k, 34 * k, 34 * k));
    }
    y += 66 * k;
  }
  painter.setOpacity(e);
  painter.restore();

  // Save slots: a card each, the picture of the saved moment on top
  painter.save();
  painter.setOpacity(e);
  const qreal sx = 604 * k;
  const qreal sw = width() - sx - 56 * k;
  painter.setFont(Font(true, int(28 * k), 700));
  painter.setPen(TEXT);
  painter.drawText(QRectF(sx, 46 * k, sw, 44 * k), Qt::AlignVCenter, tr("États sauvegardés"));
  painter.setFont(Font(false, int(17 * k), 400));
  painter.setPen(TEXT_SOFT);
  painter.drawText(QRectF(sx, 90 * k, sw, 28 * k), Qt::AlignVCenter,
                   tr("L'emplacement choisi sert à « Sauvegarder l'état » et à « Charger un état »."));
  constexpr int COLS = 4;
  const qreal gap = 22 * k;
  const qreal cw = (sw - (COLS - 1) * gap) / COLS;
  const qreal th = cw / std::clamp<qreal>(m_game_aspect, 1.2, 1.8);
  const qreal ch = th + 76 * k;
  for (int s = 1; s <= SLOT_COUNT; ++s)
  {
    const int col = (s - 1) % COLS, row = (s - 1) / COLS;
    const qreal ce = EaseOut((m_overlay_t - 0.1 - s * 0.03) / 0.6);
    const QRectF r(sx + col * (cw + gap), 148 * k + row * (ch + gap) + (1 - ce) * 20 * k, cw, ch);
    const bool current = s == m_slot;
    AddHit(r, [this, s] {
      if (m_slot != s)
        m_audio->Play(Sound::Move);
      m_slot = s;
    });
    painter.setOpacity(e * ce);
    painter.setPen(QPen(LINE, std::max<qreal>(1, k)));
    painter.setBrush(WithAlpha(SURFACE, 0.94));
    painter.drawRoundedRect(r, 16 * k, 16 * k);
    const u64 when = State::GetUnixTimeOfSlot(static_cast<u32>(s));
    const QRectF tr_(r.left(), r.top(), cw, th);
    QPainterPath tclip;
    tclip.addRoundedRect(r, 16 * k, 16 * k);
    painter.save();
    painter.setClipPath(tclip, Qt::IntersectClip);
    painter.fillRect(tr_, SURFACE_DEEP);
    if (when != 0 && !m_slot_thumbs[s].isNull())
    {
      // The capture is the game's picture: shown whole, at the game's proportions
      painter.drawPixmap(tr_, m_slot_thumbs[s],
                         QRectF(m_slot_thumbs[s].rect()));
    }
    else
    {
      painter.setFont(Font(true, int(40 * k), 700));
      painter.setPen(current ? TEXT_SOFT : TEXT_DIM);
      painter.drawText(tr_, Qt::AlignCenter, QString::number(s));
    }
    painter.restore();
    painter.setFont(Font(true, int(19 * k), 700));
    painter.setPen(TEXT);
    painter.drawText(QRectF(r.left() + 16 * k, tr_.bottom() + 12 * k, cw - 32 * k, 28 * k),
                     Qt::AlignVCenter, tr("Emplacement %1").arg(s));
    painter.setFont(Font(false, int(15 * k), 400));
    painter.setPen(TEXT_SOFT);
    painter.drawText(QRectF(r.left() + 16 * k, tr_.bottom() + 40 * k, cw - 32 * k, 24 * k),
                     Qt::AlignVCenter,
                     when == 0 ? tr("Libre") :
                                 QDateTime::fromSecsSinceEpoch(static_cast<qint64>(when))
                                     .toString(QStringLiteral("dd/MM/yyyy  HH:mm")));
    if (current)
    {
      painter.setBrush(Qt::NoBrush);
      painter.setPen(QPen(TEXT, 4 * k));
      painter.drawRoundedRect(r.adjusted(-5 * k, -5 * k, 5 * k, 5 * k), 20 * k, 20 * k);
    }
  }
  painter.restore();

  DrawHints(painter, {}, {{QStringLiteral("A"), tr("Valider")},
                          {QStringLiteral("B"), tr("Reprendre")}});
}

void BigPictureWindow::DrawPauseXmb(QPainter& painter)
{
  // The quick menu of the cross bar: one column over the game, the chosen line bigger, and
  // the save slot on the right.
  const qreal k = height() / 1080.0;
  const qreal W = width(), H = height();
  const qreal e = EaseOut(m_overlay_t);
  const std::vector<int> items = PauseItems();
  const int n = static_cast<int>(items.size());
  const int cur = std::clamp(m_pause_index, 0, n - 1);
  if (m_overlay_t < 0.05)
    m_pause_y = cur;
  m_pause_y += (cur - m_pause_y) * 0.26;
  if (std::abs(cur - m_pause_y) < 0.002)
    m_pause_y = cur;

  // a darker side under the column, so that it reads over any game
  QLinearGradient side(0, 0, W * 0.62, 0);
  side.setColorAt(0, WithAlpha(QColor(4, 4, 10), 0.62 * e));
  side.setColorAt(1, WithAlpha(QColor(4, 4, 10), 0));
  painter.fillRect(QRectF(0, 0, W * 0.62, H), side);

  const qreal cross_x = 210 * k;
  const qreal text_x = cross_x + 78 * k;
  const qreal text_w = 640 * k;

  // ---- The game
  painter.save();
  painter.setOpacity(e);
  QFont label = Font(false, int(15 * k), 600);
  label.setLetterSpacing(QFont::AbsoluteSpacing, 3 * k);
  painter.setFont(label);
  painter.setPen(WithAlpha(TEXT, 0.62));
  painter.drawText(QRectF(cross_x - 40 * k, 62 * k, 700 * k, 26 * k), Qt::AlignVCenter,
                   tr("JEU EN PAUSE"));
  const QFont title = Font(true, int(38 * k), 700);
  painter.setFont(title);
  painter.setPen(TEXT);
  QString name = m_running_entry.title.isEmpty() ? tr("Jeu en cours") : m_running_entry.title;
  if (m_running_entry.discs.size() > 1)
    name += QStringLiteral("  ·  ") +
            tr("Disque %1 / %2").arg(m_disc + 1).arg(m_running_entry.discs.size());
  painter.drawText(QRectF(cross_x - 40 * k, 92 * k, W * 0.5, 56 * k), Qt::AlignVCenter,
                   QFontMetricsF(title).elidedText(name, Qt::ElideRight, W * 0.5));
  painter.fillRect(QRectF(cross_x - 40 * k, 166 * k, W * 0.44, std::max<qreal>(1, k)),
                   WithAlpha(TEXT, 0.22));
  painter.restore();

  // ---- The column
  const qreal sel_y = 452 * k;
  const auto item_y = [&](qreal d) {
    if (d >= 0)
      return d <= 1 ? sel_y + d * 112 * k : sel_y + 112 * k + (d - 1) * 78 * k;
    const qreal a = -d;
    return a <= 1 ? sel_y - a * 112 * k : sel_y - 112 * k - (a - 1) * 78 * k;
  };
  for (int i = 0; i < n; ++i)
  {
    QString text, sub;
    int glyph = G_PLAY;
    switch (items[i])
    {
    case PAUSE_RESUME:
      text = tr("Reprendre");
      sub = tr("Retourner au jeu.");
      break;
    case PAUSE_SAVE:
      glyph = G_SAVE;
      text = tr("Sauvegarder l'état");
      sub = tr("Emplacement %1").arg(m_slot);
      break;
    case PAUSE_LOAD:
      glyph = G_LOAD;
      text = tr("Charger un état");
      sub = tr("Emplacement %1").arg(m_slot);
      break;
    case PAUSE_SETTINGS:
      glyph = G_GEAR;
      text = tr("Tous les réglages");
      break;
    case PAUSE_QUICK:
      glyph = G_SLIDERS;
      text = tr("Réglages rapides");
      break;
    case PAUSE_CHEATS:
      glyph = G_CODE;
      text = tr("Codes de triche");
      break;
    case PAUSE_DISC:
      glyph = G_DISC;
      text = tr("Changer de disque (%1 / %2)").arg(m_disc + 1).arg(m_running_entry.discs.size());
      break;
    case PAUSE_SCREENSHOT:
      glyph = G_CAMERA;
      text = tr("Capture d'écran");
      break;
    case PAUSE_QUIT:
      glyph = G_EXIT;
      text = tr("Quitter le jeu");
      break;
    default:
      break;
    }
    const qreal d = i - m_pause_y;
    const qreal y = item_y(d);
    if (y < 190 * k || y > H - 110 * k)
      continue;
    const qreal f = std::clamp<qreal>(1 - std::abs(d), 0, 1);
    qreal alpha = e * (0.52 + 0.48 * f);
    alpha *= std::clamp<qreal>((y - 190 * k) / (70 * k), 0, 1);
    alpha *= std::clamp<qreal>((H - 110 * k - y) / (90 * k), 0, 1);
    const qreal ie = EaseOut((m_overlay_t - i * 0.04) / 0.7);
    painter.save();
    painter.setOpacity(alpha * ie);
    painter.translate(-(1 - ie) * 40 * k, 0);
    const QColor fg = items[i] == PAUSE_QUIT && f < 0.5 ? DANGER : TEXT;
    const qreal g = (34 + 26 * f) * k;
    if (f > 0.01)
    {
      QRadialGradient halo(QPointF(cross_x, y), g * 1.5);
      halo.setColorAt(0, WithAlpha(TEXT, 0.16 * f));
      halo.setColorAt(1, WithAlpha(TEXT, 0));
      painter.fillRect(QRectF(cross_x - g * 1.5, y - g * 1.5, g * 3, g * 3), halo);
    }
    DrawGlyph(painter, glyph, QRectF(cross_x - g / 2, y - g / 2, g, g), fg, 1.5);
    const QFont tf = Font(true, int((23 + 11 * f) * k), f > 0.5 ? 700 : 500);
    painter.setFont(tf);
    painter.setPen(fg);
    const bool two = !sub.isEmpty() && f > 0.4;
    painter.drawText(QRectF(text_x, y - (two ? 42 * k * f + 22 * k * (1 - f) : 22 * k), text_w, 44 * k),
                     Qt::AlignVCenter, text);
    if (two)
    {
      painter.setFont(Font(false, int(19 * k), 400));
      painter.setPen(WithAlpha(TEXT, 0.72 * f));
      painter.drawText(QRectF(text_x, y + 8 * k, text_w, 30 * k), Qt::AlignVCenter, sub);
    }
    painter.restore();
    AddHit(QRectF(cross_x - 50 * k, y - 38 * k, text_w, 76 * k), [this, i] {
      if (m_pause_index == i)
      {
        HandleAction(Action::Accept);
      }
      else
      {
        m_pause_index = i;
        m_audio->Play(Sound::Move);
      }
    });
  }

  // ---- The save slot, on the right
  const int item = items[cur];
  const bool slot_item = item == PAUSE_SAVE || item == PAUSE_LOAD;
  m_pause_slot_t += ((slot_item ? 1.0 : 0.0) - m_pause_slot_t) * 0.18;
  painter.save();
  painter.setOpacity(e * (0.50 + 0.50 * m_pause_slot_t));
  const qreal aspect = std::clamp<qreal>(m_game_aspect, 1.2, 1.8);
  const qreal ph = 400 * k, pw = ph * aspect;
  const qreal right = W - 96 * k;
  const QRectF pr(right - pw, 250 * k, pw, ph);
  const u64 when = State::GetUnixTimeOfSlot(static_cast<u32>(m_slot));
  {
    QPainterPath clip;
    clip.addRoundedRect(pr, 14 * k, 14 * k);
    painter.save();
    painter.setClipPath(clip, Qt::IntersectClip);
    painter.fillRect(pr, WithAlpha(QColor(6, 6, 14), 0.78));
    if (when != 0 && !m_slot_thumbs[m_slot].isNull())
    {
      painter.drawPixmap(pr, m_slot_thumbs[m_slot], QRectF(m_slot_thumbs[m_slot].rect()));
    }
    else
    {
      painter.setFont(Font(false, int(22 * k), 500));
      painter.setPen(WithAlpha(TEXT, 0.55));
      painter.drawText(pr, Qt::AlignCenter, when == 0 ? tr("Libre") : tr("Pas d'aperçu"));
    }
    painter.restore();
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(WithAlpha(TEXT, 0.30 + 0.60 * m_pause_slot_t), (1.5 + m_pause_slot_t) * k));
    painter.drawRoundedRect(pr, 14 * k, 14 * k);
  }
  painter.setFont(Font(true, int(26 * k), 700));
  painter.setPen(TEXT);
  painter.drawText(QRectF(pr.left(), pr.top() - 58 * k, pw, 40 * k), Qt::AlignVCenter,
                   tr("Emplacement %1").arg(m_slot));
  painter.setFont(Font(false, int(19 * k), 400));
  painter.setPen(WithAlpha(TEXT, 0.72));
  painter.drawText(QRectF(pr.left(), pr.top() - 58 * k, pw, 40 * k),
                   Qt::AlignVCenter | Qt::AlignRight,
                   when == 0 ? tr("Libre") :
                               QDateTime::fromSecsSinceEpoch(static_cast<qint64>(when))
                                   .toString(QStringLiteral("dd/MM/yyyy  HH:mm")));
  // the eight slots under it
  const qreal gap = 12 * k;
  const qreal cw = (pw - (SLOT_COUNT - 1) * gap) / SLOT_COUNT;
  for (int s = 1; s <= SLOT_COUNT; ++s)
  {
    const QRectF r(pr.left() + (s - 1) * (cw + gap), pr.bottom() + 22 * k, cw, 54 * k);
    const bool current = s == m_slot;
    const bool used = State::GetUnixTimeOfSlot(static_cast<u32>(s)) != 0;
    painter.setPen(current ? Qt::NoPen : QPen(WithAlpha(TEXT, used ? 0.55 : 0.22), std::max<qreal>(1, 1.5 * k)));
    painter.setBrush(current ? TEXT : WithAlpha(QColor(6, 6, 14), 0.55));
    painter.drawRoundedRect(r, 10 * k, 10 * k);
    painter.setFont(Font(true, int(20 * k), current || used ? 700 : 400));
    painter.setPen(current ? BG : WithAlpha(TEXT, used ? 1.0 : 0.5));
    painter.drawText(r, Qt::AlignCenter, QString::number(s));
    AddHit(r, [this, s] {
      if (m_slot != s)
        m_audio->Play(Sound::Move);
      m_slot = s;
    });
  }
  painter.restore();

  std::vector<std::pair<QString, QString>> left;
  if (slot_item)
    left = {{QStringLiteral("D-Pad-L"), QString()}, {QStringLiteral("D-Pad-R"), tr("Emplacement")}};
  DrawHints(painter, left,
            {{QStringLiteral("A"), tr("Valider")}, {QStringLiteral("B"), tr("Reprendre")}});
}

// ================================================================== controller setup

void BigPictureWindow::DrawSetup(QPainter& painter)
{
  const qreal k = height() / 1080.0;
  if (m_setup_steps.empty())
    return;
  const int step_count = static_cast<int>(m_setup_steps.size());
  const SetupStep& step = m_setup_steps[std::min(m_setup_step, step_count - 1)];

  QFont label_font = Font(false, int(18 * k), 600);
  label_font.setLetterSpacing(QFont::AbsoluteSpacing, 1.5 * k);
  painter.setFont(label_font);
  painter.setPen(ACCENT_SOFT);
  painter.drawText(QRectF(0, 110 * k, width(), 30 * k), Qt::AlignCenter,
                   m_setup_wii ? tr("CONFIGURATION DE LA WIIMOTE — JOUEUR %1").arg(m_setup_port + 1) :
                                 tr("CONFIGURATION DE LA MANETTE — PORT %1").arg(m_setup_port + 1));

  painter.setFont(Font(false, int(22 * k), 400));
  painter.setPen(TEXT_SOFT);
  QString device_line;
  if (m_setup_device_chosen)
  {
    device_line = tr("Manette détectée : %1")
                      .arg(QString::fromStdString(SetupController()->GetDefaultDevice().name));
  }
  else
  {
    device_line = tr("Appuie sur A sur la manette que tu veux utiliser");
  }
  painter.drawText(QRectF(0, 152 * k, width(), 34 * k), Qt::AlignCenter, device_line);

  // Button to press, gently pulsing
  const QPointF c(width() / 2.0, 420 * k);
  const qreal pulse = 1 + 0.03 * std::sin(m_time * 4);
  painter.setPen(QPen(LINE, 2 * k));
  painter.setBrush(SURFACE_DEEP);
  painter.drawEllipse(c, 166 * k * pulse, 166 * k * pulse);
  painter.setPen(Qt::NoPen);
  painter.setBrush(SURFACE);
  painter.drawEllipse(c, 150 * k, 150 * k);
  {
    // "Wii-D-Pad-U", "Wii-Control_Stick-R": the Wii icon with a dot on that direction
    QString icon = QString::fromLatin1(step.icon);
    QString dir;
    if (icon.startsWith(QStringLiteral("Wii-D-Pad-")) ||
        icon.startsWith(QStringLiteral("Wii-Control_Stick-")))
    {
      dir = icon.section(QLatin1Char('-'), -1);
      icon.chop(dir.size() + 1);
    }
    const QRectF ir(c.x() - 95 * k, c.y() - 95 * k, 190 * k, 190 * k);
    DrawIcon(painter, icon, ir);
    if (!dir.isEmpty())
    {
      const QPointF v = dir == QStringLiteral("U") ? QPointF(0, -1) :
                        dir == QStringLiteral("D") ? QPointF(0, 1) :
                        dir == QStringLiteral("L") ? QPointF(-1, 0) :
                                                     QPointF(1, 0);
      DrawDpadDot(painter, ir.center() + v * (ir.width() * 0.33), ir.width() * 0.08);
    }
  }

  QFont prompt_font = Font(true, int(64 * k), 700);
  prompt_font.setLetterSpacing(QFont::AbsoluteSpacing, -1.5 * k);
  painter.setFont(prompt_font);
  painter.setPen(TEXT);
  painter.drawText(QRectF(0, 634 * k, width(), 80 * k), Qt::AlignCenter,
                   tr(step.prompt));
  painter.setFont(Font(false, int(22 * k), 400));
  painter.setPen(TEXT_SOFT);
  painter.drawText(QRectF(0, 724 * k, width(), 36 * k), Qt::AlignCenter,
                   tr(step.help));

  // Progress dots
  const qreal dot = 14 * k;
  const qreal wide = 40 * k;
  const qreal dgap = 10 * k;
  const qreal total = (step_count - 1) * (dot + dgap) + wide;
  qreal x = (width() - total) / 2;
  const qreal dy = 830 * k;
  painter.setPen(Qt::NoPen);
  for (int i = 0; i < step_count; ++i)
  {
    const bool current = i == m_setup_step;
    painter.setBrush(i < m_setup_step ? ACCENT_SOFT : (current ? TEXT : LINE));
    const qreal w = current ? wide : dot;
    painter.drawRoundedRect(QRectF(x, dy, w, dot), dot / 2, dot / 2);
    x += w + dgap;
  }
  painter.setFont(Font(false, int(20 * k), 400));
  painter.setPen(TEXT_DIM);
  painter.drawText(QRectF(0, dy + 30 * k, width(), 34 * k), Qt::AlignCenter,
                   tr("Étape %1 sur %2").arg(m_setup_step + 1).arg(step_count));

  if (!m_setup_device_chosen && !m_setup_wii)
  {
    painter.drawText(
        QRectF(240 * k, height() - 150 * k, width() - 480 * k, 70 * k),
        Qt::AlignCenter | Qt::TextWordWrap,
        tr("Manette GameCube Switch 2 en USB : si rien ne se passe, installe une fois le pilote "
           "WinUSB avec Zadig sur « Nintendo GameCube Controller (Interface 1) »."));
  }
  painter.setPen(TEXT_SOFT);
  painter.drawText(QRectF(0, height() - 70 * k, width() - 80 * k, 34 * k),
                   Qt::AlignVCenter | Qt::AlignRight, tr("Échap (clavier) : annuler"));
}

bool BigPictureWindow::NeedsSetup() const
{
  auto* pad = PadController(0);
  if (!pad)
    return false;
  const auto& dq = pad->GetDefaultDevice();
  if (dq.source == "DSUClient")
    return true;
  // With automatic switching, a missing controller is replaced by the next one pressed.
  if (Prefs::AutoSwitchController())
    return false;
  return g_controller_interface.FindDevice(dq) == nullptr;
}

void BigPictureWindow::StartSetup(int port)
{
  auto* pad = PadController(port);
  if (!pad)
    return;
  if (m_mode != Mode::Setup)
    m_mode_before_setup = m_mode == Mode::Menu ? Mode::Library : m_mode;
  BeginTransition(0);
  m_mode = Mode::Setup;
  m_setup_port = port;
  m_setup_step = 0;
  m_setup_device_chosen = false;
  m_setup_wii = false;
  m_setup_steps.assign(std::begin(SETUP_STEPS), std::end(SETUP_STEPS));
  {
    const auto lock = ControllerEmu::EmulatedController::GetStateLock();
    for (PadGroup group : {PadGroup::Buttons, PadGroup::MainStick, PadGroup::CStick,
                           PadGroup::Triggers, PadGroup::DPad})
    {
      for (auto& control : Pad::GetGroup(port, group)->controls)
        (void)control->control_ref->SetExpression("");
    }
  }
  StartSetupStep();
  m_setup_timer->start();
  update();
}

void BigPictureWindow::StartWiiSetup(int port)
{
  if (m_mode != Mode::Setup)
    m_mode_before_setup = m_mode == Mode::Menu ? Mode::Library : m_mode;
  BeginTransition(0);
  m_mode = Mode::Setup;
  m_setup_port = port;
  m_setup_step = 0;
  m_setup_device_chosen = false;
  m_setup_wii = true;
  m_setup_steps.clear();
  const int ext = BigPictureWiiExtension(port);
  if (ext == 2)
  {
    m_setup_steps.assign(std::begin(CLASSIC_STEPS), std::end(CLASSIC_STEPS));
  }
  else
  {
    m_setup_steps.assign(std::begin(WIIMOTE_STEPS), std::end(WIIMOTE_STEPS));
    if (ext == 1)
      m_setup_steps.insert(m_setup_steps.end(), std::begin(NUNCHUK_STEPS), std::end(NUNCHUK_STEPS));
  }
  {
    // Only what the assistant sets is cleared (tilt, swing… keep their mapping)
    const auto lock = ControllerEmu::EmulatedController::GetStateLock();
    for (const SetupStep& st : m_setup_steps)
    {
      auto* group = BigPictureGroup(port, st.group);
      for (int i : {st.index, st.mirror_index, st.mirror2})
      {
        if (i >= 0 && i < int(group->controls.size()))
          (void)group->controls[i]->control_ref->SetExpression("");
      }
    }
  }
  StartSetupStep();
  m_setup_timer->start();
  update();
}

ControllerEmu::EmulatedController* BigPictureWindow::SetupController() const
{
  if (m_setup_wii && !m_setup_steps.empty())
    return BigPictureController(m_setup_port, m_setup_steps.front().group);
  return PadController(m_setup_port);
}

void BigPictureWindow::StartSetupStep()
{
  std::vector<std::string> devices;
  if (m_setup_device_chosen)
  {
    devices.push_back(SetupController()->GetDefaultDevice().ToString());
  }
  else
  {
    // First button: listen to every controller except the keyboard and DSU clients.
    for (const std::string& dev : g_controller_interface.GetAllDeviceStrings())
    {
      if (dev.find("Keyboard") != std::string::npos || dev.rfind("DSUClient", 0) == 0)
        continue;
      devices.push_back(dev);
    }
  }
  m_detector = std::make_unique<ciface::Core::InputDetector>();
  const auto lock = ControllerEmu::EmulatedController::GetStateLock();
  m_detector->Start(g_controller_interface, devices);
}

void BigPictureWindow::UpdateSetup()
{
  if (m_mode != Mode::Setup || !m_detector)
    return;

  m_detector->Update(std::chrono::seconds(10), std::chrono::milliseconds(0),
                     std::chrono::seconds(10));
  if (!m_detector->IsComplete())
    return;

  auto results = m_detector->TakeResults();
  m_detector.reset();

  if (!ciface::MappingCommon::ContainsCompleteDetection(results))
  {
    // Nothing pressed (or no controller yet): keep waiting.
    StartSetupStep();
    return;
  }

  auto* pad = SetupController();
  if (!m_setup_device_chosen)
  {
    ciface::Core::DeviceQualifier dq;
    dq.FromDevice(results.front().device.get());
    pad->SetDefaultDevice(dq);
    m_setup_device_chosen = true;
  }

  ciface::MappingCommon::RemoveSpuriousTriggerCombinations(&results);
  const std::string expr = ciface::MappingCommon::BuildExpression(
      results, pad->GetDefaultDevice(), ciface::MappingCommon::Quote::On);

  const SetupStep& step = m_setup_steps[m_setup_step];
  {
    const auto lock = ControllerEmu::EmulatedController::GetStateLock();
    auto* group = BigPictureGroup(m_setup_port, step.group);
    (void)group->controls[step.index]->control_ref->SetExpression(expr);
    if (step.mirror_index >= 0)
    {
      (void)group->controls[step.mirror_index]->control_ref->SetExpression(
          step.flip ? FlipAxis(expr) : expr);
    }
    if (step.mirror2 >= 0)
      (void)group->controls[step.mirror2]->control_ref->SetExpression(expr);
  }

  m_audio->Play(Sound::Confirm);
  if (++m_setup_step >= static_cast<int>(m_setup_steps.size()))
  {
    FinishSetup(true);
    return;
  }
  // The button has been released (detection waits for it): next step right away.
  StartSetupStep();
}

void BigPictureWindow::FinishSetup(bool save)
{
  m_setup_timer->stop();
  m_detector.reset();
  if (m_setup_wii)
  {
    if (save)
      FinishBigPictureWiiSetup(m_setup_port);
    else
      Wiimote::LoadConfig();
    BeginTransition(0);
    m_mode = m_mode_before_setup == Mode::Setup ? Mode::Library : m_mode_before_setup;
    m_prev_held = ~0u;
    if (save)
      Toast(tr("Wiimote configurée"));
    update();
    return;
  }
  if (auto* pad = PadController(m_setup_port))
  {
    if (save)
    {
      pad->UpdateReferences(g_controller_interface);
      SaveBigPicturePads();
    }
    else
    {
      // Cancelled: reload what was saved before.
      Pad::LoadConfig();
    }
  }
  BeginTransition(0);
  m_mode = m_mode_before_setup == Mode::Setup ? Mode::Library : m_mode_before_setup;
  m_prev_held = ~0u;
  if (save)
    Toast(tr("Manette configurée"));
  update();
}

// ================================================================== settings sources

std::vector<BigPictureSettingCategory>& BigPictureWindow::Cats()
{
  if (m_mode == Mode::GameSettings)
    return m_game_settings;
  if (m_pause_settings && m_quick)
    return m_quick_settings;
  return m_settings;
}

void BigPictureWindow::OpenGameSettings()
{
  if (const Entry* sel = Selected())
    OpenGameSettingsFor(*sel, false);
}

void BigPictureWindow::OpenGameSettingsFor(const Entry& entry, bool cheats_only)
{
  const std::string id = entry.game->GetGameID();
  const u16 rev = entry.game->GetRevision();
  m_game_layer = std::make_shared<Config::Layer>(
      ConfigLoaders::GenerateLocalGameConfigLoader(id, rev));
  m_game_settings.clear();
  if (!cheats_only)
  {
    // Dolphin's own settings for this game (Sys/GameSettings), shown as the default
    auto defaults = std::make_shared<Config::Layer>(
        ConfigLoaders::GenerateGlobalGameConfigLoader(id, rev));
    m_game_settings = BuildBigPictureGameSettings(m_game_layer, defaults);
    for (auto& cat : BuildBigPictureGameExtras(m_game_layer, id, entry.title,
                                               [this](const QString& t) { Toast(t); }))
      m_game_settings.push_back(std::move(cat));
  }
  for (auto& cat : BuildBigPictureCheatSettings(id, rev))
    m_game_settings.push_back(std::move(cat));
  m_game_settings_title = cheats_only ? tr("Codes de triche — %1").arg(entry.title) :
                                        tr("Réglages de %1").arg(entry.title);
  m_mode_before_game_settings = m_mode == Mode::GameSettings ? Mode::Library : m_mode;
  m_settings_cat = 0;
  m_settings_item = 0;
  m_settings_in_items = false;
  m_audio->Play(Sound::Confirm);
  BeginTransition(1);
  m_mode = Mode::GameSettings;
}

// ================================================================== remap one control

void BigPictureWindow::StartRemap(int port, int group, int index, int mirror, bool flip,
                                  const QString& prompt)
{
  if (m_mode != Mode::Remap)
    m_mode_before_remap = m_mode;
  m_remap_port = port;
  m_remap_group = group;
  m_remap_index = index;
  m_remap_mirror = mirror;
  m_remap_flip = flip;
  m_remap_prompt = prompt;
  m_remap_started = m_clock.elapsed();
  BeginTransition(0);
  m_mode = Mode::Remap;
  // Wait for every button to be released (the A used to get here).
  QTimer::singleShot(300, this, [this] {
    if (m_mode == Mode::Remap)
      StartRemapDetection();
  });
  m_setup_timer->stop();
}

void BigPictureWindow::StartRemapDetection()
{
  std::vector<std::string> devices;
  auto* pad = BigPictureController(m_remap_port, m_remap_group);
  if (g_controller_interface.FindDevice(pad->GetDefaultDevice()))
  {
    devices.push_back(pad->GetDefaultDevice().ToString());
  }
  else
  {
    for (const std::string& dev : g_controller_interface.GetAllDeviceStrings())
    {
      if (dev.rfind("DSUClient", 0) != 0)
        devices.push_back(dev);
    }
  }
  m_detector = std::make_unique<ciface::Core::InputDetector>();
  {
    const auto lock = ControllerEmu::EmulatedController::GetStateLock();
    m_detector->Start(g_controller_interface, devices);
  }
  m_remap_started = m_clock.elapsed();
  QTimer::singleShot(10, this, &BigPictureWindow::UpdateRemap);
}

void BigPictureWindow::UpdateRemap()
{
  if (m_mode != Mode::Remap || !m_detector)
    return;
  m_detector->Update(std::chrono::seconds(8), std::chrono::milliseconds(0),
                     std::chrono::seconds(8));
  if (!m_detector->IsComplete())
  {
    QTimer::singleShot(10, this, &BigPictureWindow::UpdateRemap);
    return;
  }
  auto results = m_detector->TakeResults();
  m_detector.reset();
  if (!ciface::MappingCommon::ContainsCompleteDetection(results))
  {
    FinishRemap(false);
    return;
  }

  auto* pad = BigPictureController(m_remap_port, m_remap_group);
  if (!g_controller_interface.FindDevice(pad->GetDefaultDevice()))
  {
    ciface::Core::DeviceQualifier dq;
    dq.FromDevice(results.front().device.get());
    pad->SetDefaultDevice(dq);
  }
  ciface::MappingCommon::RemoveSpuriousTriggerCombinations(&results);
  const std::string expr = ciface::MappingCommon::BuildExpression(
      results, pad->GetDefaultDevice(), ciface::MappingCommon::Quote::On);
  {
    const auto lock = ControllerEmu::EmulatedController::GetStateLock();
    auto* group = BigPictureGroup(m_remap_port, m_remap_group);
    (void)group->controls[m_remap_index]->control_ref->SetExpression(expr);
    if (m_remap_mirror >= 0)
    {
      (void)group->controls[m_remap_mirror]->control_ref->SetExpression(
          m_remap_flip ? FlipAxis(expr) : expr);
    }
    pad->UpdateReferences(g_controller_interface);
  }
  SaveBigPicturePads();
  FinishRemap(true);
}

void BigPictureWindow::FinishRemap(bool ok)
{
  m_detector.reset();
  m_audio->Play(ok ? Sound::Confirm : Sound::Cancel);
  BeginTransition(0);
  m_mode = m_mode_before_remap;
  m_prev_held = ~0u;
}

void BigPictureWindow::DrawRemap(QPainter& painter)
{
  const qreal k = height() / 1080.0;
  QFont label = Font(false, int(18 * k), 600);
  label.setLetterSpacing(QFont::AbsoluteSpacing, 1.5 * k);
  painter.setFont(label);
  painter.setPen(ACCENT_SOFT);
  painter.drawText(QRectF(0, 200 * k, width(), 30 * k), Qt::AlignCenter,
                   tr("MANETTE DU PORT %1").arg(m_remap_port + 1));

  // Countdown ring
  const QPointF c(width() / 2.0, 470 * k);
  const qreal left = std::clamp(1.0 - (m_clock.elapsed() - m_remap_started) / 8000.0, 0.0, 1.0);
  painter.setPen(QPen(LINE, 8 * k));
  painter.setBrush(SURFACE);
  painter.drawEllipse(c, 150 * k, 150 * k);
  QPen ring(TEXT, 8 * k);
  ring.setCapStyle(Qt::RoundCap);
  painter.setPen(ring);
  painter.setBrush(Qt::NoBrush);
  painter.drawArc(QRectF(c.x() - 150 * k, c.y() - 150 * k, 300 * k, 300 * k), 90 * 16,
                  static_cast<int>(360 * 16 * left));
  const qreal pulse = 1 + 0.06 * std::sin(m_time * 6);
  painter.setPen(Qt::NoPen);
  QColor dot = ACCENT;
  dot.setAlphaF(0.35f);
  painter.setBrush(dot);
  painter.drawEllipse(c, 60 * k * pulse, 60 * k * pulse);

  QFont prompt = Font(true, int(56 * k), 700);
  prompt.setLetterSpacing(QFont::AbsoluteSpacing, -1.5 * k);
  painter.setFont(prompt);
  painter.setPen(TEXT);
  painter.drawText(QRectF(0, 680 * k, width(), 80 * k), Qt::AlignCenter, m_remap_prompt);
  painter.setFont(Font(false, int(22 * k), 400));
  painter.setPen(TEXT_SOFT);
  painter.drawText(QRectF(0, 770 * k, width(), 36 * k), Qt::AlignCenter,
                   tr("Appuie sur la touche, le stick ou la gâchette à utiliser."));
  painter.drawText(QRectF(0, height() - 70 * k, width() - 80 * k, 34 * k),
                   Qt::AlignVCenter | Qt::AlignRight, tr("Échap (clavier) : annuler"));
}

// ================================================================== stick calibration

void BigPictureWindow::StartCalibration(int port, int group)
{
  m_cal_port = port;
  m_cal_group = group;
  m_calibrator = std::make_unique<ciface::MappingCommon::CalibrationBuilder>();
  m_mode_before_remap = m_mode;
  BeginTransition(0);
  m_mode = Mode::Calibrate;
  m_prev_held = ~0u;
}

void BigPictureWindow::UpdateCalibration()
{
  if (!m_calibrator)
    return;
  auto* stick = static_cast<ControllerEmu::ReshapableInput*>(
      BigPictureGroup(m_cal_port, m_cal_group));
  const auto lock = ControllerEmu::EmulatedController::GetStateLock();
  const auto point = stick->GetReshapableState(false);
  m_cal_x = point.x;
  m_cal_y = point.y;
  m_calibrator->Update(point);
  if (m_calibrator->IsComplete())
  {
    m_calibrator->ApplyResults(stick);
    SaveBigPicturePads();
    m_calibrator.reset();
    m_audio->Play(Sound::Confirm);
    Toast(tr("Stick étalonné"));
    BeginTransition(0);
    m_mode = m_mode_before_remap;
  }
}

void BigPictureWindow::FinishCalibration(bool apply)
{
  if (!m_calibrator)
    return;
  if (apply && m_calibrator->IsCalibrationDataSensible())
  {
    auto* stick = static_cast<ControllerEmu::ReshapableInput*>(
        BigPictureGroup(m_cal_port, m_cal_group));
    const auto lock = ControllerEmu::EmulatedController::GetStateLock();
    m_calibrator->ApplyResults(stick);
    SaveBigPicturePads();
    Toast(tr("Stick étalonné"));
    m_audio->Play(Sound::Confirm);
  }
  else
  {
    m_audio->Play(apply ? Sound::Error : Sound::Cancel);
    if (apply)
    {
      Toast(tr("Fais encore quelques tours complets"));
      return;
    }
  }
  m_calibrator.reset();
  BeginTransition(0);
  m_mode = m_mode_before_remap;
  m_prev_held = ~0u;
}

void BigPictureWindow::DrawCalibration(QPainter& painter)
{
  const qreal k = height() / 1080.0;
  const bool is_main = m_cal_group == static_cast<int>(PadGroup::MainStick);
  QFont label = Font(false, int(18 * k), 600);
  label.setLetterSpacing(QFont::AbsoluteSpacing, 1.5 * k);
  painter.setFont(label);
  painter.setPen(ACCENT_SOFT);
  painter.drawText(QRectF(0, 110 * k, width(), 30 * k), Qt::AlignCenter,
                   m_cal_group >= 100 ? tr("ÉTALONNAGE DU STICK") :
                   is_main            ? tr("ÉTALONNAGE DU STICK PRINCIPAL") :
                                        tr("ÉTALONNAGE DU STICK C"));

  const QPointF c(width() / 2.0, 470 * k);
  const qreal radius = 230 * k;
  painter.setPen(QPen(LINE, 2 * k));
  painter.setBrush(SURFACE);
  painter.drawEllipse(c, radius, radius);
  // Octagonal GameCube gate, for reference
  QPolygonF gate;
  for (int i = 0; i < 8; ++i)
  {
    // GameCube gate: corners on the axes and the diagonals.
    const qreal a = i * std::numbers::pi / 4;
    gate << QPointF(c.x() + std::cos(a) * radius, c.y() - std::sin(a) * radius);
  }
  painter.setPen(QPen(TEXT_DIM, 2 * k, Qt::DashLine));
  painter.setBrush(Qt::NoBrush);
  painter.drawPolygon(gate);

  if (m_calibrator)
  {
    QPolygonF shape;
    for (int i = 0; i <= 64; ++i)
    {
      const qreal a = i * 2 * std::numbers::pi / 64;
      const qreal r = m_calibrator->GetCalibrationRadiusAtAngle(a) * radius;
      shape << QPointF(c.x() + std::cos(a) * r, c.y() - std::sin(a) * r);
    }
    QColor fill = ACCENT;
    fill.setAlphaF(0.30f);
    painter.setPen(QPen(ACCENT_SOFT, 3 * k));
    painter.setBrush(fill);
    painter.drawPolygon(shape);
  }
  // Current position
  const QPointF p(c.x() + std::clamp<qreal>(m_cal_x, -1.2, 1.2) * radius,
                  c.y() - std::clamp<qreal>(m_cal_y, -1.2, 1.2) * radius);
  painter.setPen(Qt::NoPen);
  painter.setBrush(TEXT);
  painter.drawEllipse(p, 12 * k, 12 * k);

  const bool sensible = m_calibrator && m_calibrator->IsCalibrationDataSensible();
  QFont prompt = Font(true, int(48 * k), 700);
  painter.setFont(prompt);
  painter.setPen(TEXT);
  painter.drawText(QRectF(0, 740 * k, width(), 70 * k), Qt::AlignCenter,
                   sensible ? tr("Relâche le stick pour terminer") :
                              tr("Fais tourner le stick le long du bord"));
  painter.setFont(Font(false, int(22 * k), 400));
  painter.setPen(TEXT_SOFT);
  painter.drawText(QRectF(0, 820 * k, width(), 36 * k), Qt::AlignCenter,
                   tr("Plusieurs tours complets, lentement, en poussant à fond."));
  DrawHints(painter, {}, {{QStringLiteral("A"), tr("Terminer")}, {QStringLiteral("B"), tr("Annuler")}});
}

// ================================================================== memory card manager

void BigPictureWindow::OpenMemcards()
{
  if (!Core::IsUninitialized(Core::System::GetInstance()))
  {
    m_audio->Play(Sound::Error);
    Toast(tr("Quitte le jeu pour gérer les cartes mémoire"));
    return;
  }
  LoadCard(0);
  LoadCard(1);
  m_mc_card = 0;
  m_mc_index = 0;
  m_mc_actions_open = false;
  m_mc_confirm_erase = false;
  if (m_mode != Mode::Memcard)
    m_mode_before_memcard = m_mode == Mode::Menu ? Mode::Library : m_mode;
  m_audio->Play(Sound::Confirm);
  BeginTransition(1);
  m_mode = Mode::Memcard;
}

void BigPictureWindow::LoadCard(int slot)
{
  CardView& view = m_cards[slot];
  view = CardView{};
  const auto exi_slot = slot == 0 ? ExpansionInterface::Slot::A : ExpansionInterface::Slot::B;
  const auto type = Config::Get(slot == 0 ? Config::MAIN_SLOT_A : Config::MAIN_SLOT_B);
  if (type == ExpansionInterface::EXIDeviceType::MemoryCardFolder)
  {
    // GCI folder: one file per save. Build a card in memory to show them like the others.
    // One folder per region: the selected game's region first, then the first one with saves.
    std::vector<DiscIO::Region> regions;
    if (const Entry* sel = Selected(); sel && sel->game)
      regions.push_back(sel->game->GetRegion());
    regions.push_back(Config::Get(Config::MAIN_FALLBACK_REGION));
    regions.insert(regions.end(),
                   {DiscIO::Region::PAL, DiscIO::Region::NTSC_U, DiscIO::Region::NTSC_J});
    std::string folder = Config::GetGCIFolderPath(exi_slot, regions[1]);
    for (const DiscIO::Region region : regions)
    {
      if (region == DiscIO::Region::Unknown)
        continue;
      const std::string candidate = Config::GetGCIFolderPath(exi_slot, region);
      if (!QDir(QString::fromStdString(candidate))
               .entryList({QStringLiteral("*.gci")}, QDir::Files)
               .isEmpty())
      {
        folder = candidate;
        break;
      }
    }
    view.folder = true;
    view.path = QString::fromStdString(folder);
    File::CreateFullPath(folder + DIR_SEP);
    // Create() formats and writes the card to its file: use a throwaway one, the view stays in
    // memory.
    const QString scratch = QDir(QDir::tempPath())
                                .filePath(QStringLiteral("dolphin-manette-gci-%1.raw").arg(slot));
    auto card = Memcard::GCMemcard::Create(scratch.toStdString(), CardFlashId{},
                                           Memcard::MBIT_SIZE_MEMORY_CARD_2043, false, 0, 0, 0);
    QFile::remove(scratch);
    if (!card)
    {
      view.error = tr("Dossier GCI illisible");
      return;
    }
    view.card = std::make_unique<Memcard::GCMemcard>(std::move(*card));
    for (const QFileInfo& fi : QDir(view.path).entryInfoList({QStringLiteral("*.gci")}, QDir::Files,
                                                             QDir::Name))
    {
      const std::string file = fi.absoluteFilePath().toStdString();
      auto read = Memcard::ReadSavefile(file);
      auto* save = std::get_if<Memcard::Savefile>(&read);
      if (!save || view.card->ImportFile(*save) != Memcard::GCMemcardImportFileRetVal::SUCCESS)
        continue;
      for (u8 f = 0; f < view.card->GetNumFiles(); ++f)
      {
        const u8 index = view.card->GetFileIndex(f);
        const auto entry = view.card->GetDEntry(index);
        if (entry && Memcard::HasSameIdentity(*entry, save->dir_entry))
          view.files[index] = file;
      }
    }
  }
  else if (type != ExpansionInterface::EXIDeviceType::MemoryCard)
  {
    view.error = tr("Pas de carte mémoire dans cet emplacement");
    return;
  }
  else
  {
    const std::string path =
        Config::GetMemcardPath(exi_slot, Config::Get(Config::MAIN_FALLBACK_REGION));
    view.path = QString::fromStdString(path);
    auto opened = Memcard::GCMemcard::Open(path);
    auto& card = opened.second;
    if (!card || !card->IsValid())
    {
      view.error = QFileInfo::exists(view.path) ? tr("Carte mémoire illisible") :
                                                  tr("Carte mémoire vide (pas encore créée)");
      return;
    }
    view.card = std::make_unique<Memcard::GCMemcard>(std::move(*card));
  }
  view.free_blocks = view.card->GetFreeBlocks();
  const u8 n = view.card->GetNumFiles();
  for (u8 f = 0; f < n; ++f)
  {
    const u8 index = view.card->GetFileIndex(f);
    SaveIcon icon;
    icon.index = index;
    icon.blocks = view.card->DEntry_BlockCount(index);
    if (const auto comments = view.card->GetSaveComments(index))
    {
      icon.title = QString::fromStdString(comments->first).trimmed();
      icon.comment = QString::fromStdString(comments->second).trimmed();
    }
    if (auto banner = view.card->ReadBannerRGBA8(index))
    {
      const QImage img(reinterpret_cast<const uchar*>(banner->data()),
                       Memcard::MEMORY_CARD_BANNER_WIDTH, Memcard::MEMORY_CARD_BANNER_HEIGHT,
                       QImage::Format_ARGB32);
      icon.banner = QPixmap::fromImage(img.copy());
    }
    if (auto frames = view.card->ReadAnimRGBA8(index))
    {
      for (const auto& frame : *frames)
      {
        const QImage img(reinterpret_cast<const uchar*>(frame.image_data.data()),
                         Memcard::MEMORY_CARD_ICON_WIDTH, Memcard::MEMORY_CARD_ICON_HEIGHT,
                         QImage::Format_ARGB32);
        icon.frames.push_back(QPixmap::fromImage(img.copy()));
        icon.delays.push_back(std::max<int>(1, frame.delay) * 4);
      }
    }
    view.saves.push_back(std::move(icon));
  }
}

void BigPictureWindow::HandleMemcard(Action action)
{
  constexpr int COLS = 5;
  CardView& card = m_cards[m_mc_card];
  const int count = static_cast<int>(card.saves.size());

  if (m_mc_actions_open)
  {
    const int items = m_mc_confirm_erase ? 2 : 4;
    switch (action)
    {
    case Action::Down:
      m_mc_action = (m_mc_action + 1) % items;
      m_audio->Play(Sound::Move);
      break;
    case Action::Up:
      m_mc_action = (m_mc_action + items - 1) % items;
      m_audio->Play(Sound::Move);
      break;
    case Action::Back:
      m_mc_actions_open = false;
      m_mc_confirm_erase = false;
      m_audio->Play(Sound::Cancel);
      break;
    case Action::Accept:
    {
      if (count == 0)
        break;
      const SaveIcon& save = card.saves[std::clamp(m_mc_index, 0, count - 1)];
      CardView& other = m_cards[1 - m_mc_card];
      if (m_mc_confirm_erase)
      {
        if (m_mc_action == 0)
        {
          RemoveSave(card, save.index);
          m_audio->Play(Sound::Erase);
          Toast(tr("Sauvegarde effacée"));
          LoadCard(m_mc_card);
          m_mc_index = std::max(0, m_mc_index - 1);
        }
        else
        {
          m_audio->Play(Sound::Cancel);
        }
        m_mc_actions_open = false;
        m_mc_confirm_erase = false;
        break;
      }
      if (m_mc_action == 0 || m_mc_action == 1)  // copy / move
      {
        if (!other.card)
        {
          m_audio->Play(Sound::Error);
          Toast(tr("L'autre emplacement n'a pas de carte mémoire utilisable"));
          m_mc_actions_open = false;
          break;
        }
        const auto result =
            static_cast<Memcard::GCMemcardImportFileRetVal>(ImportSave(other, save.index, card));
        if (result != Memcard::GCMemcardImportFileRetVal::SUCCESS)
        {
          m_audio->Play(Sound::Error);
          Toast(result == Memcard::GCMemcardImportFileRetVal::TITLEPRESENT ?
                    tr("Cette sauvegarde existe déjà sur l'autre carte") :
                    tr("Pas assez de place sur l'autre carte"));
          m_mc_actions_open = false;
          break;
        }
        if (m_mc_action == 1)
        {
          RemoveSave(card, save.index);
          m_audio->Play(Sound::LoadState);  // "Memory Card Move"
          Toast(tr("Sauvegarde déplacée"));
        }
        else
        {
          m_audio->Play(Sound::SaveState);  // "Memory Card Copy"
          Toast(tr("Sauvegarde copiée"));
        }
        LoadCard(0);
        LoadCard(1);
        m_mc_index = std::clamp(m_mc_index, 0,
                                std::max(0, static_cast<int>(m_cards[m_mc_card].saves.size()) - 1));
        m_mc_actions_open = false;
      }
      else if (m_mc_action == 2)  // erase -> confirm
      {
        m_mc_confirm_erase = true;
        m_mc_action = 1;  // "Annuler" by default
        m_audio->Play(Sound::Toggle);
      }
      else
      {
        m_mc_actions_open = false;
        m_audio->Play(Sound::Cancel);
      }
      break;
    }
    default:
      break;
    }
    return;
  }

  if (m_xmb && (action == Action::Up || action == Action::Down || action == Action::Left ||
                action == Action::Right))
  {
    // Cross bar: the two cards side by side, the saves of the chosen one below it
    if (action == Action::Up || action == Action::Down)
    {
      const int next = m_mc_index + (action == Action::Down ? 1 : -1);
      if (next >= 0 && next < count)
      {
        m_mc_index = next;
        m_audio->Play(Sound::Move);
      }
    }
    else if ((action == Action::Right) != (m_mc_card == 1))
    {
      m_mc_card = action == Action::Right ? 1 : 0;
      m_mc_index = 0;
      m_audio->Play(Sound::Page);
    }
    return;
  }

  switch (action)
  {
  case Action::Right:
    if (count > 0 && m_mc_index % COLS < COLS - 1 && m_mc_index + 1 < count)
    {
      m_mc_index++;
      m_audio->Play(Sound::Move);
    }
    else if (m_mc_card == 0)
    {
      m_mc_card = 1;
      m_mc_index = 0;
      m_audio->Play(Sound::Page);
    }
    break;
  case Action::Left:
    if (count > 0 && m_mc_index % COLS > 0)
    {
      m_mc_index--;
      m_audio->Play(Sound::Move);
    }
    else if (m_mc_card == 1)
    {
      m_mc_card = 0;
      m_mc_index = std::min<int>(COLS - 1, std::max(0, static_cast<int>(m_cards[0].saves.size()) - 1));
      m_audio->Play(Sound::Page);
    }
    break;
  case Action::Down:
    if (m_mc_index + COLS < count)
    {
      m_mc_index += COLS;
      m_audio->Play(Sound::Move);
    }
    break;
  case Action::Up:
    if (m_mc_index - COLS >= 0)
    {
      m_mc_index -= COLS;
      m_audio->Play(Sound::Move);
    }
    break;
  case Action::PageUp:
  case Action::PageDown:
    m_mc_card = action == Action::PageDown ? 1 : 0;
    m_mc_index = 0;
    m_audio->Play(Sound::Page);
    break;
  case Action::Accept:
    if (count > 0 && card.card)
    {
      m_mc_actions_open = true;
      m_mc_confirm_erase = false;
      m_mc_action = 0;
      m_audio->Play(Sound::Confirm);
    }
    else
    {
      m_audio->Play(Sound::Error);
    }
    break;
  case Action::Back:
    m_audio->Play(Sound::Back);
    BeginTransition(-1);
    m_mode = m_mode_before_memcard;
    break;
  default:
    break;
  }
}

void BigPictureWindow::DrawXmbSidePanel(QPainter& painter, const QString& title,
                                        const std::vector<QString>& items, int selected,
                                        int danger, qreal e,
                                        const std::function<void(int)>& click)
{
  // The panel that slides in from the right with what can be done with the chosen line
  const qreal k = height() / 1080.0;
  const qreal W = QWidget::width(), H = height();
  m_hits.clear();
  painter.fillRect(QRectF(0, 0, W, H), WithAlpha(QColor(4, 4, 10), 0.45 * e));
  const qreal pw = 500 * k;
  const QRectF panel(W - pw * e, 0, pw, H);
  painter.fillRect(panel, WithAlpha(SURFACE_DEEP, 0.97));
  painter.fillRect(QRectF(panel.left(), 0, std::max<qreal>(1, k), H), LINE);
  painter.setFont(Font(true, int(26 * k), 700));
  painter.setPen(TEXT);
  painter.drawText(QRectF(panel.left() + 36 * k, 170 * k, pw - 72 * k, 110 * k),
                   Qt::TextWordWrap | Qt::AlignLeft | Qt::AlignBottom, title);
  for (int i = 0; i < static_cast<int>(items.size()); ++i)
  {
    const QRectF r(panel.left() + 24 * k, 310 * k + i * 70 * k, pw - 48 * k, 62 * k);
    const bool on = i == selected;
    if (on)
    {
      painter.setPen(Qt::NoPen);
      painter.setBrush(TEXT);
      painter.drawRoundedRect(r, 14 * k, 14 * k);
    }
    painter.setFont(Font(false, int(21 * k), on ? 700 : 500));
    painter.setPen(on ? BG : (i == danger ? DANGER : TEXT));
    painter.drawText(r.adjusted(22 * k, 0, 0, 0), Qt::AlignVCenter, items[i]);
    AddHit(r, [click, i] { click(i); });
  }
  if (m_icon_style != 4)
  {
    painter.setFont(Font(false, int(17 * k), 400));
    painter.setPen(TEXT_DIM);
    DrawIcon(painter, QStringLiteral("A"), QRectF(panel.left() + 30 * k, H - 86 * k, 36 * k, 36 * k));
    painter.drawText(QRectF(panel.left() + 74 * k, H - 86 * k, 130 * k, 36 * k), Qt::AlignVCenter,
                     tr("Valider"));
    DrawIcon(painter, QStringLiteral("B"), QRectF(panel.left() + 210 * k, H - 86 * k, 36 * k, 36 * k));
    painter.drawText(QRectF(panel.left() + 254 * k, H - 86 * k, 160 * k, 36 * k), Qt::AlignVCenter,
                     tr("Fermer"));
  }
}

void BigPictureWindow::DrawMemcardsXmb(QPainter& painter)
{
  const qreal k = height() / 1080.0;
  const qreal W = width(), H = height();
  const CardView& view = m_cards[m_mc_card];
  const int count = view.card ? static_cast<int>(view.saves.size()) : 0;
  const int cur = std::clamp(m_mc_index, 0, std::max(0, count - 1));
  m_mc_x += (m_mc_card - m_mc_x) * 0.22;
  if (std::abs(m_mc_card - m_mc_x) < 0.002)
    m_mc_x = m_mc_card;
  m_mc_y += (cur - m_mc_y) * 0.26;
  if (std::abs(cur - m_mc_y) < 0.002)
    m_mc_y = cur;

  const qreal bar_y = 236 * k, cross_x = 430 * k, step_x = 200 * k;

  QFont label = Font(false, int(15 * k), 600);
  label.setLetterSpacing(QFont::AbsoluteSpacing, 3 * k);
  painter.setFont(label);
  painter.setPen(WithAlpha(TEXT, 0.62));
  painter.drawText(QRectF(80 * k, 52 * k, 900 * k, 26 * k), Qt::AlignVCenter,
                   tr("CARTES MÉMOIRE GAMECUBE"));

  // ---- The two cards
  for (int c = 0; c < 2; ++c)
  {
    const qreal d = c - m_mc_x;
    const qreal x = cross_x + d * step_x;
    const qreal f = std::clamp<qreal>(1 - std::abs(d), 0, 1);
    const qreal size = (58 + 38 * f) * k;
    if (f > 0.01)
    {
      QRadialGradient halo(QPointF(x, bar_y), size * 1.25);
      halo.setColorAt(0, WithAlpha(TEXT, 0.16 * f));
      halo.setColorAt(1, WithAlpha(TEXT, 0));
      painter.fillRect(QRectF(x - size * 1.3, bar_y - size * 1.3, size * 2.6, size * 2.6), halo);
    }
    DrawGlyph(painter, G_CARD, QRectF(x - size / 2, bar_y - size / 2, size, size),
              WithAlpha(TEXT, 0.42 + 0.58 * f), 1.35);
    painter.setFont(Font(false, int((16 + 4 * f) * k), 600));
    painter.setPen(WithAlpha(TEXT, 0.45 + 0.55 * f));
    painter.drawText(QRectF(x - 150 * k, bar_y + size / 2 + 6 * k, 300 * k, 30 * k), Qt::AlignCenter,
                     f > 0.5 ? (c == 0 ? tr("Emplacement A") : tr("Emplacement B")) :
                               (c == 0 ? QStringLiteral("A") : QStringLiteral("B")));
    AddHit(QRectF(x - step_x / 2, bar_y - 70 * k, step_x, 150 * k), [this, c] {
      if (c != m_mc_card && !m_mc_actions_open)
      {
        m_mc_card = c;
        m_mc_index = 0;
        m_audio->Play(Sound::Page);
      }
    });
  }
  if (view.card)
  {
    painter.setFont(Font(false, int(19 * k), 400));
    painter.setPen(WithAlpha(TEXT, 0.72));
    painter.drawText(QRectF(cross_x + 2 * step_x - 60 * k, bar_y - 20 * k, 700 * k, 40 * k), Qt::AlignVCenter,
                     tr("%1 blocs libres").arg(view.free_blocks));
  }

  // ---- The saves of the chosen card
  const qreal sel_y = bar_y + 206 * k;
  const qreal above_y = bar_y - 140 * k;
  const auto item_y = [&](qreal d) {
    if (d >= 0)
      return d <= 1 ? sel_y + d * 128 * k : sel_y + 128 * k + (d - 1) * 86 * k;
    const qreal a = -d;
    return a <= 1 ? sel_y + (above_y - sel_y) * a : above_y - (a - 1) * 86 * k;
  };
  const qreal fade = std::clamp<qreal>(1 - std::abs(m_mc_card - m_mc_x) * 1.6, 0, 1);
  const qreal text_x = cross_x + 96 * k;
  const qreal text_w = W - text_x - 760 * k;
  if (count == 0)
  {
    painter.setOpacity(fade);
    painter.setFont(Font(true, int(30 * k), 700));
    painter.setPen(TEXT);
    painter.drawText(QRectF(cross_x - 48 * k, sel_y - 24 * k, W * 0.7, 48 * k), Qt::AlignVCenter,
                     view.card ? tr("Aucune sauvegarde") : view.error);
    painter.setOpacity(1.0);
  }
  for (int i = std::max(0, cur - 4); i < std::min(count, cur + 10); ++i)
  {
    const SaveIcon& save = view.saves[i];
    const qreal d = i - m_mc_y;
    const qreal y = item_y(d);
    if (y < -90 * k || y > H - 96 * k)
      continue;
    const qreal f = std::clamp<qreal>(1 - std::abs(d), 0, 1);
    qreal alpha = fade * (0.50 + 0.50 * f);
    if (d < -0.5)
      alpha *= std::max<qreal>(0.2, 1 - (-d - 0.5) * 0.35);
    if (y > H - 220 * k)
      alpha *= std::clamp<qreal>((H - 96 * k - y) / (124 * k), 0, 1);
    painter.setOpacity(alpha);
    const qreal sz = (52 + 44 * f) * k;
    if (!save.frames.empty())
    {
      int total = 0;
      for (int delay : save.delays)
        total += delay;
      int tick = f > 0.5 ? static_cast<int>(m_time * 60) % std::max(1, total) : 0;
      size_t frame = 0;
      while (frame + 1 < save.frames.size() && tick >= save.delays[frame])
        tick -= save.delays[frame++];
      painter.drawPixmap(QRectF(cross_x - sz / 2, y - sz / 2, sz, sz), save.frames[frame],
                         QRectF(save.frames[frame].rect()));
    }
    else
    {
      DrawGlyph(painter, G_SAVE, QRectF(cross_x - sz * 0.3, y - sz * 0.3, sz * 0.6, sz * 0.6), TEXT, 1.5);
    }
    const QFont tf = Font(true, int((24 + 12 * f) * k), f > 0.5 ? 700 : 500);
    painter.setFont(tf);
    painter.setPen(TEXT);
    const bool two = f > 0.4;
    painter.drawText(QRectF(text_x, y - (two ? 44 * k * f + 22 * k * (1 - f) : 22 * k), text_w, 44 * k),
                     Qt::AlignVCenter, QFontMetricsF(tf).elidedText(save.title, Qt::ElideRight, text_w));
    if (two)
    {
      const QFont sf = Font(false, int(19 * k), 400);
      painter.setFont(sf);
      painter.setPen(WithAlpha(TEXT_SOFT, f));
      QString sub = tr("%n bloc(s)", "", save.blocks);
      if (!save.comment.isEmpty())
        sub = save.comment + QStringLiteral("  ·  ") + sub;
      painter.drawText(QRectF(text_x, y + 6 * k, text_w, 30 * k), Qt::AlignVCenter,
                       QFontMetricsF(sf).elidedText(sub, Qt::ElideRight, text_w));
    }
    painter.setOpacity(1.0);
    AddHit(QRectF(cross_x - 70 * k, y - 44 * k, text_w + 170 * k, 88 * k), [this, i] {
      if (m_mc_actions_open)
        return;
      if (i == m_mc_index)
      {
        HandleAction(Action::Accept);
      }
      else
      {
        m_mc_index = i;
        m_audio->Play(Sound::Move);
      }
    });
  }

  // ---- The banner of the chosen save, on the right
  if (count > 0 && !view.saves[cur].banner.isNull())
  {
    const SaveIcon& save = view.saves[cur];
    const qreal bw = 576 * k, bh = 192 * k;
    const QRectF br(W - 96 * k - bw, bar_y + 130 * k, bw, bh);
    painter.setOpacity(fade);
    painter.fillRect(br.adjusted(-10 * k, -10 * k, 10 * k, 10 * k), WithAlpha(QColor(6, 6, 14), 0.55));
    painter.drawPixmap(br, save.banner, QRectF(save.banner.rect()));
    painter.setOpacity(1.0);
  }

  DrawHeader(painter, QString(), QString());

  if (m_mc_actions_open)
  {
    m_mc_panel_t = std::min<qreal>(1, m_mc_panel_t + 0.12);
    const QString other = m_mc_card == 0 ? tr("B") : tr("A");
    std::vector<QString> items;
    if (m_mc_confirm_erase)
      items = {tr("Effacer définitivement"), tr("Annuler")};
    else
      items = {tr("Copier vers l'emplacement %1").arg(other),
               tr("Déplacer vers l'emplacement %1").arg(other), tr("Effacer"), tr("Annuler")};
    DrawXmbSidePanel(painter,
                     m_mc_confirm_erase ? tr("Effacer cette sauvegarde ?") :
                     count > 0          ? view.saves[cur].title :
                                          tr("Sauvegarde"),
                     items, m_mc_action, m_mc_confirm_erase ? 0 : 2, EaseOut(m_mc_panel_t),
                     [this](int i) {
                       m_mc_action = i;
                       HandleAction(Action::Accept);
                     });
    return;
  }
  m_mc_panel_t = 0;
  DrawHints(painter, {{QStringLiteral("Control_Stick"), tr("Naviguer")}},
            {{QStringLiteral("A"), tr("Options")}, {QStringLiteral("B"), tr("Retour")}});
}

void BigPictureWindow::DrawMemcards(QPainter& painter)
{
  if (m_xmb)
  {
    DrawMemcardsXmb(painter);
    return;
  }
  const qreal k = height() / 1080.0;
  constexpr int COLS = 5;
  const qreal top = 120 * k;

  painter.setFont(Font(true, int(48 * k), 700));
  painter.setPen(TEXT);
  painter.drawText(QRectF(80 * k, 40 * k, width(), 70 * k), Qt::AlignVCenter,
                   tr("Cartes mémoire"));

  const qreal gap = 60 * k;
  // Cards a little taller than wide, like the real ones, side by side in the middle
  const qreal pw = std::min<qreal>((width() - 160 * k - gap) / 2, 660 * k);
  const qreal cards_x = (width() - 2 * pw - gap) / 2;
  for (int slot = 0; slot < 2; ++slot)
  {
    const CardView& view = m_cards[slot];
    const bool active = slot == m_mc_card;
    // Each slot is drawn as a memory card: the saves live in its label
    const QRectF card(cards_x + slot * (pw + gap), top + 20 * k, pw, 640 * k);
    DrawMemoryCard(painter, card, slot == 0 ? tr("Emplacement A") : tr("Emplacement B"), active);
    const QRectF panel = card.adjusted(28 * k, 56 * k, -28 * k, -112 * k);
    painter.setPen(QPen(QColor(96, 101, 128), 2 * k));
    painter.setBrush(SURFACE_DEEP);
    painter.drawRoundedRect(panel, 18 * k, 18 * k);

    painter.setFont(Font(true, int(24 * k), 700));
    painter.setPen(TEXT);
    painter.drawText(QRectF(panel.left() + 30 * k, panel.top() + 22 * k, panel.width(), 40 * k),
                     Qt::AlignVCenter, tr("Sauvegardes"));
    painter.setFont(Font(false, int(19 * k), 400));
    painter.setPen(TEXT_SOFT);
    painter.drawText(QRectF(panel.left(), panel.top() + 22 * k, panel.width() - 30 * k, 40 * k),
                     Qt::AlignVCenter | Qt::AlignRight,
                     view.card ? tr("%1 blocs libres").arg(view.free_blocks) : QString());

    if (!view.card)
    {
      painter.setFont(Font(false, int(22 * k), 500));
      painter.setPen(TEXT_SOFT);
      painter.drawText(panel, Qt::AlignCenter, view.error);
      continue;
    }
    if (view.saves.empty())
    {
      painter.setFont(Font(false, int(22 * k), 500));
      painter.setPen(TEXT_SOFT);
      painter.drawText(panel, Qt::AlignCenter, tr("Aucune sauvegarde"));
      continue;
    }

    // Grid of animated save icons, like the GameCube's memory card screen
    const qreal cell = (panel.width() - 60 * k) / COLS;
    const qreal icon = std::min<qreal>(cell - 24 * k, 96 * k);
    const qreal grid_top = panel.top() + 90 * k;
    const int rows_visible = int((panel.height() - 110 * k) / cell);
    const int sel_row = active ? m_mc_index / COLS : 0;
    const int first_row = std::max(0, sel_row - rows_visible + 1);
    for (int i = 0; i < static_cast<int>(view.saves.size()); ++i)
    {
      const int row = i / COLS - first_row;
      if (row < 0 || row >= rows_visible)
        continue;
      const SaveIcon& save = view.saves[i];
      const QRectF cellr(panel.left() + 30 * k + (i % COLS) * cell, grid_top + row * cell, cell,
                         cell);
      const bool focused = active && i == m_mc_index;
      if (focused)
      {
        painter.setPen(Qt::NoPen);
        painter.setBrush(RAISED);
        painter.drawRoundedRect(cellr.adjusted(6 * k, 6 * k, -6 * k, -6 * k), 16 * k, 16 * k);
        const qreal pulse = 0.75 + 0.25 * std::sin(m_time * 3.2);
        QColor ring = TEXT;
        ring.setAlphaF(static_cast<float>(pulse));
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(ring, 3 * k));
        painter.drawRoundedRect(cellr.adjusted(6 * k, 6 * k, -6 * k, -6 * k), 16 * k, 16 * k);
      }
      if (!save.frames.empty())
      {
        int total = 0;
        for (int d : save.delays)
          total += d;
        int tick = static_cast<int>(m_time * 60) % std::max(1, total);
        size_t f = 0;
        while (f + 1 < save.frames.size() && tick >= save.delays[f])
          tick -= save.delays[f++];
        const qreal sz = focused ? icon * 1.12 : icon;
        painter.drawPixmap(QRectF(cellr.center().x() - sz / 2, cellr.center().y() - sz / 2, sz, sz),
                           save.frames[f], QRectF(save.frames[f].rect()));
      }
    }

    // Details of the focused save
    if (active)
    {
      const SaveIcon& save =
          view.saves[std::clamp(m_mc_index, 0, static_cast<int>(view.saves.size()) - 1)];
      const QRectF info(card.left(), card.bottom() + 24 * k, card.width(), 180 * k);
      painter.setPen(Qt::NoPen);
      painter.setBrush(SURFACE);
      painter.drawRoundedRect(info, 22 * k, 22 * k);
      const QRectF br(info.left() + 24 * k, info.top() + 24 * k, 288 * k, 96 * k);
      if (!save.banner.isNull())
        painter.drawPixmap(br, save.banner, QRectF(save.banner.rect()));
      const qreal tx = br.right() + 24 * k;
      painter.setFont(Font(true, int(24 * k), 700));
      painter.setPen(TEXT);
      painter.drawText(QRectF(tx, info.top() + 24 * k, info.right() - tx - 20 * k, 36 * k),
                       Qt::AlignVCenter,
                       painter.fontMetrics().elidedText(save.title, Qt::ElideRight,
                                                        int(info.right() - tx - 20 * k)));
      painter.setFont(Font(false, int(19 * k), 400));
      painter.setPen(TEXT_SOFT);
      painter.drawText(QRectF(tx, info.top() + 64 * k, info.right() - tx - 20 * k, 32 * k),
                       Qt::AlignVCenter,
                       painter.fontMetrics().elidedText(save.comment, Qt::ElideRight,
                                                        int(info.right() - tx - 20 * k)));
      painter.drawText(QRectF(tx, info.top() + 100 * k, info.right() - tx - 20 * k, 32 * k),
                       Qt::AlignVCenter, tr("%n bloc(s)", "", save.blocks));
    }
  }

  // Action list
  if (m_mc_actions_open)
  {
    painter.fillRect(rect(), QColor(9, 7, 20, 170));
    const QString other = m_mc_card == 0 ? tr("B") : tr("A");
    std::vector<QString> items;
    if (m_mc_confirm_erase)
      items = {tr("Effacer définitivement"), tr("Annuler")};
    else
      items = {tr("Copier vers l'emplacement %1").arg(other),
               tr("Déplacer vers l'emplacement %1").arg(other), tr("Effacer"), tr("Annuler")};
    const qreal bw = 640 * k;
    const qreal bh = 90 * k + items.size() * 84 * k;
    const QRectF box((width() - bw) / 2, (height() - bh) / 2, bw, bh);
    painter.setPen(Qt::NoPen);
    painter.setBrush(SURFACE);
    painter.drawRoundedRect(box, 26 * k, 26 * k);
    painter.setFont(Font(true, int(28 * k), 700));
    painter.setPen(TEXT);
    painter.drawText(QRectF(box.left(), box.top() + 20 * k, bw, 50 * k), Qt::AlignCenter,
                     m_mc_confirm_erase ? tr("Effacer cette sauvegarde ?") : tr("Sauvegarde"));
    qreal y = box.top() + 84 * k;
    for (int i = 0; i < static_cast<int>(items.size()); ++i)
    {
      const QRectF r(box.left() + 28 * k, y, bw - 56 * k, 72 * k);
      const bool sel = i == m_mc_action;
      if (sel)
      {
        painter.setBrush(TEXT);
        painter.setPen(Qt::NoPen);
        painter.drawRoundedRect(r, 14 * k, 14 * k);
      }
      painter.setFont(Font(false, int(23 * k), sel ? 600 : 500));
      const bool danger = (m_mc_confirm_erase && i == 0) || (!m_mc_confirm_erase && i == 2);
      painter.setPen(sel ? BG : (danger ? DANGER : TEXT));
      painter.drawText(r.adjusted(24 * k, 0, 0, 0), Qt::AlignVCenter, items[i]);
      y += 84 * k;
    }
  }

  DrawHints(painter,
            {{QStringLiteral("L"), QString()}, {QStringLiteral("R"), tr("Emplacement")}},
            {{QStringLiteral("A"), tr("Choisir")}, {QStringLiteral("B"), tr("Retour")}});
}

// ================================================================== controllers

namespace
{
bool Contains(const std::string& s, const char* what)
{
  std::string a = s, b = what;
  const auto lower = [](std::string& x) {
    std::transform(x.begin(), x.end(), x.begin(),
                   [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
  };
  lower(a);
  lower(b);
  return a.find(b) != std::string::npos;
}

// A Switch-protocol controller (Pro Controller, Joy-Con, 8BitDo and others in Switch mode) is
// read properly by SDL. Windows also shows it through DirectInput and Windows.Gaming.Input,
// which can't decode its reports: those twins send phantom presses (buttons flickering, axes
// stuck at 100 %). While SDL has such a controller, they are ignored.
bool IsSwitchTwin(const std::string& d)
{
  const bool dinput = d.rfind("DInput/", 0) == 0, wgi = d.rfind("WGInput/", 0) == 0;
  if (!dinput && !wgi)
    return false;
  bool sdl_switch = false;
  for (const std::string& other : g_controller_interface.GetAllDeviceStrings())
  {
    if (other.rfind("SDL/", 0) == 0 &&
        (Contains(other, "Switch") || Contains(other, "Pro Controller") ||
         Contains(other, "Joy-Con")))
    {
      sdl_switch = true;
      break;
    }
  }
  if (!sdl_switch)
    return false;
  return Contains(d, "Pro Controller") || Contains(d, "Joy-Con") ||
         Contains(d, "Wireless Gamepad") || Contains(d, "Switch") ||
         (wgi && (Contains(d, "HID") || Contains(d, "Contrôleur de jeu") ||
                  Contains(d, "game controller")));
}

bool IsIgnoredDevice(const std::string& d)
{
  return d.find("Keyboard") != std::string::npos || d.find("Mouse") != std::string::npos ||
         d.rfind("DSUClient", 0) == 0 || d.rfind("Android", 0) == 0 || IsSwitchTwin(d);
}

int SourcePriority(const std::string& d)
{
  if (d.rfind("SDL/", 0) == 0)
    return 0;
  if (d.rfind("XInput/", 0) == 0)
    return 1;
  if (d.rfind("WGInput/", 0) == 0)
    return 2;
  return 3;
}

bool IsPressInput(const std::string& name)
{
  for (const char* prefix : {"Button", "Pad ", "Shoulder", "Start", "Back", "Guide", "Thumb",
                             "Trigger", "Home", "Select", "Plus", "Minus", "Misc", "Paddle"})
  {
    if (name.rfind(prefix, 0) == 0)
      return true;
  }
  return false;
}

// Devices with a NEW press since the last poll. A press is a clear edge (below 25 %, then above
// 75 %): an input stuck down, or one hovering around the middle (a trigger read as an axis,
// a noisy pad), never counts, so such a controller can't keep taking player 1 over.
std::set<std::string> s_new_press;
std::map<std::string, bool> s_input_down;

void UpdateNewPresses()
{
  s_new_press.clear();
  std::set<std::string> seen;
  for (const std::string& d : g_controller_interface.GetAllDeviceStrings())
  {
    ciface::Core::DeviceQualifier dq;
    dq.FromString(d);
    const auto device = g_controller_interface.FindDevice(dq);
    if (!device)
      continue;
    for (const auto* input : device->Inputs())
    {
      if (!IsPressInput(input->GetName()))
        continue;
      const std::string key = d + '|' + input->GetName();
      seen.insert(key);
      const ControlState v = input->GetState();
      const auto it = s_input_down.find(key);
      if (it == s_input_down.end())
      {
        s_input_down[key] = v > 0.5;  // first look: just the baseline
        continue;
      }
      const bool down = it->second ? v > 0.25 : v > 0.75;
      if (down && !it->second)
        s_new_press.insert(d);
      it->second = down;
    }
  }
  std::erase_if(s_input_down, [&seen](const auto& kv) { return !seen.contains(kv.first); });
}

bool DeviceHasPress(const std::string& device_string)
{
  return s_new_press.contains(device_string);
}

QString DeviceDisplayName(const std::string& device_string)
{
  ciface::Core::DeviceQualifier dq;
  dq.FromString(device_string);
  QString name = QString::fromStdString(dq.name.empty() ? device_string : dq.name);
  if (dq.source == "Switch2")
    name += QStringLiteral(" (Bluetooth)");
  return name;
}

bool LooksLikeGameCube(const std::string& d)
{
  std::string lower = d;
  std::transform(lower.begin(), lower.end(), lower.begin(),
                 [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
  return lower.find("gamecube") != std::string::npos;
}

bool PortActive(int port)
{
  return Config::Get(Config::GetInfoForSIDevice(port)) != SerialInterface::SIDEVICE_NONE;
}
}  // namespace

std::string BigPictureWindow::PressedDevice(const std::vector<std::string>& exclude) const
{
  std::string best;
  for (const std::string& d : g_controller_interface.GetAllDeviceStrings())
  {
    if (IsIgnoredDevice(d) || std::find(exclude.begin(), exclude.end(), d) != exclude.end())
      continue;
    if (!DeviceHasPress(d))
      continue;
    if (best.empty() || SourcePriority(d) < SourcePriority(best))
      best = d;
  }
  return best;
}

void BigPictureWindow::PollDevices()
{
  if (!m_active)
    return;
#ifdef _WIN32
  // Bluetooth of the Switch 2 controllers: show connections and failures.
  {
    const QString bt = QString::fromStdString(ciface::Switch2BLE::GetStatus());
    if (bt != m_bt_status)
    {
      const bool first = m_bt_status.isEmpty();
      m_bt_status = bt;
      if (!first && (bt.startsWith(QStringLiteral("Échec")) ||
                     bt.startsWith(QStringLiteral("Connectée")) ||
                     bt.startsWith(QStringLiteral("Manette trouvée"))))
        Notify(QStringLiteral("Bluetooth : ") + bt);
    }
  }
#endif
  switch (m_mode)
  {
  case Mode::Setup:
  case Mode::Remap:
  case Mode::Calibrate:
  case Mode::PadTest:
  case Mode::WiiTest:
  case Mode::DeviceDiag:
  case Mode::Launching:
  case Mode::Closing:
    return;
  default:
    break;
  }
  const qint64 now = m_clock.elapsed();
  UpdateNewPresses();

  // Player 1 on a Windows twin of a Switch-protocol controller: move it to the SDL one.
  if (auto* pad0 = PadController(0); pad0 && now - m_last_switch > 1500)
  {
    const std::string current = pad0->GetDefaultDevice().ToString();
    if (IsSwitchTwin(current))
    {
      for (const std::string& d : g_controller_interface.GetAllDeviceStrings())
      {
        if (d.rfind("SDL/", 0) == 0 && !IsIgnoredDevice(d) &&
            (Contains(d, "Switch") || Contains(d, "Pro Controller") || Contains(d, "Joy-Con")))
        {
          SwitchPort(0, d, true);
          break;
        }
      }
    }
  }

  // Devices already in use on some port.
  std::vector<std::string> used;
  bool used_pressed = false;
  for (int port = 0; port < 4; ++port)
  {
    if (port > 0 && !PortActive(port))
      continue;
    if (auto* pad = PadController(port))
    {
      const std::string d = pad->GetDefaultDevice().ToString();
      used.push_back(d);
      used_pressed |= DeviceHasPress(d);
    }
  }
  // A controller in use is being pressed: its twin seen through another backend
  // (XInput / WGInput / SDL) must not be taken for a new controller.
  if (used_pressed)
    return;

  if (m_mode == Mode::Players)
  {
    const std::string d = PressedDevice(used);
    if (d.empty())
      return;
    for (int port = 1; port < 4; ++port)
    {
      if (PortActive(port))
        continue;
      Config::SetBaseOrCurrent(Config::GetInfoForSIDevice(port),
                               SerialInterface::SIDEVICE_GC_CONTROLLER);
      SwitchPort(port, d, false);
      m_audio->Play(Sound::Confirm);
      return;
    }
    m_audio->Play(Sound::Error);
    return;
  }

  if (!Prefs::AutoSwitchController() || now - m_last_switch < 1200)
    return;
  const std::string d = PressedDevice(used);
  if (!d.empty())
    SwitchPort(0, d, true);
}

void BigPictureWindow::SwitchPort(int port, const std::string& device, bool announce)
{
  auto* pad = PadController(port);
  if (!pad)
    return;
  m_last_switch = m_clock.elapsed();
  // Keep the settings of the controller being replaced.
  if (port == 0 || PortActive(port))
    SaveBigPictureDeviceProfile(port);

  bool needs_setup = false;
  if (!LoadBigPictureDeviceProfile(port, device) && !ApplyGameCubeProfile(port, device))
  {
    if (LooksLikeGameCube(device) || !ApplyStandardGamepadProfile(port, device))
    {
      const auto lock = ControllerEmu::EmulatedController::GetStateLock();
      ciface::Core::DeviceQualifier dq;
      dq.FromString(device);
      pad->SetDefaultDevice(dq);
      pad->UpdateReferences(g_controller_interface);
      needs_setup = true;
    }
  }
  SaveBigPicturePads();
  m_prev_held = ~0u;  // the press that caused the switch must not trigger anything

  const QString name = DeviceDisplayName(device);
  if (announce)
    Notify(tr("Joueur %1 : %2").arg(port + 1).arg(name));
  if (needs_setup && port == 0 && Core::IsUninitialized(Core::System::GetInstance()) &&
      (m_mode == Mode::Library || m_mode == Mode::Menu) && isVisible())
  {
    // A new GameCube controller: its buttons are learned once, then remembered.
    StartSetup(0);
  }
  else if (needs_setup && announce)
  {
    Notify(tr("%1 : configure-la dans Réglages › Manettes").arg(name));
  }
}

void BigPictureWindow::OnDevicesChanged()
{
  QStringList now;
  for (const std::string& d : g_controller_interface.GetAllDeviceStrings())
    now << QString::fromStdString(d);
  QString added, removed;
  for (const QString& d : now)
  {
    if (!m_known_devices.contains(d) && !IsIgnoredDevice(d.toStdString()) && added.isEmpty())
      added = d;
  }
  for (const QString& d : m_known_devices)
  {
    if (!now.contains(d) && !IsIgnoredDevice(d.toStdString()) && removed.isEmpty())
      removed = d;
  }
  m_known_devices = now;
  if (!m_active)
    return;
  QTimer::singleShot(800, this, [this] { CheckDrivers(); });

  if (!added.isEmpty())
    Notify(tr("Manette connectée : %1").arg(DeviceDisplayName(added.toStdString())));
  else if (!removed.isEmpty())
    Notify(tr("Manette déconnectée : %1").arg(DeviceDisplayName(removed.toStdString())));

  // Player 1 lost its controller: take another one that is plugged in.
  auto* pad = PadController(0);
  if (!pad || !Prefs::AutoSwitchController() || g_controller_interface.FindDevice(pad->GetDefaultDevice()))
    return;
  std::string best;
  for (const std::string& d : g_controller_interface.GetAllDeviceStrings())
  {
    if (!IsIgnoredDevice(d) && (best.empty() || SourcePriority(d) < SourcePriority(best)))
      best = d;
  }
  if (!best.empty())
    SwitchPort(0, best, true);
}

void BigPictureWindow::Notify(const QString& text)
{
  const bool over_game = m_mode == Mode::InGame || !isVisible();
  if (!over_game)
  {
    Toast(text);
    return;
  }
  // Over the game: a small click-through window, top right.
  QScreen* screen = windowHandle() ? windowHandle()->screen() : QGuiApplication::primaryScreen();
  if (!screen)
    return;
  const QRect g = screen->geometry();
  const qreal k = g.height() / 1080.0;
  m_notify_text = text;
  m_notify_t = 0;
  QFont font(m_text_family);
  font.setPixelSize(int(64 * k * 0.34));
  font.setWeight(QFont::DemiBold);
  const int w = int(QFontMetricsF(font).horizontalAdvance(text) + 140 * k);
  const int h = int(80 * k);
  m_notifier->setGeometry(g.right() - w - int(40 * k), g.top() + int(40 * k), w, h);
  m_notifier->show();
  m_notifier->raise();
  if (!m_notify_timer)
  {
    m_notify_timer = new QTimer(this);
    m_notify_timer->setInterval(16);
    connect(m_notify_timer, &QTimer::timeout, this, [this] {
      m_notify_t += 0.016;
      if (m_notify_t >= 3.0)
      {
        m_notify_timer->stop();
        m_notifier->hide();
        return;
      }
      m_notifier->update();
    });
  }
  m_notify_timer->start();
}

void BigPictureWindow::DrawPlayers(QPainter& painter)
{
  const qreal k = height() / 1080.0;
  QFont label = Font(false, int(18 * k), 600);
  label.setLetterSpacing(QFont::AbsoluteSpacing, 1.5 * k);
  painter.setFont(label);
  painter.setPen(ACCENT_SOFT);
  painter.drawText(QRectF(0, 120 * k, width(), 30 * k), Qt::AlignCenter, tr("MULTIJOUEUR"));
  painter.setFont(Font(true, int(52 * k), 700));
  painter.setPen(TEXT);
  painter.drawText(QRectF(0, 160 * k, width(), 80 * k), Qt::AlignCenter, tr("Qui joue ?"));
  painter.setFont(Font(false, int(22 * k), 400));
  painter.setPen(TEXT_SOFT);
  painter.drawText(QRectF(0, 250 * k, width(), 36 * k), Qt::AlignCenter,
                   tr("Appuie sur un bouton d'une autre manette pour la faire rejoindre."));

  const qreal cw = 380 * k, ch = 420 * k, gap = 36 * k;
  const qreal x0 = (width() - (4 * cw + 3 * gap)) / 2;
  const qreal y = 340 * k;
  for (int port = 0; port < 4; ++port)
  {
    const QRectF r(x0 + port * (cw + gap), y, cw, ch);
    const bool active = port == 0 || PortActive(port);
    const GCPadStatus st = active ? Pad::GetStatus(port) : GCPadStatus{};
    const bool pressed = active && (st.button & 0x1fff) != 0;
    painter.setPen(QPen(active ? (pressed ? ACCENT_SOFT : ACCENT) : LINE, (active ? 3 : 2) * k,
                        active ? Qt::SolidLine : Qt::DashLine));
    painter.setBrush(active ? RAISED : SURFACE_DEEP);
    painter.drawRoundedRect(r, 28 * k, 28 * k);

    painter.setFont(Font(true, int(96 * k), 700));
    painter.setPen(active ? TEXT : TEXT_DIM);
    painter.drawText(QRectF(r.left(), r.top() + 40 * k, cw, 120 * k), Qt::AlignCenter,
                     QString::number(port + 1));
    painter.setFont(Font(false, int(18 * k), 600));
    painter.setPen(active ? ACCENT_SOFT : TEXT_DIM);
    painter.drawText(QRectF(r.left(), r.top() + 170 * k, cw, 30 * k), Qt::AlignCenter,
                     tr("JOUEUR %1").arg(port + 1));

    QString device;
    if (active)
    {
      if (auto* pad = PadController(port))
        device = DeviceDisplayName(pad->GetDefaultDevice().ToString());
    }
    DrawIcon(painter, active ? QStringLiteral("Control_Stick") : QStringLiteral("A"),
             QRectF(r.center().x() - 36 * k, r.top() + 225 * k, 72 * k, 72 * k));
    painter.setFont(Font(false, int(21 * k), 500));
    painter.setPen(active ? TEXT : TEXT_DIM);
    painter.drawText(QRectF(r.left() + 24 * k, r.top() + 310 * k, cw - 48 * k, 90 * k),
                     Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap,
                     active ? device : tr("Appuie sur un bouton pour rejoindre"));
  }
  DrawHints(painter, {}, {{QStringLiteral("X"), tr("Joueur seul")}, {QStringLiteral("B"), tr("Retour")}});
}

void BigPictureWindow::DrawPadTest(QPainter& painter)
{
  const qreal k = height() / 1080.0;
  const GCPadStatus st = Pad::GetStatus(m_test_port);
  const auto on = [&](u16 mask) { return (st.button & mask) != 0; };

  // Header
  QFont label = Font(false, int(18 * k), 600);
  label.setLetterSpacing(QFont::AbsoluteSpacing, 1.5 * k);
  painter.setFont(label);
  painter.setPen(ACCENT_SOFT);
  painter.drawText(QRectF(0, 90 * k, width(), 30 * k), Qt::AlignCenter,
                   tr("TEST DE LA MANETTE — JOUEUR %1").arg(m_test_port + 1));
  QString device;
  if (auto* pad = PadController(m_test_port))
    device = DeviceDisplayName(pad->GetDefaultDevice().ToString());
  painter.setFont(Font(true, int(40 * k), 700));
  painter.setPen(TEXT);
  painter.drawText(QRectF(0, 125 * k, width(), 60 * k), Qt::AlignCenter, device);

  // One panel shaped like the controller, everything at its place on it.
  const QRectF panel(width() / 2.0 - 760 * k, 220 * k, 1520 * k, 660 * k);
  painter.setPen(QPen(LINE, 2 * k));
  painter.setBrush(SURFACE);
  painter.drawRoundedRect(panel, 56 * k, 56 * k);

  // Shoulders: analog value + click
  const auto trigger = [&](bool left, u8 v, bool click) {
    const qreal w = 430 * k, h = 34 * k;
    const qreal x = left ? panel.left() + 150 * k : panel.right() - 150 * k - w;
    const QRectF bar(x, panel.top() + 46 * k, w, h);
    painter.setPen(Qt::NoPen);
    painter.setBrush(SURFACE_DEEP);
    painter.drawRoundedRect(bar, h / 2, h / 2);
    const qreal fill = bar.width() * v / 255.0;
    if (fill > 1)
    {
      painter.setBrush(click ? ACCENT_SOFT : ACCENT);
      painter.drawRoundedRect(left ? QRectF(bar.left(), bar.top(), fill, h) :
                                     QRectF(bar.right() - fill, bar.top(), fill, h),
                              h / 2, h / 2);
    }
    const QRectF icon(left ? bar.left() - 82 * k : bar.right() + 22 * k, bar.center().y() - 30 * k,
                      60 * k, 60 * k);
    DrawIcon(painter, left ? QStringLiteral("L") : QStringLiteral("R"), icon);
    painter.setFont(Font(false, int(17 * k), 600));
    painter.setPen(TEXT_DIM);
    painter.drawText(QRectF(bar.left(), bar.bottom() + 6 * k, bar.width(), 24 * k),
                     (left ? Qt::AlignLeft : Qt::AlignRight) | Qt::AlignVCenter,
                     click ? tr("Clic") : QStringLiteral("%1 %").arg(int(v * 100 / 255)));
  };
  trigger(true, st.triggerLeft, on(PAD_TRIGGER_L));
  trigger(false, st.triggerRight, on(PAD_TRIGGER_R));

  // Sticks, scaled to the GameCube gate (full tilt touches the octagon)
  const auto stick = [&](QPointF c, qreal r, u8 sx, u8 sy, qreal gate, const QString& icon,
                         QColor col) {
    QPolygonF oct;
    for (int i = 0; i < 8; ++i)
    {
      const qreal a = i * std::numbers::pi / 4;
      oct << QPointF(c.x() + std::cos(a) * r, c.y() - std::sin(a) * r);
    }
    painter.setPen(QPen(LINE, 2 * k));
    painter.setBrush(SURFACE_DEEP);
    painter.drawPolygon(oct);
    painter.setPen(QPen(LINE, 1 * k, Qt::DashLine));
    painter.drawLine(QPointF(c.x() - r, c.y()), QPointF(c.x() + r, c.y()));
    painter.drawLine(QPointF(c.x(), c.y() - r), QPointF(c.x(), c.y() + r));
    const qreal x = (sx - 128) / (127.0 * gate), y = (sy - 128) / (127.0 * gate);
    const QPointF p(c.x() + std::clamp<qreal>(x, -1.15, 1.15) * r,
                    c.y() - std::clamp<qreal>(y, -1.15, 1.15) * r);
    painter.setPen(QPen(col, 3 * k));
    painter.drawLine(c, p);
    // The stick's own icon is the knob
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(0, 0, 0, 90));
    painter.drawEllipse(p + QPointF(0, 4 * k), 30 * k, 30 * k);
    DrawIcon(painter, icon, QRectF(p.x() - 32 * k, p.y() - 32 * k, 64 * k, 64 * k));
    painter.setFont(Font(false, int(16 * k), 500));
    painter.setPen(TEXT_DIM);
    painter.drawText(QRectF(c.x() - r, c.y() + r + 8 * k, 2 * r, 24 * k), Qt::AlignCenter,
                     QStringLiteral("X %1   Y %2").arg(int(sx) - 128).arg(int(sy) - 128));
  };
  stick(QPointF(panel.left() + 330 * k, panel.top() + 285 * k), 135 * k, st.stickX, st.stickY,
        0.7937125, QStringLiteral("Control_Stick"), TEXT);
  stick(QPointF(panel.right() - 560 * k, panel.top() + 505 * k), 100 * k, st.substickX,
        st.substickY, 0.7221375, QStringLiteral("C-Stick"), QColor(255, 210, 60));

  // D-pad: the icon variant shows the pressed direction
  QString dir;
  if (on(PAD_BUTTON_UP))
    dir += QLatin1Char('U');
  if (on(PAD_BUTTON_DOWN))
    dir += QLatin1Char('D');
  if (on(PAD_BUTTON_LEFT))
    dir += QLatin1Char('L');
  if (on(PAD_BUTTON_RIGHT))
    dir += QLatin1Char('R');
  QString dpad = QStringLiteral("D-Pad");
  if (!dir.isEmpty() && dir.size() <= 2)
    dpad += QLatin1Char('-') + dir;
  const QPointF dc(panel.left() + 560 * k, panel.top() + 505 * k);
  painter.setPen(Qt::NoPen);
  painter.setBrush(dir.isEmpty() ? SURFACE_DEEP : ACCENT);
  painter.drawEllipse(dc, 78 * k, 78 * k);
  DrawIcon(painter, dpad, QRectF(dc.x() - 58 * k, dc.y() - 58 * k, 116 * k, 116 * k));

  // Buttons
  const auto button = [&](QPointF c, qreal r, const QString& icon, bool pressed) {
    painter.setPen(Qt::NoPen);
    painter.setBrush(pressed ? ACCENT : SURFACE_DEEP);
    painter.drawEllipse(c, r, r);
    painter.setOpacity(pressed ? 1.0 : 0.6);
    DrawIcon(painter, icon, QRectF(c.x() - r * 0.95, c.y() - r * 0.95, r * 1.9, r * 1.9));
    painter.setOpacity(1.0);
  };
  button(QPointF(panel.center().x(), panel.top() + 285 * k), 36 * k,
         QStringLiteral("Start-Pause"), on(PAD_BUTTON_START));
  const QPointF a(panel.right() - 330 * k, panel.top() + 285 * k);
  button(a, 66 * k, QStringLiteral("A"), on(PAD_BUTTON_A));
  button(a + QPointF(-120 * k, 72 * k), 42 * k, QStringLiteral("B"), on(PAD_BUTTON_B));
  button(a + QPointF(122 * k, -22 * k), 46 * k, QStringLiteral("X"), on(PAD_BUTTON_X));
  button(a + QPointF(-24 * k, -122 * k), 46 * k, QStringLiteral("Y"), on(PAD_BUTTON_Y));
  button(QPointF(panel.right() - 200 * k, panel.top() + 140 * k), 34 * k, QStringLiteral("Z"),
         on(PAD_TRIGGER_Z));

  // Footer: hold START to leave
  const qreal cx = width() / 2.0;
  painter.setFont(Font(false, int(20 * k), 400));
  painter.setPen(TEXT_SOFT);
  painter.drawText(QRectF(0, panel.bottom() + 40 * k, width(), 30 * k), Qt::AlignCenter,
                   tr("Maintiens START pour quitter"));
  const qreal hold = m_test_start_since < 0 ?
                         0 :
                         std::min<qreal>(1, (m_clock.elapsed() - m_test_start_since) / 1000.0);
  const QRectF bar(cx - 150 * k, panel.bottom() + 84 * k, 300 * k, 8 * k);
  painter.setPen(Qt::NoPen);
  painter.setBrush(SURFACE);
  painter.drawRoundedRect(bar, 4 * k, 4 * k);
  if (hold > 0)
  {
    painter.setBrush(ACCENT);
    painter.drawRoundedRect(QRectF(bar.left(), bar.top(), bar.width() * hold, bar.height()), 4 * k,
                            4 * k);
  }
}

// ================================================================== updates

void BigPictureWindow::CheckUpdates(bool silent)
{
  if (!silent)
    Toast(tr("Recherche d'une mise à jour…"));
  BigPictureUpdater::Check(this, [this, silent](bool available, const QString& version,
                                                const QString& url, const QString& error) {
    if (!error.isEmpty())
    {
      if (!silent)
        Toast(error);
      return;
    }
    if (!available)
    {
      if (!silent)
        Toast(tr("Ton Dolphin est à jour"));
      return;
    }
    m_update_url = url;
    m_update_version = version;
    if (BigPictureUpdater::BuildId() == QLatin1String("dev"))
    {
      if (!silent)
        Toast(tr("Version locale : mise à jour automatique désactivée"));
      return;
    }
    if (m_mode == Mode::Library || m_mode == Mode::Menu)
    {
      m_audio->Play(Sound::MenuOpen);
      m_overlay_t = 0;
      m_mode = Mode::ConfirmUpdate;
    }
    else
    {
      Notify(tr("Une mise à jour de Dolphin est disponible"));
    }
  });
}

// ================================================================== GameCube intro

void BigPictureWindow::DrawIntroGameCube(QPainter& painter)
{
  // A small cube rolls along a "G" drawn on a 3x3 grid, leaving its trail,
  // then the big cube appears with the title (like the console's boot).
  const qreal k = height() / 1080.0;
  const qreal t = m_intro_t * 4.6;
  painter.fillRect(rect(), Qt::black);

  const qreal cell = 70 * k;
  const QPointF origin(width() / 2.0 - 1.5 * cell, height() / 2.0 - 1.5 * cell - 60 * k);
  // Path through the cells of a 3x3 grid forming a G (col,row)
  static constexpr int path[][2] = {{2, 0}, {1, 0}, {0, 0}, {0, 1}, {0, 2},
                                    {1, 2}, {2, 2}, {2, 1}, {1, 1}};
  constexpr int steps = static_cast<int>(std::size(path));
  const qreal roll_time = 2.2;
  const qreal progress = std::clamp<qreal>(t / roll_time, 0, 1) * (steps - 1);
  const int done = static_cast<int>(progress);

  const QColor indigo(110, 86, 230);
  const QColor indigo_light(170, 150, 255);
  const qreal assemble = std::clamp<qreal>((t - roll_time) / 0.6, 0, 1);

  // Trail: cells already visited light up.
  for (int i = 0; i <= done && i < steps; ++i)
  {
    const QRectF r(origin.x() + path[i][0] * cell, origin.y() + path[i][1] * cell, cell, cell);
    QColor c = indigo;
    c.setAlphaF(static_cast<float>(0.85 * (1 - assemble * 0.4)));
    painter.setPen(Qt::NoPen);
    painter.setBrush(c);
    painter.drawRect(r.adjusted(3 * k, 3 * k, -3 * k, -3 * k));
  }

  if (assemble <= 0)
  {
    // The rolling cube, rotating a quarter turn per cell.
    const int i = std::min(done, steps - 2);
    const qreal f = EaseInOut(progress - i);
    const QPointF a(origin.x() + (path[i][0] + 0.5) * cell, origin.y() + (path[i][1] + 0.5) * cell);
    const QPointF b(origin.x() + (path[i + 1][0] + 0.5) * cell,
                    origin.y() + (path[i + 1][1] + 0.5) * cell);
    const QPointF pos = a + (b - a) * f;
    painter.save();
    painter.translate(pos);
    painter.rotate(90 * f * ((path[i + 1][0] - path[i][0]) + (path[i + 1][1] - path[i][1])));
    painter.setBrush(indigo_light);
    painter.setPen(QPen(Qt::white, 2 * k));
    painter.drawRect(QRectF(-cell * 0.42, -cell * 0.42, cell * 0.84, cell * 0.84));
    painter.restore();
  }
  else
  {
    // The G closes into the big cube outline.
    const QRectF box(origin.x(), origin.y(), 3 * cell, 3 * cell);
    painter.setBrush(Qt::NoBrush);
    QColor edge = indigo_light;
    edge.setAlphaF(static_cast<float>(assemble));
    painter.setPen(QPen(edge, 5 * k));
    painter.drawRect(box.adjusted(-6 * k, -6 * k, 6 * k, 6 * k));
    // Isometric top/side faces
    const qreal d = 40 * k * assemble;
    QPolygonF top, side;
    top << box.topLeft() + QPointF(-6 * k, -6 * k) << box.topLeft() + QPointF(d - 6 * k, -d - 6 * k)
        << box.topRight() + QPointF(d + 6 * k, -d - 6 * k) << box.topRight() + QPointF(6 * k, -6 * k);
    side << box.topRight() + QPointF(6 * k, -6 * k) << box.topRight() + QPointF(d + 6 * k, -d - 6 * k)
         << box.bottomRight() + QPointF(d + 6 * k, -d + 6 * k)
         << box.bottomRight() + QPointF(6 * k, 6 * k);
    painter.drawPolygon(top);
    painter.drawPolygon(side);
  }

  // Title
  const qreal title = std::clamp<qreal>((t - roll_time - 0.3) / 0.8, 0, 1);
  if (title > 0)
  {
    painter.setOpacity(EaseOut(title));
    painter.setFont(LogoFont(int(76 * k)));
    painter.setPen(Qt::white);
    const qreal ty = origin.y() + 3 * cell + 70 * k + (1 - EaseOut(title)) * 20 * k;
    painter.drawText(QRectF(0, ty, width(), 100 * k), Qt::AlignCenter, QStringLiteral("Dolphin"));
    QFont sub = Font(false, int(20 * k), 600);
    sub.setLetterSpacing(QFont::AbsoluteSpacing, 6 * k);
    painter.setFont(sub);
    painter.setPen(indigo_light);
    painter.drawText(QRectF(0, ty + 100 * k, width(), 36 * k), Qt::AlignCenter, tr("MODE MANETTE"));
    painter.setOpacity(1);
  }
}

// ================================================================== USB driver (no Zadig)

void BigPictureWindow::CheckDrivers()
{
  if (!m_active || !isVisible() || m_driver_busy)
    return;
  if (m_mode != Mode::Library && m_mode != Mode::Menu)
    return;
  QStringList names;
  bool new_device = false;
  for (const auto& t : BigPictureDriver::DevicesNeedingDriver())
  {
    const QString id = QString::fromStdWString(t.instance_id);
    names << QString::fromStdString(t.description);
    if (!m_driver_asked.contains(id))
    {
      m_driver_asked << id;
      new_device = true;
    }
  }
  if (!new_device)
    return;
  names.removeDuplicates();
  m_driver_devices = names.join(QStringLiteral(", "));
  m_mode_before_driver = m_mode == Mode::Menu ? Mode::Library : m_mode;
  m_audio->Play(Sound::MenuOpen);
  m_overlay_t = 0;
  m_mode = Mode::ConfirmDriver;
}

void BigPictureWindow::InstallDrivers()
{
  m_driver_busy = true;
  if (m_mode != Mode::ConfirmDriver)
  {
    m_overlay_t = 0;
    m_mode = Mode::ConfirmDriver;
  }
  BigPictureDriver::InstallAsync(this, [this](bool ok) {
    m_driver_busy = false;
    BeginTransition(0);
    m_mode = m_mode_before_driver == Mode::ConfirmDriver ? Mode::Library : m_mode_before_driver;
    if (ok)
    {
      m_audio->Play(Sound::Confirm);
      Toast(tr("Pilote installé : la manette est prête"));
      // Let Windows restart the device, then look again.
      QTimer::singleShot(1500, this, [] { g_controller_interface.RefreshDevices(); });
    }
    else
    {
      m_audio->Play(Sound::Error);
      Toast(tr("Pilote non installé"));
    }
  });
}

// ================================================================== launch, resume, sorting

std::vector<int> BigPictureWindow::HeroButtons(const Entry& entry) const
{
  if (HasResume(entry))
    return {HERO_RESUME, HERO_NEW, HERO_SETTINGS, HERO_FAVORITE};
  return {HERO_PLAY, HERO_SETTINGS, HERO_FAVORITE};
}

void BigPictureWindow::ActivateHero(int button)
{
  const Entry* sel = Selected();
  if (!sel)
    return;
  switch (button)
  {
  case HERO_RESUME:
    Launch(*sel, 0, true);
    break;
  case HERO_PLAY:
  case HERO_NEW:
    StartNewGame(*sel);
    break;
  case HERO_SETTINGS:
    m_audio->Play(Sound::Confirm);
    OpenGameSettings();
    break;
  case HERO_FAVORITE:
    ToggleFavorite();
    break;
  default:
    break;
  }
}

void BigPictureWindow::StartNewGame(const Entry& entry)
{
  // Multi-disc games start on disc 1: the game asks for the next one and Dolphin swaps it.
  Launch(entry, 0, false);
}

void BigPictureWindow::Launch(const Entry& entry, int disc, bool resume)
{
  const std::string id = entry.game->GetGameID();
  if (resume)
  {
    disc = Settings::GetQSettings()
               .value(QStringLiteral("bigpicture/resume_disc/") + QString::fromStdString(id), 0)
               .toInt();
  }
  disc = std::clamp(disc, 0, std::max(0, static_cast<int>(entry.discs.size()) - 1));
  const QString path = entry.discs.isEmpty() ? entry.path : entry.discs[disc];
  const QString state = resume ? ResumeStatePath(id) : QString();

  m_audio->Play(Sound::Launch);
  SyncSaves(false);  // latest saves from the other machine
  {
    const QScreen* scr = screen();
    const int h = scr ? int(scr->geometry().height() * scr->devicePixelRatio()) : 1080;
    ApplyBigPictureDisplayPreset(h);
  }
  Settings::GetQSettings().setValue(LastPlayedKey(entry.path), QDateTime::currentSecsSinceEpoch());
  m_running_entry = entry;
  m_disc = disc;
  m_hero_focus = false;
  setCursor(Qt::BlankCursor);
  m_audio->StopMusic();
  BeginTransition(0);
  m_mode = Mode::Launching;
  m_launch_start = m_time;
  m_fade_in = 1;
  m_cancelling = false;
  m_cancel_t = 0;
  m_launch_emitted = false;
  VideoCommon::LoadingProgress::Clear();
  VideoCommon::LoadingProgress::s_cancel.store(false);
  VideoCommon::LoadingProgress::s_external_ui.store(true);
  // Let the select sound play before the game takes over.
  QTimer::singleShot(350, this, [this, path, state] {
    if (m_cancelling)
    {
      // cancelled before it even started
      m_cancelling = false;
      m_mode = Mode::Library;
      m_fade_in = 0;
      m_audio->StartMusic();
      return;
    }
    m_launch_emitted = true;
    emit LaunchRequested(path, state);
  });
}

void BigPictureWindow::CancelLaunch()
{
  if (m_mode != Mode::Launching || m_cancelling)
    return;
  m_cancelling = true;
  m_cancel_t = 0;
  m_audio->Play(Sound::Back);
  // The shader compilation / texture preloading stop waiting, the game is stopped and the
  // library comes back (when the emulation is fully stopped).
  VideoCommon::LoadingProgress::s_cancel.store(true);
  Config::SetCurrent(Config::MAIN_CONFIRM_ON_STOP, false);
  if (m_launch_emitted)
    emit StopRequested();
  // Never stay on the loading screen.
  QTimer::singleShot(10000, this, [this] {
    if (m_mode == Mode::Launching && m_cancelling)
    {
      auto& system = Core::System::GetInstance();
      if (Core::IsUninitialized(system))
      {
        m_cancelling = false;
        setWindowOpacity(1.0);
        Open();
        m_fade_in = 0;
      }
      else
      {
        emit StopRequested();
      }
    }
  });
}

QString BigPictureWindow::ResumeStatePath(const std::string& game_id) const
{
  return QString::fromStdString(File::GetUserPath(D_STATESAVES_IDX) + game_id) +
         QStringLiteral(".manette-reprise.sav");
}

QString BigPictureWindow::ResumeShotPath(const std::string& game_id) const
{
  return QString::fromStdString(File::GetUserPath(D_STATESAVES_IDX) + game_id) +
         QStringLiteral(".manette-reprise.png");
}

bool BigPictureWindow::HasResume(const Entry& entry) const
{
  if (!entry.game ||
      !Settings::GetQSettings().value(QStringLiteral("bigpicture/resume"), true).toBool())
    return false;
  const QString id = QString::fromStdString(entry.game->GetGameID());
  if (id.isEmpty())
    return false;
  auto it = m_resume_known.find(id);
  if (it == m_resume_known.end())
    it = m_resume_known.insert(id, QFileInfo::exists(ResumeStatePath(id.toStdString())));
  return it.value();
}

const QPixmap& BigPictureWindow::ResumeShot(const Entry& entry)
{
  const QString path = ResumeShotPath(entry.game->GetGameID());
  if (path != m_resume_shot_path)
  {
    m_resume_shot_path = path;
    m_resume_shot = QPixmap(path);
  }
  return m_resume_shot;
}

void BigPictureWindow::SaveResume()
{
  const std::string id = SConfig::GetInstance().GetGameID();
  if (id.empty() || !m_running_entry.game ||
      !Settings::GetQSettings().value(QStringLiteral("bigpicture/resume"), true).toBool())
    return;
  Settings::GetQSettings().setValue(
      QStringLiteral("bigpicture/resume_aspect/") + QString::fromStdString(id), m_game_aspect);
  auto& system = Core::System::GetInstance();
  // The game is paused: the state is taken now and written in the background.
  State::SaveAs(system, ResumeStatePath(id).toStdString());
  // (without a new capture, the previous picture is better than none)
  const QString shot = ResumeShotPath(id);
  if (QFileInfo(PauseShotPath()).size() > 0)
  {
    QFile::remove(shot);
    QFile::copy(PauseShotPath(), shot);
  }
  Settings::GetQSettings().setValue(
      QStringLiteral("bigpicture/resume_disc/") + QString::fromStdString(id), m_disc);
  m_resume_known.clear();
  m_resume_shot_path.clear();
}

void BigPictureWindow::CycleSort()
{
  if (m_tab == Tab::Settings || (m_xmb && m_tab == Tab::Recent))
  {
    m_audio->Play(Sound::Error);
    return;
  }
  auto& settings = Settings::GetQSettings();
  // The home screen has its own order (most recent first by default)
  const bool home = m_tab == Tab::Recent;
  const QString key = home ? QStringLiteral("bigpicture/sort_home") : QStringLiteral("bigpicture/sort");
  const int sort = (settings.value(key, home ? 1 : 0).toInt() + 1) % 3;
  settings.setValue(key, sort);
  m_audio->Play(Sound::Toggle);
  BeginTransition(0);
  ApplyTab();
}

void BigPictureWindow::DrawResumeCard(QPainter& painter, const Entry& sel, const QRectF& r)
{
  const qreal k = height() / 1080.0;
  const qreal e = EaseOut(m_hero_t);
  painter.save();
  painter.setOpacity(e);
  QPainterPath clip;
  clip.addRoundedRect(r, 26 * k, 26 * k);

  // shadow
  painter.setPen(Qt::NoPen);
  for (int i = 1; i <= 4; ++i)
  {
    painter.setBrush(QColor(0, 0, 0, 22));
    painter.drawRoundedRect(r.adjusted(-i * 4 * k, -i * 2 * k + 10 * k, i * 4 * k, i * 6 * k),
                            (26 + i * 4) * k, (26 + i * 4) * k);
  }

  painter.setClipPath(clip);
  const QPixmap& shot = ResumeShot(sel);
  if (!shot.isNull())
  {
    // The card has the game's proportions (4:3 or 16:9)
    painter.drawPixmap(r, shot, QRectF(shot.rect()));
  }
  else
  {
    painter.fillRect(r, SURFACE);
  }
  QLinearGradient shade(r.left(), r.bottom() - 180 * k, r.left(), r.bottom());
  shade.setColorAt(0, QColor(0, 0, 0, 0));
  shade.setColorAt(1, QColor(8, 4, 2, 235));
  painter.fillRect(r, shade);
  painter.setClipping(false);
  painter.setPen(QPen(LINE, 1.5 * k));
  painter.setBrush(Qt::NoBrush);
  painter.drawPath(clip);

  const auto tag = [&](const QString& text, bool left, QColor color) {
    const QFont f = Font(false, int(14 * k), 700);
    QFont spaced = f;
    spaced.setLetterSpacing(QFont::AbsoluteSpacing, 1 * k);
    const qreal tw = QFontMetricsF(spaced).horizontalAdvance(text) + 28 * k;
    const QRectF t(left ? r.left() + 20 * k : r.right() - 20 * k - tw, r.top() + 20 * k, tw,
                   34 * k);
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(10, 5, 2, 190));
    painter.drawRoundedRect(t, 11 * k, 11 * k);
    painter.setFont(spaced);
    painter.setPen(color);
    painter.drawText(t, Qt::AlignCenter, text);
  };
  tag(tr("●  REPRISE AUTOMATIQUE"), true, QColor(255, 246, 236));

  painter.setFont(Font(true, int(28 * k), 700));
  painter.setPen(QColor(255, 246, 236));
  painter.drawText(QRectF(r.left() + 28 * k, r.bottom() - 92 * k, r.width() - 56 * k, 40 * k),
                   Qt::AlignVCenter, tr("Reprends là où tu t'étais arrêté"));
  const QDateTime when = QFileInfo(ResumeStatePath(sel.game->GetGameID())).lastModified();
  const qint64 days = when.date().daysTo(QDate::currentDate());
  const QString day = days == 0 ? tr("Aujourd'hui") :
                      days == 1 ? tr("Hier") :
                                  UiLocale().toString(when.date(), QStringLiteral("d MMMM"));
  painter.setFont(Font(false, int(17 * k), 500));
  painter.setPen(QColor(232, 200, 168));
  painter.drawText(QRectF(r.left() + 28 * k, r.bottom() - 52 * k, r.width() - 56 * k, 28 * k),
                   Qt::AlignVCenter,
                   tr("%1 à %2 · Sauvegarde automatique").arg(day, when.toString(QStringLiteral("HH:mm"))));
  painter.restore();
}

void BigPictureWindow::DrawChooseDisc(QPainter& painter)
{
  const qreal k = height() / 1080.0;
  const qreal e = EaseOut(m_overlay_t);
  QColor shade(0, 0, 0);
  shade.setAlphaF(static_cast<float>(0.6 * e));
  painter.fillRect(rect(), shade);

  painter.setOpacity(e);
  QFont label = Font(false, int(18 * k), 600);
  label.setLetterSpacing(QFont::AbsoluteSpacing, 1.5 * k);
  painter.setFont(label);
  painter.setPen(ACCENT_SOFT);
  painter.drawText(QRectF(0, 280 * k, width(), 30 * k), Qt::AlignCenter, tr("QUEL DISQUE ?"));
  painter.setFont(Font(true, int(46 * k), 700));
  painter.setPen(TEXT);
  painter.drawText(QRectF(0, 316 * k, width(), 70 * k), Qt::AlignCenter, m_choose_entry.title);

  const int n = static_cast<int>(m_choose_entry.discs.size());
  const qreal cw = 300 * k, ch = 340 * k, gap = 40 * k;
  const qreal x0 = (width() - (n * cw + (n - 1) * gap)) / 2;
  for (int i = 0; i < n; ++i)
  {
    const QRectF c(x0 + i * (cw + gap), 430 * k, cw, ch);
    const bool on = i == m_choose_disc;
    painter.setPen(on ? QPen(ACCENT, 4 * k) : QPen(LINE, 2 * k));
    painter.setBrush(on ? RAISED : SURFACE);
    painter.drawRoundedRect(c, 28 * k, 28 * k);
    // a mini disc
    const QPointF dc(c.center().x(), c.top() + 140 * k);
    QRadialGradient g(dc, 95 * k);
    g.setColorAt(0, QColor(250, 250, 255));
    g.setColorAt(0.6, QColor(200, 205, 220));
    g.setColorAt(1, on ? ACCENT_SOFT : QColor(150, 150, 170));
    painter.setPen(Qt::NoPen);
    painter.setBrush(g);
    painter.drawEllipse(dc, 95 * k, 95 * k);
    painter.setBrush(on ? RAISED : SURFACE);
    painter.drawEllipse(dc, 16 * k, 16 * k);
    painter.setFont(Font(true, int(30 * k), 700));
    painter.setPen(on ? TEXT : TEXT_SOFT);
    painter.drawText(QRectF(c.left(), c.bottom() - 90 * k, cw, 50 * k), Qt::AlignCenter,
                     tr("Disque %1").arg(i + 1));
  }
  painter.setOpacity(1);
  DrawHints(painter, {{QStringLiteral("Control_Stick"), tr("Choisir")}},
            {{QStringLiteral("A"), tr("Lancer")}, {QStringLiteral("B"), tr("Retour")}});
}

void BigPictureWindow::DrawControllerChips(QPainter& painter, qreal right, qreal cy)
{
  const qreal k = height() / 1080.0;
  struct Chip
  {
    QString player, name;
    bool wireless = false;
    qreal battery = -1;  // percent, -1 = unknown
    bool missing = false;
  };
  std::vector<Chip> chips;
  for (int port = 0; port < 4; ++port)
  {
    if (port > 0 && Config::Get(Config::GetInfoForSIDevice(port)) == SerialInterface::SIDEVICE_NONE)
      continue;
    auto* pad = PadController(port);
    if (!pad)
      continue;
    Chip c;
    c.player = QStringLiteral("J%1").arg(port + 1);
    const auto& dq = pad->GetDefaultDevice();
    const auto device = g_controller_interface.FindDevice(dq);
    if (!device)
    {
      if (port > 0)
        continue;
      c.missing = true;
      c.name = tr("Manette non configurée");
      chips.push_back(c);
      continue;
    }
    const QString n = QString::fromStdString(dq.name);
    if (n.contains(QStringLiteral("GameCube"), Qt::CaseInsensitive))
      c.name = tr("GameCube");
    else if (n.contains(QStringLiteral("Pro Controller"), Qt::CaseInsensitive))
      c.name = dq.source == "Switch2" ? tr("Pro 2") : tr("Pro");
    else if (n.contains(QStringLiteral("Joy-Con"), Qt::CaseInsensitive))
      c.name = n;
    else if (n.contains(QStringLiteral("Xbox"), Qt::CaseInsensitive) || dq.source == "XInput")
      c.name = tr("Xbox");
    else if (n.contains(QStringLiteral("DualSense"), Qt::CaseInsensitive) ||
             n.contains(QStringLiteral("PS5"), Qt::CaseInsensitive))
      c.name = tr("DualSense");
    else if (n.contains(QStringLiteral("Keyboard"), Qt::CaseInsensitive))
      c.name = tr("Clavier");
    else
      c.name = n.size() > 18 ? n.left(16) + QStringLiteral("…") : n;
    c.wireless = dq.source == "Switch2";
    if (const auto* battery = device->FindInput("Battery"))
    {
      const ControlState level = battery->GetState();
      if (level > 0 && (c.wireless || level < 99.5))
        c.battery = level;
    }
    chips.push_back(c);
  }

  qreal x = right;
  for (auto it = chips.rbegin(); it != chips.rend(); ++it)
  {
    const Chip& c = *it;
    const QFont bold = Font(false, int(18 * k), 700);
    const QFont normal = Font(false, int(18 * k), 500);
    const qreal pw = c.missing ? 0 : QFontMetricsF(bold).horizontalAdvance(c.player) + 10 * k;
    const qreal nw = QFontMetricsF(normal).horizontalAdvance(c.name);
    const qreal extra = (c.wireless ? 20 * k : 0) + (c.battery >= 0 ? 44 * k : 0);
    const qreal w = 22 * k + (c.missing ? 22 * k : 0) + pw + nw + extra + 22 * k;
    const QRectF r(x - w, cy - 24 * k, w, 48 * k);
    painter.setPen(QPen(LINE, 1 * k));
    painter.setBrush(SURFACE);
    painter.drawRoundedRect(r, 24 * k, 24 * k);
    qreal tx = r.left() + 22 * k;
    if (c.missing)
    {
      QColor dot = WARN;
      dot.setAlphaF(static_cast<float>(0.55 + 0.45 * std::sin(m_time * 4)));
      painter.setPen(Qt::NoPen);
      painter.setBrush(dot);
      painter.drawEllipse(QPointF(tx + 4 * k, cy), 6 * k, 6 * k);
      tx += 22 * k;
    }
    else
    {
      painter.setFont(bold);
      painter.setPen(TEXT);
      painter.drawText(QRectF(tx, r.top(), pw, r.height()), Qt::AlignVCenter, c.player);
      tx += pw;
    }
    painter.setFont(normal);
    painter.setPen(TEXT_SOFT);
    painter.drawText(QRectF(tx, r.top(), nw + 2, r.height()), Qt::AlignVCenter, c.name);
    tx += nw + 8 * k;
    if (c.wireless)
    {
      // Bluetooth rune
      QPainterPath bt;
      const qreal bx = tx + 4 * k, top = cy - 9 * k, bot = cy + 9 * k;
      bt.moveTo(bx - 5 * k, cy - 4.5 * k);
      bt.lineTo(bx + 5 * k, cy + 4.5 * k);
      bt.lineTo(bx, bot);
      bt.lineTo(bx, top);
      bt.lineTo(bx + 5 * k, cy - 4.5 * k);
      bt.lineTo(bx - 5 * k, cy + 4.5 * k);
      painter.setPen(QPen(TEXT_SOFT, 1.6 * k));
      painter.setBrush(Qt::NoBrush);
      painter.drawPath(bt);
      tx += 20 * k;
    }
    if (c.battery >= 0)
    {
      const QRectF body(tx + 4 * k, cy - 7.5 * k, 28 * k, 15 * k);
      painter.setPen(QPen(TEXT_SOFT, 1.8 * k));
      painter.setBrush(Qt::NoBrush);
      painter.drawRoundedRect(body, 3.5 * k, 3.5 * k);
      painter.setPen(Qt::NoPen);
      painter.setBrush(TEXT_SOFT);
      painter.drawRect(QRectF(body.right() + 1 * k, cy - 3 * k, 2.5 * k, 6 * k));
      const qreal level = std::clamp<qreal>(c.battery / 100.0, 0.08, 1.0);
      painter.setBrush(c.battery <= 25 ? WARN : OK_GREEN);
      painter.drawRoundedRect(QRectF(body.left() + 2.5 * k, body.top() + 2.5 * k,
                                     (body.width() - 5 * k) * level, body.height() - 5 * k),
                              1.5 * k, 1.5 * k);
    }
    x = r.left() - 12 * k;
  }
}

// ================================================================== memory card writes

void BigPictureWindow::RemoveSave(CardView& card, u8 index)
{
  if (card.folder)
  {
    if (const auto it = card.files.find(index); it != card.files.end())
      File::Delete(it->second);
    return;
  }
  (void)card.card->RemoveFile(index);
  (void)card.card->Save();
}

int BigPictureWindow::ImportSave(CardView& card, u8 src_index, CardView& from)
{
  using Ret = Memcard::GCMemcardImportFileRetVal;
  const auto file = from.card->ExportFile(src_index);
  if (!file || !card.card)
    return static_cast<int>(Ret::NOMEMCARD);
  // Same checks as a real card (space, duplicate) on the in-memory copy
  const Ret ret = card.card->ImportFile(*file);
  if (ret != Ret::SUCCESS)
    return static_cast<int>(ret);
  if (card.folder)
  {
    const std::string path = card.path.toStdString() + DIR_SEP +
                             Memcard::GenerateFilename(file->dir_entry) +
                             Memcard::GetDefaultExtension(Memcard::SavefileFormat::GCI);
    if (!Memcard::WriteSavefile(path, *file, Memcard::SavefileFormat::GCI))
      return static_cast<int>(Ret::NOMEMCARD);
  }
  else
  {
    (void)card.card->Save();
  }
  return static_cast<int>(ret);
}

qreal BigPictureWindow::GameAspect() const
{
  switch (Config::Get(Config::GFX_ASPECT_RATIO))
  {
  case AspectMode::ForceWide:
    return 16.0 / 9.0;
  case AspectMode::ForceStandard:
    return 4.0 / 3.0;
  case AspectMode::Stretch:
    return height() > 0 ? qreal(width()) / height() : 16.0 / 9.0;
  default:
    // Automatic: what the game itself uses
    return (g_widescreen && g_widescreen->IsGameWidescreen()) ? 16.0 / 9.0 : 4.0 / 3.0;
  }
}

qreal BigPictureWindow::ResumeAspect(const Entry& entry) const
{
  const qreal a = Settings::GetQSettings()
                      .value(QStringLiteral("bigpicture/resume_aspect/") +
                                 QString::fromStdString(entry.game->GetGameID()),
                             4.0 / 3.0)
                      .toDouble();
  return std::clamp<qreal>(a, 1.0, 2.5);
}

// ================================================================== Wii

namespace
{
constexpr int WGr_code(WiimoteEmu::WiimoteGroup g)
{
  return 100 + static_cast<int>(g);
}
constexpr int NGr_code(WiimoteEmu::NunchukGroup g)
{
  return 200 + static_cast<int>(g);
}
constexpr int CGr_code(WiimoteEmu::ClassicGroup g)
{
  return 300 + static_cast<int>(g);
}
}  // namespace

bool BigPictureWindow::WiiMenuInstalled() const
{
  return QFileInfo::exists(QString::fromStdString(File::GetUserPath(D_WIIROOT_IDX)) +
                           QStringLiteral("/title/00000001/00000002/content/title.tmd"));
}

void BigPictureWindow::LaunchWiiMenu()
{
  if (!WiiMenuInstalled())
  {
    m_audio->Play(Sound::Error);
    Toast(tr("Menu Wii non installé (interface classique › Outils › Mettre à jour la console)"));
    return;
  }
  m_audio->Play(Sound::Launch);
  m_running_entry = Entry{};
  m_disc = 0;
  setCursor(Qt::BlankCursor);
  m_audio->StopMusic();
  BeginTransition(0);
  m_mode = Mode::Launching;
  m_launch_start = m_time;
  m_fade_in = 1;
  QTimer::singleShot(350, this, [this] { emit LaunchRequested(QStringLiteral("wii-menu:"), {}); });
}

void BigPictureWindow::OpenWiiSaves()
{
  if (!Core::IsUninitialized(Core::System::GetInstance()))
  {
    m_audio->Play(Sound::Error);
    Toast(tr("Quitte le jeu pour gérer les sauvegardes Wii"));
    return;
  }
  m_wii_saves.clear();
  const QString root =
      QString::fromStdString(File::GetUserPath(D_WIIROOT_IDX)) + QStringLiteral("/title/");
  for (const QString& hi : {QStringLiteral("00010000"), QStringLiteral("00010001"),
                            QStringLiteral("00010004"), QStringLiteral("00010005")})
  {
    const QDir dir(root + hi);
    for (const QString& lo : dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot))
    {
      const QString save_dir = dir.filePath(lo) + QStringLiteral("/data");
      if (!QFileInfo::exists(save_dir + QStringLiteral("/banner.bin")))
        continue;
      bool ok1 = false, ok2 = false;
      const u64 tid = (u64(hi.toUInt(&ok1, 16)) << 32) | lo.toUInt(&ok2, 16);
      if (!ok1 || !ok2)
        continue;
      DiscIO::WiiSaveBanner banner(tid);
      if (!banner.IsValid())
        continue;
      WiiSaveEntry e;
      e.title_id = tid;
      e.path = save_dir;
      e.name = QString::fromStdString(banner.GetName()).trimmed();
      e.description = QString::fromStdString(banner.GetDescription()).trimmed();
      u32 w = 0, h = 0;
      const std::vector<u32> pixels = banner.GetBanner(&w, &h);
      if (!pixels.empty())
      {
        const QImage img(reinterpret_cast<const uchar*>(pixels.data()), int(w), int(h),
                         QImage::Format_ARGB32);
        e.banner = QPixmap::fromImage(img.copy());
      }
      QDirIterator it(save_dir, QDir::Files, QDirIterator::Subdirectories);
      while (it.hasNext())
      {
        it.next();
        e.bytes += it.fileInfo().size();
      }
      m_wii_saves.push_back(std::move(e));
    }
  }
  std::sort(m_wii_saves.begin(), m_wii_saves.end(),
            [](const WiiSaveEntry& a, const WiiSaveEntry& b) {
              return a.name.localeAwareCompare(b.name) < 0;
            });
  m_ws_index = 0;
  m_ws_actions = false;
  m_ws_confirm = false;
  BeginTransition(0);
  m_mode = Mode::WiiSaves;
}

void BigPictureWindow::HandleWiiSaves(Action action)
{
  const int count = static_cast<int>(m_wii_saves.size());
  if (m_ws_actions)
  {
    const int items = m_ws_confirm ? 2 : 3;
    switch (action)
    {
    case Action::Up:
    case Action::Down:
      m_ws_action = (m_ws_action + (action == Action::Down ? 1 : items - 1)) % items;
      m_audio->Play(Sound::Move);
      break;
    case Action::Back:
      m_ws_actions = false;
      m_ws_confirm = false;
      m_audio->Play(Sound::Back);
      break;
    case Action::Accept:
    {
      if (count == 0)
        break;
      const WiiSaveEntry& e = m_wii_saves[std::clamp(m_ws_index, 0, count - 1)];
      if (m_ws_confirm)
      {
        if (m_ws_action == 0)
        {
          // Empty the save folder through the Wii's file system (keeps it consistent)
          IOS::HLE::Kernel ios;
          const auto fs = ios.GetFS();
          const std::string path = fmt::format("/title/{:08x}/{:08x}/data",
                                               static_cast<u32>(e.title_id >> 32),
                                               static_cast<u32>(e.title_id));
          if (const auto entries = fs->ReadDirectory(0, 0, path))
          {
            for (const std::string& name : *entries)
              (void)fs->Delete(0, 0, path + "/" + name);
          }
          m_audio->Play(Sound::Erase);
          Toast(tr("Sauvegarde effacée"));
          m_ws_actions = false;
          m_ws_confirm = false;
          const int keep = m_ws_index;
          OpenWiiSaves();
          m_ws_index = std::clamp(keep, 0, std::max(0, int(m_wii_saves.size()) - 1));
        }
        else
        {
          m_audio->Play(Sound::Cancel);
          m_ws_actions = false;
          m_ws_confirm = false;
        }
        break;
      }
      if (m_ws_action == 0)
      {
        const QString out =
            QDir(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation))
                .filePath(QStringLiteral("Sauvegardes Wii"));
        QDir().mkpath(out);
        const auto result = WiiSave::Export(e.title_id, out.toStdString());
        m_audio->Play(result == WiiSave::CopyResult::Success ? Sound::SaveState : Sound::Error);
        Toast(result == WiiSave::CopyResult::Success ?
                  tr("Exportée dans Documents › Sauvegardes Wii") :
                  tr("Export impossible"));
        m_ws_actions = false;
      }
      else if (m_ws_action == 1)
      {
        m_ws_confirm = true;
        m_ws_action = 1;  // "Annuler" selected by default
        m_audio->Play(Sound::MenuOpen);
      }
      else
      {
        m_ws_actions = false;
        m_audio->Play(Sound::Back);
      }
      break;
    }
    default:
      break;
    }
    return;
  }
  switch (action)
  {
  case Action::Up:
  case Action::Down:
  {
    const int next = std::clamp(m_ws_index + (action == Action::Down ? 1 : -1), 0,
                                std::max(0, count - 1));
    if (next != m_ws_index)
    {
      m_ws_index = next;
      m_audio->Play(Sound::Move);
    }
    break;
  }
  case Action::Accept:
    if (count > 0)
    {
      m_ws_actions = true;
      m_ws_action = 0;
      m_audio->Play(Sound::MenuOpen);
    }
    break;
  case Action::Back:
  case Action::Menu:
    m_audio->Play(Sound::Back);
    BeginTransition(0);
    m_mode = Mode::Library;
    break;
  default:
    break;
  }
}

void BigPictureWindow::DrawWiiSavesXmb(QPainter& painter)
{
  const qreal k = height() / 1080.0;
  const qreal W = width(), H = height();
  const int count = static_cast<int>(m_wii_saves.size());
  const int cur = std::clamp(m_ws_index, 0, std::max(0, count - 1));
  m_ws_y += (cur - m_ws_y) * 0.26;
  if (std::abs(cur - m_ws_y) < 0.002)
    m_ws_y = cur;

  const qreal bar_y = 236 * k, cross_x = 430 * k;
  {
    const qreal size = 96 * k;
    QRadialGradient halo(QPointF(cross_x, bar_y), size * 1.25);
    halo.setColorAt(0, WithAlpha(TEXT, 0.16));
    halo.setColorAt(1, WithAlpha(TEXT, 0));
    painter.fillRect(QRectF(cross_x - size * 1.3, bar_y - size * 1.3, size * 2.6, size * 2.6), halo);
    DrawGlyph(painter, G_DISC, QRectF(cross_x - size / 2, bar_y - size / 2, size, size), TEXT, 1.35);
    painter.setFont(Font(false, int(20 * k), 600));
    painter.setPen(TEXT);
    painter.drawText(QRectF(cross_x - 150 * k, bar_y + size / 2 + 6 * k, 300 * k, 30 * k),
                     Qt::AlignCenter, tr("Sauvegardes Wii"));
    painter.setFont(Font(false, int(19 * k), 400));
    painter.setPen(WithAlpha(TEXT, 0.72));
    if (count > 0)
      painter.drawText(QRectF(cross_x + 150 * k, bar_y - 20 * k, 700 * k, 40 * k), Qt::AlignVCenter,
                       count == 1 ? tr("1 sauvegarde") : tr("%1 sauvegardes").arg(count));
  }

  const qreal sel_y = bar_y + 206 * k;
  const qreal above_y = bar_y - 140 * k;
  const auto item_y = [&](qreal d) {
    if (d >= 0)
      return d <= 1 ? sel_y + d * 128 * k : sel_y + 128 * k + (d - 1) * 86 * k;
    const qreal a = -d;
    return a <= 1 ? sel_y + (above_y - sel_y) * a : above_y - (a - 1) * 86 * k;
  };
  const qreal text_x = cross_x + 150 * k;
  const qreal text_w = W - text_x - 140 * k;
  if (count == 0)
  {
    painter.setFont(Font(true, int(30 * k), 700));
    painter.setPen(TEXT);
    painter.drawText(QRectF(cross_x - 48 * k, sel_y - 24 * k, W * 0.7, 48 * k), Qt::AlignVCenter,
                     tr("Aucune sauvegarde Wii pour l'instant"));
  }
  for (int i = std::max(0, cur - 4); i < std::min(count, cur + 10); ++i)
  {
    const WiiSaveEntry& entry = m_wii_saves[i];
    const qreal d = i - m_ws_y;
    const qreal y = item_y(d);
    if (y < -90 * k || y > H - 96 * k)
      continue;
    const qreal f = std::clamp<qreal>(1 - std::abs(d), 0, 1);
    qreal alpha = 0.50 + 0.50 * f;
    if (d < -0.5)
      alpha *= std::max<qreal>(0.2, 1 - (-d - 0.5) * 0.35);
    if (y > H - 220 * k)
      alpha *= std::clamp<qreal>((H - 96 * k - y) / (124 * k), 0, 1);
    painter.setOpacity(alpha);
    const qreal bw = (132 + 84 * f) * k, bh = bw / 3;
    const QRectF br(cross_x - bw / 2, y - bh / 2, bw, bh);
    if (!entry.banner.isNull())
      painter.drawPixmap(br, entry.banner, QRectF(entry.banner.rect()));
    else
      DrawGlyph(painter, G_SAVE, QRectF(cross_x - bh * 0.4, y - bh * 0.4, bh * 0.8, bh * 0.8), TEXT, 1.5);
    if (f > 0.4)
    {
      painter.setBrush(Qt::NoBrush);
      painter.setPen(QPen(WithAlpha(TEXT, 0.9 * f), 2.5 * k));
      painter.drawRoundedRect(br.adjusted(-4 * k, -4 * k, 4 * k, 4 * k), 6 * k, 6 * k);
    }
    const QFont tf = Font(true, int((24 + 12 * f) * k), f > 0.5 ? 700 : 500);
    painter.setFont(tf);
    painter.setPen(TEXT);
    const bool two = f > 0.4;
    painter.drawText(QRectF(text_x, y - (two ? 44 * k * f + 22 * k * (1 - f) : 22 * k), text_w, 44 * k),
                     Qt::AlignVCenter, QFontMetricsF(tf).elidedText(entry.name, Qt::ElideRight, text_w));
    if (two)
    {
      const QFont sf = Font(false, int(19 * k), 400);
      painter.setFont(sf);
      painter.setPen(WithAlpha(TEXT_SOFT, f));
      QString sub = entry.bytes >= 1024 * 1024 ?
                        tr("%1 Mo").arg(entry.bytes / (1024.0 * 1024.0), 0, 'f', 1) :
                        tr("%1 Ko").arg(std::max<qint64>(1, entry.bytes / 1024));
      if (!entry.description.isEmpty())
        sub = entry.description + QStringLiteral("  ·  ") + sub;
      painter.drawText(QRectF(text_x, y + 6 * k, text_w, 30 * k), Qt::AlignVCenter,
                       QFontMetricsF(sf).elidedText(sub, Qt::ElideRight, text_w));
    }
    painter.setOpacity(1.0);
    AddHit(QRectF(cross_x - 120 * k, y - 44 * k, text_w + 270 * k, 88 * k), [this, i] {
      if (m_ws_actions)
        return;
      if (i == m_ws_index)
      {
        HandleAction(Action::Accept);
      }
      else
      {
        m_ws_index = i;
        m_audio->Play(Sound::Move);
      }
    });
  }

  if (m_ws_actions && count > 0)
  {
    m_ws_panel_t = std::min<qreal>(1, m_ws_panel_t + 0.12);
    const std::vector<QString> items =
        m_ws_confirm ? std::vector<QString>{tr("Effacer définitivement"), tr("Annuler")} :
                       std::vector<QString>{tr("Exporter (Documents)"), tr("Effacer"), tr("Annuler")};
    DrawXmbSidePanel(painter, m_wii_saves[cur].name, items, m_ws_action, m_ws_confirm ? 0 : 1,
                     EaseOut(m_ws_panel_t), [this](int i) {
                       m_ws_action = i;
                       HandleAction(Action::Accept);
                     });
    return;
  }
  m_ws_panel_t = 0;
  if (count == 0)
    DrawHints(painter, {}, {{QStringLiteral("B"), tr("Retour")}});
  else
    DrawHints(painter, {{QStringLiteral("Control_Stick"), tr("Choisir")}},
              {{QStringLiteral("A"), tr("Options")}, {QStringLiteral("B"), tr("Retour")}});
}

void BigPictureWindow::DrawWiiSaves(QPainter& painter)
{
  if (m_xmb)
  {
    DrawWiiSavesXmb(painter);
    return;
  }
  const qreal k = height() / 1080.0;
  QFont label = Font(false, int(18 * k), 600);
  label.setLetterSpacing(QFont::AbsoluteSpacing, 1.5 * k);
  painter.setFont(label);
  painter.setPen(ACCENT_SOFT);
  painter.drawText(QRectF(80 * k, 170 * k, 1200 * k, 30 * k), Qt::AlignVCenter,
                   tr("SAUVEGARDES WII · %1").arg(m_wii_saves.size()));
  if (m_wii_saves.empty())
  {
    painter.setFont(Font(true, int(36 * k), 700));
    painter.setPen(TEXT);
    painter.drawText(QRectF(0, 400 * k, width(), 60 * k), Qt::AlignCenter,
                     tr("Aucune sauvegarde Wii pour l'instant"));
    DrawHints(painter, {}, {{QStringLiteral("B"), tr("Retour")}});
    return;
  }
  const qreal row_h = 96 * k, top = 220 * k;
  const int visible = std::max(1, int((height() - top - 140 * k) / row_h));
  const int first = std::clamp(m_ws_index - visible / 2, 0,
                               std::max(0, int(m_wii_saves.size()) - visible));
  for (int i = first; i < std::min<int>(first + visible, int(m_wii_saves.size())); ++i)
  {
    const WiiSaveEntry& e = m_wii_saves[i];
    const QRectF r(80 * k, top + (i - first) * row_h, width() - 160 * k, row_h - 12 * k);
    const bool on = i == m_ws_index;
    painter.setPen(on ? QPen(ACCENT, 3 * k) : QPen(LINE, 1 * k));
    painter.setBrush(on ? RAISED : SURFACE);
    painter.drawRoundedRect(r, 18 * k, 18 * k);
    const QRectF br(r.left() + 14 * k, r.top() + 10 * k, (r.height() - 20 * k) * 3, r.height() - 20 * k);
    if (!e.banner.isNull())
      painter.drawPixmap(br, e.banner, QRectF(e.banner.rect()));
    painter.setFont(Font(false, int(22 * k), 600));
    painter.setPen(TEXT);
    painter.drawText(QRectF(br.right() + 20 * k, r.top() + 12 * k, r.width() - br.width() - 260 * k,
                            34 * k),
                     Qt::AlignVCenter, e.name);
    painter.setFont(Font(false, int(17 * k), 400));
    painter.setPen(TEXT_SOFT);
    painter.drawText(QRectF(br.right() + 20 * k, r.top() + 46 * k, r.width() - br.width() - 260 * k,
                            28 * k),
                     Qt::AlignVCenter, e.description);
    painter.setPen(TEXT_DIM);
    painter.drawText(QRectF(r.right() - 220 * k, r.top(), 200 * k, r.height()),
                     Qt::AlignVCenter | Qt::AlignRight,
                     e.bytes >= 1024 * 1024 ? tr("%1 Mo").arg(e.bytes / (1024.0 * 1024.0), 0, 'f', 1) :
                                              tr("%1 Ko").arg(std::max<qint64>(1, e.bytes / 1024)));
  }

  if (m_ws_actions)
  {
    const QStringList items = m_ws_confirm ?
                                  QStringList{tr("Effacer définitivement"), tr("Annuler")} :
                                  QStringList{tr("Exporter (Documents)"), tr("Effacer"), tr("Annuler")};
    const qreal w = 520 * k, h = 90 * k + items.size() * 70 * k;
    const QRectF panel((width() - w) / 2, (height() - h) / 2, w, h);
    painter.fillRect(rect(), QColor(0, 0, 0, 140));
    painter.setPen(QPen(LINE, 2 * k));
    painter.setBrush(SURFACE);
    painter.drawRoundedRect(panel, 26 * k, 26 * k);
    painter.setFont(Font(false, int(20 * k), 600));
    painter.setPen(ACCENT_SOFT);
    painter.drawText(QRectF(panel.left(), panel.top() + 20 * k, w, 40 * k), Qt::AlignCenter,
                     m_wii_saves[m_ws_index].name);
    for (int i = 0; i < items.size(); ++i)
    {
      const QRectF r(panel.left() + 30 * k, panel.top() + 76 * k + i * 70 * k, w - 60 * k, 58 * k);
      const bool on = i == m_ws_action;
      painter.setPen(Qt::NoPen);
      painter.setBrush(on ? ACCENT : RAISED);
      painter.drawRoundedRect(r, 14 * k, 14 * k);
      painter.setFont(Font(false, int(22 * k), on ? 600 : 500));
      painter.setPen(on ? BG : (m_ws_confirm && i == 0 ? DANGER : TEXT));
      painter.drawText(r, Qt::AlignCenter, items[i]);
    }
  }
  DrawHints(painter, {{QStringLiteral("Control_Stick"), tr("Choisir")}},
            {{QStringLiteral("A"), tr("Options")}, {QStringLiteral("B"), tr("Retour")}});
}

void BigPictureWindow::DrawWiiTest(QPainter& painter)
{
  using WGr = WiimoteEmu::WiimoteGroup;
  using NGr = WiimoteEmu::NunchukGroup;
  using CGr = WiimoteEmu::ClassicGroup;
  const qreal k = height() / 1080.0;
  const int port = m_test_port;
  const int ext = BigPictureWiiExtension(port);

  const auto lock = ControllerEmu::EmulatedController::GetStateLock();
  const auto pressed = [port](int code, int index) {
    auto* g = BigPictureGroup(port, code);
    return index < int(g->controls.size()) &&
           g->controls[index]->control_ref->GetState<ControlState>() > 0.5;
  };
  const auto value = [port](int code, int index) {
    auto* g = BigPictureGroup(port, code);
    return index < int(g->controls.size()) ?
               std::clamp<ControlState>(g->controls[index]->control_ref->GetState<ControlState>(),
                                        0, 1) :
               0.0;
  };
  // Scaled to the stick's gate: full tilt touches the octagon (the Wii sticks stop at ~76 %)
  const auto stick_state = [port](int code) {
    auto* input = static_cast<ControllerEmu::ReshapableInput*>(BigPictureGroup(port, code));
    auto st = input->GetReshapableState(true);
    const ControlState gate = std::max<ControlState>(0.1, input->GetGateRadiusAtAngle(0));
    st.x /= gate;
    st.y /= gate;
    return st;
  };

  QFont label = Font(false, int(18 * k), 600);
  label.setLetterSpacing(QFont::AbsoluteSpacing, 1.5 * k);
  painter.setFont(label);
  painter.setPen(ACCENT_SOFT);
  painter.drawText(QRectF(0, 90 * k, width(), 30 * k), Qt::AlignCenter,
                   tr("TEST DE LA WIIMOTE — JOUEUR %1").arg(port + 1));
  painter.setFont(Font(true, int(40 * k), 700));
  painter.setPen(TEXT);
  painter.drawText(QRectF(0, 125 * k, width(), 60 * k), Qt::AlignCenter,
                   ext == 1 ? tr("Wiimote + Nunchuk") :
                   ext == 2 ? tr("Manette classique") :
                              tr("Wiimote"));

  const auto button = [&](QPointF c, qreal r, const QString& icon, bool on) {
    painter.setPen(Qt::NoPen);
    painter.setBrush(on ? ACCENT : SURFACE_DEEP);
    painter.drawEllipse(c, r, r);
    painter.setOpacity(on ? 1.0 : 0.65);
    DrawIcon(painter, icon, QRectF(c.x() - r * 0.98, c.y() - r * 0.98, r * 1.96, r * 1.96));
    painter.setOpacity(1.0);
  };
  const auto stick = [&](QPointF c, qreal r, const QString& icon, qreal x, qreal y) {
    QPolygonF oct;
    for (int i = 0; i < 8; ++i)
    {
      const qreal a = i * std::numbers::pi / 4;
      oct << QPointF(c.x() + std::cos(a) * r, c.y() - std::sin(a) * r);
    }
    painter.setPen(QPen(LINE, 2 * k));
    painter.setBrush(SURFACE_DEEP);
    painter.drawPolygon(oct);
    const QPointF p(c.x() + std::clamp<qreal>(x, -1.1, 1.1) * r,
                    c.y() - std::clamp<qreal>(y, -1.1, 1.1) * r);
    painter.setPen(QPen(TEXT, 3 * k));
    painter.drawLine(c, p);
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(0, 0, 0, 90));
    painter.drawEllipse(p + QPointF(0, 4 * k), 26 * k, 26 * k);
    DrawIcon(painter, icon, QRectF(p.x() - 28 * k, p.y() - 28 * k, 56 * k, 56 * k));
  };
  const auto dpad_icon = [&](QPointF c, qreal size, int code) {
    const bool any = pressed(code, 0) || pressed(code, 1) || pressed(code, 2) || pressed(code, 3);
    painter.setPen(Qt::NoPen);
    painter.setBrush(any ? ACCENT : SURFACE_DEEP);
    painter.drawEllipse(c, size * 0.62, size * 0.62);
    DrawIcon(painter, QStringLiteral("Wii-D-Pad"),
             QRectF(c.x() - size / 2, c.y() - size / 2, size, size));
    // Up, Down, Left, Right are screen directions: on a sideways remote they land on the arm
    // that really points that way.
    const QTransform inv = painter.worldTransform().inverted();
    const QPointF origin = inv.map(QPointF(0, 0));
    const QPointF dirs[] = {{0, -1}, {0, 1}, {-1, 0}, {1, 0}};
    for (int d = 0; d < 4; ++d)
    {
      if (!pressed(code, d))
        continue;
      const QPointF v = inv.map(dirs[d]) - origin;
      DrawDpadDot(painter, c + v * (size * 0.34), size * 0.11);
    }
  };

  const QRectF panel(width() / 2.0 - 780 * k, 220 * k, 1560 * k, 660 * k);
  painter.setPen(QPen(LINE, 2 * k));
  painter.setBrush(SURFACE);
  painter.drawRoundedRect(panel, 56 * k, 56 * k);

  if (ext == 2)
  {
    // Classic Controller
    const int b = CGr_code(CGr::Buttons), t = CGr_code(CGr::Triggers);
    const auto bar = [&](QRectF r, const QString& icon, qreal v, bool click) {
      painter.setPen(Qt::NoPen);
      painter.setBrush(SURFACE_DEEP);
      painter.drawRoundedRect(r, r.height() / 2, r.height() / 2);
      painter.setBrush(click ? ACCENT_SOFT : ACCENT);
      painter.drawRoundedRect(QRectF(r.left(), r.top(), r.width() * v, r.height()), r.height() / 2,
                              r.height() / 2);
      DrawIcon(painter, icon, QRectF(r.left() - 90 * k, r.center().y() - 22 * k, 80 * k, 44 * k));
    };
    bar(QRectF(panel.left() + 170 * k, panel.top() + 50 * k, 380 * k, 30 * k),
        QStringLiteral("WCC-L"), value(t, 2), pressed(t, 0));
    bar(QRectF(panel.right() - 550 * k, panel.top() + 50 * k, 380 * k, 30 * k),
        QStringLiteral("WCC-R"), value(t, 3), pressed(t, 1));
    button(QPointF(panel.left() + 300 * k, panel.top() + 140 * k), 34 * k, QStringLiteral("WCC-ZL"),
           pressed(b, 4));
    button(QPointF(panel.right() - 300 * k, panel.top() + 140 * k), 34 * k,
           QStringLiteral("WCC-ZR"), pressed(b, 5));
    dpad_icon(QPointF(panel.left() + 260 * k, panel.top() + 300 * k), 120 * k, CGr_code(CGr::DPad));
    const QPointF face(panel.right() - 260 * k, panel.top() + 300 * k);
    button(face + QPointF(72 * k, 0), 40 * k, QStringLiteral("WCC-A"), pressed(b, 0));
    button(face + QPointF(0, 72 * k), 40 * k, QStringLiteral("WCC-B"), pressed(b, 1));
    button(face + QPointF(0, -72 * k), 40 * k, QStringLiteral("WCC-X"), pressed(b, 2));
    button(face + QPointF(-72 * k, 0), 40 * k, QStringLiteral("WCC-Y"), pressed(b, 3));
    const QPointF mid(panel.center().x(), panel.top() + 300 * k);
    button(mid + QPointF(-90 * k, 0), 30 * k, QStringLiteral("Wii-Minus"), pressed(b, 6));
    button(mid, 30 * k, QStringLiteral("Wii-Home"), pressed(b, 8));
    button(mid + QPointF(90 * k, 0), 30 * k, QStringLiteral("Wii-Plus"), pressed(b, 7));
    const auto ls = stick_state(CGr_code(CGr::LeftStick));
    const auto rs = stick_state(CGr_code(CGr::RightStick));
    stick(QPointF(panel.center().x() - 240 * k, panel.top() + 500 * k), 100 * k,
          QStringLiteral("Wii-Control_Stick"), ls.x, ls.y);
    stick(QPointF(panel.center().x() + 240 * k, panel.top() + 500 * k), 100 * k,
          QStringLiteral("Wii-Control_Stick"), rs.x, rs.y);
  }
  else
  {
    // Wii Remote: standing on the right, or lying sideways in the middle (D-pad on the left)
    const int b = WGr_code(WGr::Buttons);
    const bool sideways = BigPictureWiiSideways(port);
    painter.save();
    if (sideways)
    {
      painter.translate(panel.center().x(), panel.top() + 250 * k);
      painter.rotate(-90);
      painter.translate(-(panel.right() - 190 * k), -(panel.top() + 330 * k));
    }
    // The Wii Remote in the right hand, the Nunchuk in the left one
    const QRectF remote(panel.right() - 290 * k, panel.top() + 40 * k, 200 * k, 580 * k);
    painter.setPen(QPen(LINE, 2 * k));
    painter.setBrush(SURFACE_DEEP);
    painter.drawRoundedRect(remote, 90 * k, 90 * k);
    const qreal cx = remote.center().x();
    dpad_icon(QPointF(cx, remote.top() + 90 * k), 100 * k, WGr_code(WGr::DPad));
    button(QPointF(cx, remote.top() + 200 * k), 44 * k, QStringLiteral("Wii-A"), pressed(b, 0));
    button(QPointF(cx - 60 * k, remote.top() + 300 * k), 24 * k, QStringLiteral("Wii-Minus"),
           pressed(b, 4));
    button(QPointF(cx, remote.top() + 300 * k), 24 * k, QStringLiteral("Wii-Home"), pressed(b, 6));
    button(QPointF(cx + 60 * k, remote.top() + 300 * k), 24 * k, QStringLiteral("Wii-Plus"),
           pressed(b, 5));
    button(QPointF(cx, remote.top() + 420 * k), 32 * k, QStringLiteral("Wii-1"), pressed(b, 2));
    button(QPointF(cx, remote.top() + 500 * k), 32 * k, QStringLiteral("Wii-2"), pressed(b, 3));
    // B is underneath: shown beside the remote
    button(QPointF(remote.left() - 60 * k, remote.top() + 200 * k), 34 * k, QStringLiteral("Wii-B"),
           pressed(b, 1));
    painter.restore();

    if (sideways)
    {
      // Tilt (steering), the way sideways games use it
      const int tl = WGr_code(WGr::Tilt);
      const qreal tilt = value(tl, 3) - value(tl, 2);
      const QRectF bar(panel.center().x() - 300 * k, panel.top() + 470 * k, 600 * k, 22 * k);
      painter.setPen(Qt::NoPen);
      painter.setBrush(SURFACE_DEEP);
      painter.drawRoundedRect(bar, 11 * k, 11 * k);
      painter.setBrush(ACCENT);
      const qreal half = bar.width() / 2;
      painter.drawRoundedRect(QRectF(bar.center().x() + std::min<qreal>(0, tilt) * half, bar.top(),
                                     std::abs(tilt) * half, bar.height()),
                              11 * k, 11 * k);
      painter.setBrush(TEXT);
      painter.drawEllipse(QPointF(bar.center().x() + tilt * half, bar.center().y()), 16 * k, 16 * k);
      const bool shake_s = pressed(WGr_code(WGr::Shake), 0) || pressed(WGr_code(WGr::Shake), 1) ||
                           pressed(WGr_code(WGr::Shake), 2);
      painter.setFont(Font(false, int(20 * k), 600));
      painter.setPen(shake_s ? ACCENT_SOFT : TEXT_DIM);
      painter.drawText(QRectF(bar.left(), bar.bottom() + 18 * k, bar.width(), 30 * k),
                       Qt::AlignCenter,
                       shake_s ? tr("Secoué !") : tr("Inclinaison  ·  Secouer : —"));
    }
    else
    {
    // Pointer
    const int pt = WGr_code(WGr::Point);
    // The reshaped state, like the game gets it: a round stick reaches the corners
    const auto cur = static_cast<ControllerEmu::ReshapableInput*>(BigPictureGroup(port, pt))
                         ->GetReshapableState(true);
    const qreal px = std::clamp<qreal>(cur.x, -1, 1), py = std::clamp<qreal>(cur.y, -1, 1);
    const QRectF screen_r(panel.center().x() - 300 * k, panel.top() + 80 * k, 600 * k, 340 * k);
    painter.setPen(QPen(LINE, 2 * k));
    painter.setBrush(SURFACE_DEEP);
    painter.drawRoundedRect(screen_r, 18 * k, 18 * k);
    const QPointF dot(screen_r.center().x() + px * (screen_r.width() / 2 - 6 * k),
                      screen_r.center().y() - py * (screen_r.height() / 2 - 6 * k));
    painter.setPen(QPen(TEXT, 3 * k));
    painter.setBrush(Qt::NoBrush);
    painter.drawEllipse(dot, 18 * k, 18 * k);
    painter.drawLine(dot - QPointF(28 * k, 0), dot + QPointF(28 * k, 0));
    painter.drawLine(dot - QPointF(0, 28 * k), dot + QPointF(0, 28 * k));
    painter.setFont(Font(false, int(17 * k), 500));
    painter.setPen(TEXT_DIM);
    painter.drawText(QRectF(screen_r.left(), screen_r.bottom() + 10 * k, screen_r.width(), 26 * k),
                     Qt::AlignCenter, tr("Pointeur"));
    const bool shake = pressed(WGr_code(WGr::Shake), 0) || pressed(WGr_code(WGr::Shake), 1) ||
                       pressed(WGr_code(WGr::Shake), 2);
    painter.setFont(Font(false, int(20 * k), 600));
    painter.setPen(shake ? ACCENT_SOFT : TEXT_DIM);
    painter.drawText(QRectF(screen_r.left(), screen_r.bottom() + 60 * k, screen_r.width(), 30 * k),
                     Qt::AlignCenter, shake ? tr("Secoué !") : tr("Secouer : —"));
    }

    if (ext == 1)
    {
      const int nb = NGr_code(NGr::Buttons);
      const QPointF nc(panel.left() + 260 * k, panel.top() + 330 * k);
      const auto ns = stick_state(NGr_code(NGr::Stick));
      stick(nc, 120 * k, QStringLiteral("Wii-Control_Stick"), ns.x, ns.y);
      button(nc + QPointF(-60 * k, -200 * k), 34 * k, QStringLiteral("Wii-C"), pressed(nb, 0));
      button(nc + QPointF(60 * k, -200 * k), 34 * k, QStringLiteral("Wii-Z"), pressed(nb, 1));
    }
  }

  painter.setFont(Font(false, int(20 * k), 400));
  painter.setPen(TEXT_SOFT);
  painter.drawText(QRectF(0, panel.bottom() + 40 * k, width(), 30 * k), Qt::AlignCenter,
                   ext == 2 ? tr("Maintiens START pour quitter") :
                              tr("START : tourner la Wiimote  ·  Maintiens START pour quitter"));
}

void BigPictureWindow::DrawDpadDot(QPainter& painter, QPointF p, qreal r)
{
  // Bright yellow with a soft glow: readable on the white cross and on the accent colour
  QRadialGradient glow(p, r * 2.4);
  glow.setColorAt(0, QColor(255, 214, 40, 200));
  glow.setColorAt(1, QColor(255, 214, 40, 0));
  painter.setPen(Qt::NoPen);
  painter.setBrush(glow);
  painter.drawEllipse(p, r * 2.4, r * 2.4);
  painter.setPen(Qt::NoPen);
  painter.setBrush(QColor(255, 214, 40));
  painter.drawEllipse(p, r, r);
  painter.setBrush(QColor(255, 250, 220));
  painter.drawEllipse(p, r * 0.45, r * 0.45);
}

void BigPictureWindow::SyncSaves(bool announce)
{
  if (BigPictureSync::Folder().isEmpty())
  {
    if (announce)
      Toast(tr("Choisis d'abord un dossier partagé dans Réglages › Mode manette"));
    return;
  }
  if (!Core::IsUninitialized(Core::System::GetInstance()))
    return;
  const int n = BigPictureSync::SyncNow();
  if (n < 0)
    Toast(tr("Dossier de synchronisation introuvable"));
  else if (n > 0)
    Toast(tr("%1 sauvegarde(s) synchronisée(s)").arg(n));
  else if (announce)
    Toast(tr("Sauvegardes déjà à jour"));
}

// ================================================================== sleep

void BigPictureWindow::OnSystemSuspend()
{
  if (!m_active || m_slept_in_game ||
      !Settings::GetQSettings().value(QStringLiteral("bigpicture/sleep_save"), true).toBool())
    return;
  auto& system = Core::System::GetInstance();
  if (Core::IsUninitialized(system))
    return;
  m_slept_in_game = true;
  // Pause right away (no sound during sleep), and keep a resume point in case of power loss.
  Core::SetState(system, Core::State::Paused);
  if (m_running_entry.game)
    SaveResume();
}

void BigPictureWindow::OnSystemResume()
{
  if (!m_slept_in_game)
    return;
  m_slept_in_game = false;
  if (m_mode == Mode::InGame)
    QTimer::singleShot(800, this, [this] {
      if (m_mode == Mode::InGame)
        OpenPause();
    });
}

void BigPictureWindow::TakeSleepInhibitor()
{
#ifdef HAVE_BIGPICTURE_DBUS
  if (m_sleep_fd >= 0)
    return;
  // A "delay" lock gives Dolphin a moment to pause and save before the system sleeps.
  QDBusInterface login(QStringLiteral("org.freedesktop.login1"),
                       QStringLiteral("/org/freedesktop/login1"),
                       QStringLiteral("org.freedesktop.login1.Manager"),
                       QDBusConnection::systemBus());
  const QDBusReply<QDBusUnixFileDescriptor> reply =
      login.call(QStringLiteral("Inhibit"), QStringLiteral("sleep"), QStringLiteral("Dolphin"),
                 QStringLiteral("Sauvegarde du jeu avant la veille"), QStringLiteral("delay"));
  if (reply.isValid() && reply.value().isValid())
    m_sleep_fd = ::dup(reply.value().fileDescriptor());
#endif
}

void BigPictureWindow::OnPrepareForSleep(bool start)
{
  if (start)
  {
    OnSystemSuspend();
#ifdef HAVE_BIGPICTURE_DBUS
    if (m_sleep_fd >= 0)
    {
      ::close(m_sleep_fd);  // done: the system can sleep now
      m_sleep_fd = -1;
    }
#endif
  }
  else
  {
    TakeSleepInhibitor();
    OnSystemResume();
  }
}

// ================================================================== mouse

void BigPictureWindow::AddHit(const QRectF& rect, std::function<void()> click)
{
  m_hits.push_back({rect.translated(m_hit_dx, 0), [click = std::move(click)](QPointF) { click(); }});
}

void BigPictureWindow::AddHitAt(const QRectF& rect, std::function<void(QPointF)> click)
{
  if (m_hit_dx != 0)
  {
    m_hits.push_back({rect.translated(m_hit_dx, 0),
                      [click = std::move(click), dx = m_hit_dx](QPointF pos) {
                        click(pos - QPointF(dx, 0));
                      }});
    return;
  }
  m_hits.push_back({rect, std::move(click)});
}

void BigPictureWindow::ClickEntry(int index)
{
  if (m_mode != Mode::Library || index < 0 || index >= static_cast<int>(m_entries.size()))
    return;
  m_hero_focus = false;
  if (index == m_selected)
    HandleAction(Action::Accept);
  else
    SetSelected(index);
}

void BigPictureWindow::mouseMoveEvent(QMouseEvent* event)
{
  QWidget::mouseMoveEvent(event);
  if (m_mode == Mode::InGame || m_mode == Mode::Launching)
    return;  // never over a game
  if (cursor().shape() != Qt::ArrowCursor)
    setCursor(Qt::ArrowCursor);
  m_cursor_timer->start();
}

void BigPictureWindow::mousePressEvent(QMouseEvent* event)
{
  if (m_mode == Mode::InGame || m_mode == Mode::Launching || m_mode == Mode::Intro)
    return;
  setCursor(Qt::ArrowCursor);
  m_cursor_timer->start();
  if (event->button() == Qt::RightButton || event->button() == Qt::BackButton)
  {
    // Like Esc (and B): back, cancel, leave a tester
    QKeyEvent esc(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
    keyPressEvent(&esc);
    return;
  }
  if (event->button() == Qt::MiddleButton)
  {
    HandleAction(Action::Menu);
    return;
  }
  if (event->button() != Qt::LeftButton)
    return;
  const QPointF pos = event->position();
  for (auto it = m_hits.rbegin(); it != m_hits.rend(); ++it)
  {
    if (it->rect.contains(pos))
    {
      const auto click = it->click;  // the list may be rebuilt by the click
      click(pos);
      update();
      return;
    }
  }
}

void BigPictureWindow::wheelEvent(QWheelEvent* event)
{
  if (m_mode == Mode::InGame || m_mode == Mode::Launching)
    return;
  const QPoint d = event->angleDelta();
  const int delta = std::abs(d.y()) >= std::abs(d.x()) ? d.y() : -d.x();
  m_wheel_accum += delta;
  // The covers shelf scrolls sideways; everything else up and down
  const bool sideways =
      !m_xmb && m_mode == Mode::Library && m_section == Section::Home && !m_hero_focus;
  while (std::abs(m_wheel_accum) >= 120)
  {
    const bool back = m_wheel_accum > 0;
    m_wheel_accum += back ? -120 : 120;
    HandleAction(sideways ? (back ? Action::Left : Action::Right) :
                            (back ? Action::Up : Action::Down));
  }
  event->accept();
}

// ================================================================== fast scrolling

QChar BigPictureWindow::InitialOf(const Entry& e) const
{
  for (const QChar ch : e.title)
  {
    if (ch.isLetter())
      return ch.toUpper().decompositionTag() == QChar::NoDecomposition ?
                 ch.toUpper() :
                 ch.toUpper().decomposition().at(0);
    if (ch.isDigit())
      return QLatin1Char('#');
  }
  return QLatin1Char('#');
}

void BigPictureWindow::JumpLetter(int dir)
{
  const int count = static_cast<int>(m_entries.size());
  const int sort = Settings::GetQSettings().value(QStringLiteral("bigpicture/sort"), 0).toInt();
  int target = m_selected;
  if (sort == 0)
  {
    // Sorted by name: the first game of the next (or previous) letter
    const QChar cur = InitialOf(m_entries[m_selected]);
    if (dir > 0)
    {
      target = m_selected;
      while (target < count - 1 && InitialOf(m_entries[target]) == cur)
        ++target;
    }
    else
    {
      // Start of this letter; if already there, start of the previous one
      int start = m_selected;
      while (start > 0 && InitialOf(m_entries[start - 1]) == cur)
        --start;
      if (start == m_selected && start > 0)
      {
        const QChar prev = InitialOf(m_entries[start - 1]);
        start -= 1;
        while (start > 0 && InitialOf(m_entries[start - 1]) == prev)
          --start;
      }
      target = start;
    }
  }
  else
  {
    target = std::clamp(m_selected + dir * 10, 0, count - 1);
  }
  if (target == m_selected)
    return;
  m_hero_focus = false;
  SetSelected(target);
  m_jump_letter = sort == 0 ? QString(InitialOf(m_entries[target])) :
                              QStringLiteral("%1").arg(target + 1);
  m_jump_shown = m_clock.elapsed();
}

void BigPictureWindow::DrawJumpLetter(QPainter& painter)
{
  if (m_jump_letter.isEmpty())
    return;
  const qint64 age = m_clock.elapsed() - m_jump_shown;
  if (age > 900)
    return;
  const qreal k = height() / 1080.0;
  const qreal a = age < 600 ? 1.0 : 1.0 - (age - 600) / 300.0;
  painter.save();
  painter.setOpacity(a);
  const QRectF r(width() / 2.0 - 90 * k, height() / 2.0 - 90 * k, 180 * k, 180 * k);
  painter.setPen(Qt::NoPen);
  painter.setBrush(QColor(10, 8, 20, 210));
  painter.drawRoundedRect(r, 36 * k, 36 * k);
  painter.setFont(Font(true, int(96 * k), 700));
  painter.setPen(TEXT);
  painter.drawText(r, Qt::AlignCenter, m_jump_letter);
  painter.restore();
  update();
}

// ================================================================== controller diagnostic

void BigPictureWindow::DrawDeviceDiag(QPainter& painter)
{
  const qreal k = height() / 1080.0;
  std::vector<std::string> devices;
  for (const std::string& d : g_controller_interface.GetAllDeviceStrings())
  {
    if (!IsIgnoredDevice(d))
      devices.push_back(d);
  }
  QFont label = Font(false, int(18 * k), 600);
  label.setLetterSpacing(QFont::AbsoluteSpacing, 1.5 * k);
  painter.setFont(label);
  painter.setPen(ACCENT_SOFT);
  painter.drawText(QRectF(0, 70 * k, width(), 30 * k), Qt::AlignCenter,
                   tr("DIAGNOSTIC DES MANETTES"));
  if (devices.empty())
  {
    painter.setFont(Font(true, int(36 * k), 700));
    painter.setPen(TEXT);
    painter.drawText(QRectF(0, 400 * k, width(), 60 * k), Qt::AlignCenter, tr("Aucune manette"));
    return;
  }
  const int n = static_cast<int>(devices.size());
  m_diag_index = ((m_diag_index % n) + n) % n;
  const std::string& dev = devices[m_diag_index];

  // Device name with arrows (keyboard ← →, or a click)
  painter.setFont(Font(true, int(36 * k), 700));
  painter.setPen(TEXT);
  const QRectF title(200 * k, 105 * k, width() - 400 * k, 56 * k);
  painter.drawText(title, Qt::AlignCenter, DeviceDisplayName(dev));
  painter.setFont(Font(false, int(18 * k), 400));
  painter.setPen(TEXT_SOFT);
  painter.drawText(QRectF(0, 162 * k, width(), 28 * k), Qt::AlignCenter,
                   tr("%1 / %2   ·   %3").arg(m_diag_index + 1).arg(n).arg(QString::fromStdString(dev)));
  for (int side = 0; side < 2; ++side)
  {
    const QRectF r(side == 0 ? 120 * k : width() - 200 * k, 100 * k, 80 * k, 80 * k);
    painter.setPen(Qt::NoPen);
    painter.setBrush(RAISED);
    painter.drawEllipse(r);
    painter.setPen(QPen(TEXT, 5 * k, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    const qreal cx = r.center().x(), cy = r.center().y(), d = side == 0 ? -1 : 1;
    painter.drawLine(QPointF(cx - d * 8 * k, cy - 14 * k), QPointF(cx + d * 8 * k, cy));
    painter.drawLine(QPointF(cx + d * 8 * k, cy), QPointF(cx - d * 8 * k, cy + 14 * k));
    AddHit(r, [this, side] {
      m_diag_index += side == 0 ? -1 : 1;
      m_audio->Play(Sound::Move);
    });
  }

  ciface::Core::DeviceQualifier dq;
  dq.FromString(dev);
  const auto device = g_controller_interface.FindDevice(dq);
  if (!device)
    return;
  // Every input with its live value; lit above 50 %
  const int cols = 6;
  const qreal gx = 80 * k, gy = 210 * k, gw = width() - 160 * k;
  const qreal cw = (gw - (cols - 1) * 12 * k) / cols, ch = 54 * k;
  const int max_rows = int((height() - gy - 120 * k) / (ch + 10 * k));
  int i = 0;
  for (const auto* input : device->Inputs())
  {
    if (i >= cols * max_rows)
      break;
    const ControlState v = std::clamp<ControlState>(input->GetState(), 0, 1);
    const QRectF r(gx + (i % cols) * (cw + 12 * k), gy + (i / cols) * (ch + 10 * k), cw, ch);
    const bool on = v > 0.5;
    painter.setPen(Qt::NoPen);
    painter.setBrush(on ? ACCENT : SURFACE);
    painter.drawRoundedRect(r, 12 * k, 12 * k);
    if (!on && v > 0.02)
    {
      painter.setBrush(RAISED);
      painter.drawRoundedRect(QRectF(r.left(), r.top(), r.width() * v, r.height()), 12 * k, 12 * k);
    }
    painter.setFont(Font(false, int(17 * k), on ? 700 : 500));
    painter.setPen(on ? BG : TEXT);
    painter.drawText(r.adjusted(14 * k, 0, -60 * k, 0), Qt::AlignVCenter,
                     QFontMetricsF(painter.font())
                         .elidedText(QString::fromStdString(input->GetName()), Qt::ElideRight,
                                     r.width() - 74 * k));
    painter.setPen(on ? BG : TEXT_DIM);
    painter.drawText(r.adjusted(0, 0, -14 * k, 0), Qt::AlignVCenter | Qt::AlignRight,
                     QString::number(int(v * 100)));
    ++i;
  }
  painter.setFont(Font(false, int(20 * k), 400));
  painter.setPen(TEXT_SOFT);
  painter.drawText(QRectF(0, height() - 70 * k, width(), 30 * k), Qt::AlignCenter,
                   tr("Sans toucher la manette, rien ne devrait s'allumer   ·   ← → : autre manette   ·   "
                      "Maintiens START ou Échap pour quitter"));
}

// ================================================================== screenshot gallery

void BigPictureWindow::OpenGallery()
{
  m_shots.clear();
  m_shot_thumbs.clear();
  m_shot_full_path.clear();
  m_shot_full = {};
  std::vector<std::pair<qint64, QString>> found;
  QDirIterator it(QString::fromStdString(File::GetUserPath(D_SCREENSHOTS_IDX)),
                  {QStringLiteral("*.png"), QStringLiteral("*.jpg")}, QDir::Files,
                  QDirIterator::Subdirectories);
  while (it.hasNext())
  {
    it.next();
    const QFileInfo info = it.fileInfo();
    if (info.fileName().startsWith(QStringLiteral("bigpicture_")))
      continue;  // the pause menu's background
    found.emplace_back(info.lastModified().toSecsSinceEpoch(), info.filePath());
  }
  std::sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
  for (auto& [when, path] : found)
    m_shots.push_back(std::move(path));
  m_shot_index = 0;
  m_shot_view = false;
  m_shot_delete_armed = false;
  BeginTransition(0);
  m_mode = Mode::Gallery;
}

QString BigPictureWindow::ShotGameTitle(const QString& path) const
{
  // Screenshots are stored in a folder named after the game ID
  const std::string id = QFileInfo(path).dir().dirName().toStdString();
  for (const Entry& e : m_all)
  {
    if (e.game && e.game->GetGameID() == id)
      return e.title;
  }
  return QString::fromStdString(id);
}

void BigPictureWindow::HandleGallery(Action action)
{
  const int count = static_cast<int>(m_shots.size());
  constexpr int COLS = 4;
  const auto move = [&](int delta) {
    if (count == 0)
      return;
    const int next = std::clamp(m_shot_index + delta, 0, count - 1);
    if (next != m_shot_index)
    {
      m_shot_index = next;
      m_shot_delete_armed = false;
      m_audio->Play(Sound::Move);
    }
  };
  switch (action)
  {
  case Action::Left:
    move(-1);
    break;
  case Action::Right:
    move(1);
    break;
  case Action::Up:
    move(m_shot_view ? -1 : -COLS);
    break;
  case Action::Down:
    move(m_shot_view ? 1 : COLS);
    break;
  case Action::Accept:
    if (count > 0 && !m_shot_view)
    {
      m_shot_view = true;
      m_audio->Play(Sound::Confirm);
    }
    break;
  case Action::Options:
  {
    if (count == 0)
      break;
    if (!m_shot_delete_armed)
    {
      m_shot_delete_armed = true;
      m_audio->Play(Sound::MenuOpen);
      Toast(tr("Appuie encore sur X pour supprimer cette capture"));
      break;
    }
    const QString path = m_shots[m_shot_index];
    if (QFile::remove(path))
    {
      m_audio->Play(Sound::Erase);
      Toast(tr("Capture supprimée"));
      m_shots.erase(m_shots.begin() + m_shot_index);
      m_shot_thumbs.erase(path);
      m_shot_index = std::clamp(m_shot_index, 0, std::max(0, int(m_shots.size()) - 1));
      if (m_shots.empty())
        m_shot_view = false;
    }
    else
    {
      m_audio->Play(Sound::Error);
      Toast(tr("Suppression impossible"));
    }
    m_shot_delete_armed = false;
    break;
  }
  case Action::Favorite:
    if (count > 0)
    {
      QDesktopServices::openUrl(
          QUrl::fromLocalFile(QFileInfo(m_shots[m_shot_index]).absolutePath()));
    }
    break;
  case Action::Back:
  case Action::Menu:
    m_audio->Play(Sound::Back);
    m_shot_delete_armed = false;
    if (m_shot_view)
    {
      m_shot_view = false;
      break;
    }
    FocusRail();
    break;
  default:
    break;
  }
}

void BigPictureWindow::DrawGallery(QPainter& painter)
{
  const qreal k = height() / 1080.0;
  const int count = static_cast<int>(m_shots.size());
  if (m_shot_view && count > 0)
  {
    const QString& path = m_shots[m_shot_index];
    if (path != m_shot_full_path)
    {
      m_shot_full_path = path;
      m_shot_full = QPixmap(path);
    }
    if (!m_shot_full.isNull())
    {
      const QSize sz = m_shot_full.size().scaled(size(), Qt::KeepAspectRatio);
      const QRectF r((width() - sz.width()) / 2.0, (height() - sz.height()) / 2.0, sz.width(),
                     sz.height());
      painter.setRenderHint(QPainter::SmoothPixmapTransform);
      painter.drawPixmap(r, m_shot_full, m_shot_full.rect());
    }
    // Caption on a shade at the top
    QLinearGradient shade(0, 0, 0, 150 * k);
    shade.setColorAt(0, QColor(0, 0, 0, 200));
    shade.setColorAt(1, QColor(0, 0, 0, 0));
    painter.fillRect(QRectF(0, 0, width(), 150 * k), shade);
    painter.setFont(Font(true, int(32 * k), 700));
    painter.setPen(TEXT);
    painter.drawText(QRectF(80 * k, 30 * k, width() - 160 * k, 48 * k), Qt::AlignVCenter,
                     ShotGameTitle(path));
    painter.setFont(Font(false, int(20 * k), 400));
    painter.setPen(TEXT_SOFT);
    painter.drawText(QRectF(80 * k, 78 * k, width() - 160 * k, 30 * k), Qt::AlignVCenter,
                     tr("%1   ·   %2 / %3")
                         .arg(UiLocale().toString(QFileInfo(path).lastModified(),
                                                 QStringLiteral("d MMMM yyyy, HH:mm")))
                         .arg(m_shot_index + 1)
                         .arg(count));
    QLinearGradient bottom(0, height() - 130 * k, 0, height());
    bottom.setColorAt(0, QColor(0, 0, 0, 0));
    bottom.setColorAt(1, QColor(0, 0, 0, 200));
    painter.fillRect(QRectF(0, height() - 130 * k, width(), 130 * k), bottom);
    DrawHints(painter, {{QStringLiteral("D-Pad-L"), tr("Précédente")},
                        {QStringLiteral("D-Pad-R"), tr("Suivante")}},
              {{QStringLiteral("X"), m_shot_delete_armed ? tr("Confirmer") : tr("Supprimer")},
               {QStringLiteral("B"), tr("Retour")}});
    return;
  }

  QFont label = Font(false, int(18 * k), 600);
  label.setLetterSpacing(QFont::AbsoluteSpacing, 1.5 * k);
  painter.setFont(label);
  painter.setPen(ACCENT_SOFT);
  painter.drawText(QRectF(80 * k, 170 * k, 1200 * k, 30 * k), Qt::AlignVCenter,
                   tr("GALERIE DE CAPTURES · %1").arg(count));
  if (count == 0)
  {
    painter.setFont(Font(true, int(36 * k), 700));
    painter.setPen(TEXT);
    painter.drawText(QRectF(0, 400 * k, width(), 60 * k), Qt::AlignCenter,
                     tr("Aucune capture pour l'instant"));
    painter.setFont(Font(false, int(22 * k), 400));
    painter.setPen(TEXT_SOFT);
    painter.drawText(QRectF(0, 470 * k, width(), 40 * k), Qt::AlignCenter,
                     tr("En jeu : menu › Capture d'écran"));
    DrawHints(painter, {}, {{QStringLiteral("B"), tr("Retour")}});
    return;
  }

  constexpr int COLS = 4;
  const qreal gx = 80 * k, gy = 220 * k, gap = 24 * k;
  const qreal cw = (width() - 2 * gx - (COLS - 1) * gap) / COLS;
  const qreal ch = cw * 3 / 4;
  const qreal row_h = ch + 56 * k;
  const int rows = std::max(1, int((height() - gy - 120 * k) / row_h));
  const int sel_row = m_shot_index / COLS;
  const int total_rows = (count + COLS - 1) / COLS;
  const int first_row = std::clamp(sel_row - rows / 2, 0, std::max(0, total_rows - rows));
  int loaded = 0;
  for (int i = first_row * COLS; i < std::min(count, (first_row + rows) * COLS); ++i)
  {
    const int col = i % COLS, row = i / COLS - first_row;
    const QRectF cell(gx + col * (cw + gap), gy + row * row_h, cw, ch);
    QRectF r = cell;
    const QString& path = m_shots[i];
    auto it = m_shot_thumbs.find(path);
    if (it == m_shot_thumbs.end() && loaded < 2)
    {
      // A few thumbnails per frame, the next ones on the following frames
      QImageReader reader(path);
      const QSize full = reader.size();
      if (full.isValid())
        reader.setScaledSize(full.scaled(int(cw), int(ch), Qt::KeepAspectRatioByExpanding));
      it = m_shot_thumbs.emplace(path, QPixmap::fromImage(reader.read())).first;
      ++loaded;
    }
    if (it != m_shot_thumbs.end() && !it->second.isNull())
    {
      // The frame has the picture's own proportions (4:3 or 16:9), inside a 4:3 cell
      const QSizeF fit = QSizeF(it->second.size()).scaled(cell.size(), Qt::KeepAspectRatio);
      r = QRectF(cell.center().x() - fit.width() / 2, cell.bottom() - fit.height(), fit.width(),
                 fit.height());
    }
    QPainterPath clip;
    clip.addRoundedRect(r, 14 * k, 14 * k);
    painter.setPen(Qt::NoPen);
    painter.setBrush(SURFACE);
    painter.drawPath(clip);
    if (it != m_shot_thumbs.end() && !it->second.isNull())
    {
      painter.save();
      painter.setClipPath(clip);
      const QPixmap& pm = it->second;
      const QSizeF s = QSizeF(pm.size()).scaled(r.size(), Qt::KeepAspectRatioByExpanding);
      painter.drawPixmap(QRectF(r.center().x() - s.width() / 2, r.center().y() - s.height() / 2,
                                s.width(), s.height()),
                         pm, pm.rect());
      painter.restore();
    }
    const bool active = i == m_shot_index;
    if (active)
    {
      painter.setBrush(Qt::NoBrush);
      painter.setPen(QPen(ACCENT, 5 * k));
      painter.drawRoundedRect(r.adjusted(-4 * k, -4 * k, 4 * k, 4 * k), 17 * k, 17 * k);
    }
    painter.setFont(Font(false, int(18 * k), active ? 600 : 400));
    painter.setPen(active ? TEXT : TEXT_SOFT);
    painter.drawText(QRectF(cell.left(), r.bottom() + 8 * k, cell.width(), 30 * k), Qt::AlignVCenter,
                     QFontMetricsF(painter.font())
                         .elidedText(ShotGameTitle(path), Qt::ElideRight, cell.width()));
    AddHit(r, [this, i] {
      if (m_shot_index == i)
        HandleGallery(Action::Accept);
      else
      {
        m_shot_index = i;
        m_shot_delete_armed = false;
        m_audio->Play(Sound::Move);
      }
    });
  }
  if (loaded > 0)
    update();
  DrawHints(painter, {{QStringLiteral("A"), tr("Voir")}, {QStringLiteral("Y"), tr("Ouvrir le dossier")}},
            {{QStringLiteral("X"), m_shot_delete_armed ? tr("Confirmer") : tr("Supprimer")},
             {QStringLiteral("B"), tr("Retour")}});
}

// ================================================================== statistics

void BigPictureWindow::OpenStats()
{
  TimePlayed played;
  played.Reload();
  const QSettings& settings = Settings::GetQSettings();
  m_stats_top.clear();
  m_stats_recent.clear();
  m_stats_total_min = 0;
  m_stats_played = 0;
  std::set<std::string> seen;  // multi-disc games share one ID
  for (const Entry& e : m_all)
  {
    if (!e.game)
      continue;
    const std::string id = e.game->GetGameID();
    const qint64 minutes =
        std::chrono::duration_cast<std::chrono::minutes>(played.GetTimePlayed(id)).count();
    const qint64 last = settings.value(LastPlayedKey(e.path), 0).toLongLong();
    if (!seen.insert(id).second)
      continue;
    if (minutes > 0)
      m_stats_top.emplace_back(e, minutes);
    if (last > 0)
      m_stats_recent.emplace_back(e, last);
    if (minutes > 0 || last > 0)
      ++m_stats_played;
    m_stats_total_min += minutes;
  }
  const auto by_value = [](const auto& a, const auto& b) { return a.second > b.second; };
  std::sort(m_stats_top.begin(), m_stats_top.end(), by_value);
  std::sort(m_stats_recent.begin(), m_stats_recent.end(), by_value);
  if (m_stats_top.size() > 7)
    m_stats_top.resize(7);
  if (m_stats_recent.size() > 7)
    m_stats_recent.resize(7);
  BeginTransition(0);
  m_mode = Mode::Stats;
}

void BigPictureWindow::HandleStats(Action action)
{
  if (action == Action::Back || action == Action::Menu || action == Action::Accept)
    FocusRail();
}

void BigPictureWindow::DrawStats(QPainter& painter)
{
  const qreal k = height() / 1080.0;
  const auto duration = [this](qint64 minutes) {
    if (minutes >= 60)
      return tr("%1 h %2").arg(minutes / 60).arg(minutes % 60, 2, 10, QLatin1Char('0'));
    return tr("%1 min").arg(minutes);
  };
  QFont label = Font(false, int(18 * k), 600);
  label.setLetterSpacing(QFont::AbsoluteSpacing, 1.5 * k);
  painter.setFont(label);
  painter.setPen(ACCENT_SOFT);
  painter.drawText(QRectF(80 * k, 170 * k, 1200 * k, 30 * k), Qt::AlignVCenter,
                   tr("STATISTIQUES"));

  // Three big numbers
  const QString big[][2] = {
      {duration(m_stats_total_min), tr("de jeu au total")},
      {QString::number(m_stats_played), tr("jeux lancés")},
      {QString::number(m_all.size()), tr("jeux dans la bibliothèque")},
  };
  const qreal bw = (width() - 160 * k - 2 * 24 * k) / 3;
  for (int i = 0; i < 3; ++i)
  {
    const QRectF r(80 * k + i * (bw + 24 * k), 215 * k, bw, 130 * k);
    painter.setPen(Qt::NoPen);
    painter.setBrush(SURFACE);
    painter.drawRoundedRect(r, 18 * k, 18 * k);
    painter.setFont(Font(true, int(46 * k), 700));
    painter.setPen(i == 0 ? ACCENT : TEXT);
    painter.drawText(r.adjusted(28 * k, 14 * k, -28 * k, -56 * k), Qt::AlignLeft | Qt::AlignVCenter,
                     big[i][0]);
    painter.setFont(Font(false, int(20 * k), 400));
    painter.setPen(TEXT_SOFT);
    painter.drawText(r.adjusted(28 * k, 74 * k, -28 * k, -16 * k), Qt::AlignLeft | Qt::AlignVCenter,
                     big[i][1]);
  }

  const qreal col_w = (width() - 160 * k - 48 * k) / 2;
  const qreal top = 385 * k, row_h = 74 * k;
  for (int side = 0; side < 2; ++side)
  {
    const qreal x = 80 * k + side * (col_w + 48 * k);
    painter.setFont(label);
    painter.setPen(ACCENT_SOFT);
    painter.drawText(QRectF(x, top, col_w, 30 * k), Qt::AlignVCenter,
                     side == 0 ? tr("LES PLUS JOUÉS") : tr("DERNIÈRES PARTIES"));
    const auto& list = side == 0 ? m_stats_top : m_stats_recent;
    if (list.empty())
    {
      painter.setFont(Font(false, int(22 * k), 400));
      painter.setPen(TEXT_DIM);
      painter.drawText(QRectF(x, top + 44 * k, col_w, 40 * k), Qt::AlignVCenter,
                       tr("Rien pour l'instant"));
      continue;
    }
    const qint64 most = m_stats_top.empty() ? 1 : std::max<qint64>(1, m_stats_top.front().second);
    for (size_t i = 0; i < list.size(); ++i)
    {
      const auto& [entry, value] = list[i];
      const QRectF r(x, top + 44 * k + i * row_h, col_w, row_h - 10 * k);
      if (r.bottom() > height() - 110 * k)
        break;
      painter.setPen(Qt::NoPen);
      painter.setBrush(SURFACE);
      painter.drawRoundedRect(r, 14 * k, 14 * k);
      if (side == 0)
      {
        // Bar: share of the most played game
        QColor bar = ACCENT;
        bar.setAlpha(60);
        painter.setBrush(bar);
        painter.drawRoundedRect(QRectF(r.left(), r.top(), r.width() * value / most, r.height()),
                                14 * k, 14 * k);
      }
      const qreal cover_h = r.height() - 12 * k;
      const QPixmap cover = CoverFor(entry, QSize(int(cover_h * 0.72), int(cover_h)));
      qreal tx = r.left() + 18 * k;
      if (!cover.isNull())
      {
        painter.drawPixmap(QRectF(r.left() + 8 * k, r.top() + 6 * k, cover_h * 0.72, cover_h), cover,
                           cover.rect());
        tx = r.left() + 8 * k + cover_h * 0.72 + 14 * k;
      }
      const QString right = side == 0 ?
                                duration(value) :
                                UiLocale().toString(QDateTime::fromSecsSinceEpoch(value),
                                                   QStringLiteral("d MMM, HH:mm"));
      painter.setFont(Font(false, int(20 * k), 500));
      const qreal rw = QFontMetricsF(painter.font()).horizontalAdvance(right) + 24 * k;
      painter.setPen(TEXT_SOFT);
      painter.drawText(QRectF(r.right() - rw, r.top(), rw - 18 * k, r.height()),
                       Qt::AlignVCenter | Qt::AlignRight, right);
      painter.setFont(Font(false, int(21 * k), 600));
      painter.setPen(TEXT);
      painter.drawText(QRectF(tx, r.top(), r.right() - rw - tx, r.height()), Qt::AlignVCenter,
                       QFontMetricsF(painter.font())
                           .elidedText(entry.title, Qt::ElideRight, r.right() - rw - tx));
    }
  }
  DrawHints(painter, {}, {{QStringLiteral("B"), tr("Retour")}});
}

// ================================================================== real Wii Remote pairing

void BigPictureWindow::OpenWiiPair()
{
  m_pair_port = 0;
  m_pair_last_scan = 0;
  BeginTransition(0);
  m_mode = Mode::WiiPair;
}

void BigPictureWindow::HandleWiiPair(Action action)
{
  switch (action)
  {
  case Action::Left:
  case Action::Right:
  case Action::Up:
  case Action::Down:
    m_pair_port = (m_pair_port + ((action == Action::Right || action == Action::Down) ? 1 : 3)) % 4;
    m_audio->Play(Sound::Move);
    break;
  case Action::Accept:
    // Use a real Wii Remote on this player (Dolphin's own "Real Wii Remote" source)
    Config::SetBaseOrCurrent(Config::GetInfoForWiimoteSource(m_pair_port), WiimoteSource::Real);
    Config::Save();
    WiimoteReal::Refresh();
    m_pair_last_scan = m_clock.elapsed();
    m_audio->Play(Sound::Confirm);
    Toast(tr("Appuie sur SYNC ou 1 + 2 sur la Wiimote"));
    break;
  case Action::Options:
    Config::SetBaseOrCurrent(Config::GetInfoForWiimoteSource(m_pair_port), WiimoteSource::Emulated);
    Config::Save();
    m_audio->Play(Sound::Erase);
    Toast(tr("Joueur %1 : Wiimote émulée").arg(m_pair_port + 1));
    break;
  case Action::Back:
  case Action::Menu:
    m_audio->Play(Sound::Back);
    BeginTransition(0);
    m_mode = Mode::Library;
    break;
  default:
    break;
  }
}

void BigPictureWindow::DrawWiiPair(QPainter& painter)
{
  const qreal k = height() / 1080.0;
  const qint64 now = m_clock.elapsed();
  // Keep looking for Wii Remotes while this screen is open
  bool wants_real = false;
  for (int p = 0; p < 4; ++p)
    wants_real |= Config::Get(Config::GetInfoForWiimoteSource(p)) == WiimoteSource::Real;
  if (wants_real && now - m_pair_last_scan > 2500)
  {
    WiimoteReal::Refresh();
    m_pair_last_scan = now;
  }

  QFont label = Font(false, int(18 * k), 600);
  label.setLetterSpacing(QFont::AbsoluteSpacing, 1.5 * k);
  painter.setFont(label);
  painter.setPen(ACCENT_SOFT);
  painter.drawText(QRectF(80 * k, 170 * k, 1200 * k, 30 * k), Qt::AlignVCenter,
                   tr("ASSOCIER UNE VRAIE WIIMOTE"));

  // One card per player
  const qreal cw = (width() - 160 * k - 3 * 24 * k) / 4, ch = 200 * k;
  for (int p = 0; p < 4; ++p)
  {
    const QRectF r(80 * k + p * (cw + 24 * k), 215 * k, cw, ch);
    const bool active = p == m_pair_port;
    const WiimoteSource source = Config::Get(Config::GetInfoForWiimoteSource(p));
    bool connected = false;
    if (source == WiimoteSource::Real)
    {
      std::lock_guard lk(WiimoteReal::g_wiimotes_mutex);
      connected = WiimoteReal::g_wiimotes[p] && WiimoteReal::g_wiimotes[p]->IsConnected();
    }
    painter.setPen(active ? QPen(ACCENT, 5 * k) : Qt::NoPen);
    painter.setBrush(SURFACE);
    painter.drawRoundedRect(r, 18 * k, 18 * k);
    painter.setFont(Font(true, int(30 * k), 700));
    painter.setPen(TEXT);
    painter.drawText(QRectF(r.left() + 26 * k, r.top() + 22 * k, r.width() - 52 * k, 44 * k),
                     Qt::AlignVCenter, tr("Joueur %1").arg(p + 1));
    QString source_text, status;
    QColor status_color = TEXT_SOFT;
    switch (source)
    {
    case WiimoteSource::Real:
      source_text = tr("Vraie Wiimote");
      if (connected)
      {
        status = tr("Connectée");
        status_color = ACCENT;
      }
      else
      {
        static const char* dots[] = {"", ".", "..", "..."};
        status = tr("Recherche%1").arg(QString::fromLatin1(dots[(now / 400) % 4]));
      }
      break;
    case WiimoteSource::Emulated:
      source_text = tr("Wiimote émulée");
      status = tr("Manette actuelle");
      break;
    default:
      source_text = tr("Aucune");
      break;
    }
    painter.setFont(Font(false, int(21 * k), 500));
    painter.setPen(TEXT_SOFT);
    painter.drawText(QRectF(r.left() + 26 * k, r.top() + 80 * k, r.width() - 52 * k, 34 * k),
                     Qt::AlignVCenter, source_text);
    if (!status.isEmpty())
    {
      painter.setPen(Qt::NoPen);
      painter.setBrush(status_color);
      painter.drawEllipse(QRectF(r.left() + 26 * k, r.top() + 140 * k, 16 * k, 16 * k));
      painter.setFont(Font(false, int(21 * k), 600));
      painter.setPen(status_color == ACCENT ? ACCENT : TEXT);
      painter.drawText(QRectF(r.left() + 52 * k, r.top() + 128 * k, r.width() - 78 * k, 40 * k),
                       Qt::AlignVCenter, status);
    }
    AddHit(r, [this, p] {
      if (m_pair_port == p)
        HandleWiiPair(Action::Accept);
      else
      {
        m_pair_port = p;
        m_audio->Play(Sound::Move);
      }
    });
  }

  // Steps
  QStringList steps = {
      tr("Choisis le joueur puis appuie sur A : il utilisera une vraie Wiimote."),
      tr("Retire le cache des piles et appuie sur le bouton rouge SYNC (ou maintiens 1 + 2)."),
      tr("Les voyants clignotent pendant la recherche, puis un seul reste allumé : c'est prêt."),
#ifdef _WIN32
      tr("Rien ne se passe ? Associe-la d'abord dans Windows : Paramètres › Bluetooth › "
         "Ajouter un appareil, sans code PIN, puis reviens ici."),
#else
      tr("Rien ne se passe ? Vérifie que le Bluetooth est activé (Paramètres de Bazzite / KDE)."),
#endif
      tr("X remet la Wiimote émulée (ta manette) sur ce joueur."),
  };
  if (Config::Get(Config::MAIN_BLUETOOTH_PASSTHROUGH_ENABLED))
    steps.prepend(tr("Le Bluetooth passthrough est activé dans l'interface classique : désactive-le "
                     "pour utiliser cet écran."));
  qreal y = 460 * k;
  painter.setFont(Font(false, int(23 * k), 400));
  const QFontMetricsF fm(painter.font());
  for (int i = 0; i < steps.size(); ++i)
  {
    const QRectF num(80 * k, y, 44 * k, 44 * k);
    painter.setPen(Qt::NoPen);
    painter.setBrush(RAISED);
    painter.drawEllipse(num);
    painter.setFont(Font(false, int(21 * k), 700));
    painter.setPen(TEXT);
    painter.drawText(num, Qt::AlignCenter, QString::number(i + 1));
    painter.setFont(Font(false, int(23 * k), 400));
    painter.setPen(TEXT_SOFT);
    const QRectF text(144 * k, y, width() - 224 * k, 200 * k);
    const QRectF used = fm.boundingRect(text, Qt::TextWordWrap, steps[i]);
    painter.drawText(QRectF(text.left(), y + 6 * k, text.width(), used.height() + 4 * k),
                     Qt::TextWordWrap, steps[i]);
    y += std::max(56 * k, used.height() + 24 * k);
  }
  DrawHints(painter, {{QStringLiteral("D-Pad-L"), tr("Joueur")},
                      {QStringLiteral("A"), tr("Vraie Wiimote")}},
            {{QStringLiteral("X"), tr("Wiimote émulée")}, {QStringLiteral("B"), tr("Retour")}});
}

// ================================================================== side bar and sections

namespace
{

bool IsWii(const UICommon::GameFile& game)
{
  const auto platform = game.GetPlatform();
  return platform == DiscIO::Platform::WiiDisc || platform == DiscIO::Platform::WiiWAD;
}

QColor WithAlpha(QColor c, qreal a)
{
  c.setAlphaF(static_cast<float>(std::clamp<qreal>(a, 0, 1)));
  return c;
}

// A second colour for the background effects: the glow's hue, turned a little.
QColor Shifted(const QColor& c, qreal turn)
{
  float h, s, l, a;
  c.getHslF(&h, &s, &l, &a);
  if (!c.isValid() || h < 0)
    return c;
  const QColor out = QColor::fromHslF(static_cast<float>(std::fmod(h + turn + 1.0, 1.0)),
                                      std::clamp(s, 0.0f, 1.0f), std::clamp(l, 0.0f, 1.0f),
                                      std::clamp(a, 0.0f, 1.0f));
  return out.isValid() ? out : c;
}
}  // namespace

qreal BigPictureWindow::RailW() const
{
  return 248 * height() / 1080.0;
}

void BigPictureWindow::BeginContent(QPainter& painter)
{
  const int rail = static_cast<int>(RailW());
  painter.save();
  painter.translate(rail, 0);
  m_hit_dx = rail;
  m_vw = QWidget::width() - rail;
}

void BigPictureWindow::EndContent(QPainter& painter)
{
  m_vw = 0;
  m_hit_dx = 0;
  m_hint_margin = 0;
  painter.restore();
}

void BigPictureWindow::StepSection(int dir)
{
  const int n = static_cast<int>(Section::Count);
  GoSection(static_cast<Section>((static_cast<int>(m_section) + n + dir) % n), dir);
}

void BigPictureWindow::GoSection(Section section, int dir)
{
  if (section == m_section && m_mode == Mode::Library)
    return;
  if (m_section == Section::Settings)
    SaveBigPictureSettings();
  BeginTransition(dir);
  m_section = section;
  m_audio->Play(Sound::Page);
  m_settings_in_items = false;
  m_hero_focus = false;
  m_filter_focus = false;
  m_rail_focus = false;
  m_land_index = 0;
  m_mode = Mode::Library;
  switch (section)
  {
  case Section::Home:
    m_tab = Tab::Recent;
    break;
  case Section::Favorites:
    m_tab = Tab::Favorites;
    break;
  case Section::Settings:
    m_tab = Tab::Settings;
    break;
  default:
    m_tab = Tab::All;
    break;
  }
  ApplyTab();
  if (section == Section::Shots)
    OpenGallery();
  else if (section == Section::Stats)
    OpenStats();
}

void BigPictureWindow::FocusRail()
{
  if (m_xmb)
  {
    XmbReturn();
    return;
  }
  m_rail_focus = true;
  m_rail_index = static_cast<int>(m_section);
  m_audio->Play(Sound::Move);
}

bool BigPictureWindow::CanEnterRail() const
{
  if (m_mode == Mode::Stats)
    return true;
  if (m_mode == Mode::Gallery)
    return m_shots.empty() || m_shot_index % 4 == 0;
  switch (m_section)
  {
  case Section::Settings:
    return !m_settings_in_items;
  case Section::Home:
    if (m_entries.empty())
      return true;
    return m_hero_focus ? m_hero_button == 0 : m_selected == 0;
  case Section::Library:
  case Section::Favorites:
    if (m_filter_focus)
      return m_filter == 0;
    if (m_hero_focus)
      return false;
    return m_entries.empty() || m_view == Prefs::View::List || m_selected % 6 == 0;
  default:
    return true;
  }
}

int BigPictureWindow::LandingCount() const
{
  return m_section == Section::Saves ? 2 : 4;
}

void BigPictureWindow::ActivateLanding(int index)
{
  m_audio->Play(Sound::Confirm);
  if (m_section == Section::Saves)
  {
    if (index == 0)
      OpenMemcards();
    else
      OpenWiiSaves();
    return;
  }
  switch (index)
  {
  case 0:
    BeginTransition(0);
    m_mode_before_players = Mode::Library;
    m_mode = Mode::Players;
    break;
  case 1:
    StartSetup(0);
    break;
  case 2:
    OpenWiiPair();
    break;
  default:
    BeginTransition(0);
    m_diag_index = 0;
    m_mode = Mode::DeviceDiag;
    break;
  }
}

void BigPictureWindow::HandleLanding(Action action)
{
  const int n = LandingCount();
  switch (action)
  {
  case Action::Down:
  case Action::Up:
  {
    const int next = std::clamp(m_land_index + (action == Action::Down ? 1 : -1), 0, n - 1);
    if (next != m_land_index)
    {
      m_land_index = next;
      m_audio->Play(Sound::Move);
    }
    break;
  }
  case Action::Accept:
    ActivateLanding(m_land_index);
    break;
  case Action::Back:
    FocusRail();
    break;
  default:
    break;
  }
}

QString BigPictureWindow::LastPlayedText(const Entry& entry) const
{
  const qint64 last = Settings::GetQSettings().value(LastPlayedKey(entry.path), 0).toLongLong();
  if (last <= 0)
    return tr("Jamais");
  const qint64 days = QDateTime::fromSecsSinceEpoch(last).date().daysTo(QDate::currentDate());
  if (days <= 0)
    return tr("Aujourd'hui");
  if (days == 1)
    return tr("Hier");
  return tr("Il y a %1 jours").arg(days);
}

QString BigPictureWindow::PlayTimeText(const Entry& entry) const
{
  static TimePlayed s_time_played;
  static qint64 s_reloaded = -1;
  const qint64 now = QDateTime::currentSecsSinceEpoch();
  if (now - s_reloaded > 5)
  {
    s_time_played.Reload();
    s_reloaded = now;
  }
  const auto minutes = std::chrono::duration_cast<std::chrono::minutes>(
                           s_time_played.GetTimePlayed(entry.game->GetGameID()))
                           .count();
  if (minutes >= 60)
    return tr("%1 h %2").arg(minutes / 60).arg(minutes % 60, 2, 10, QLatin1Char('0'));
  if (minutes > 0)
    return tr("%1 min").arg(minutes);
  return QStringLiteral("—");
}

void BigPictureWindow::DrawGlyph(QPainter& painter, int glyph, const QRectF& rect,
                                 const QColor& color, qreal stroke)
{
  painter.save();
  painter.translate(rect.topLeft());
  painter.scale(rect.width() / 24.0, rect.height() / 24.0);
  QPen pen(color, stroke);
  pen.setCapStyle(Qt::RoundCap);
  pen.setJoinStyle(Qt::RoundJoin);
  painter.setPen(pen);
  painter.setBrush(Qt::NoBrush);
  QPainterPath p;
  const auto line = [&p](std::initializer_list<QPointF> pts) {
    bool first = true;
    for (const QPointF& pt : pts)
    {
      if (first)
        p.moveTo(pt);
      else
        p.lineTo(pt);
      first = false;
    }
  };
  switch (glyph)
  {
  case G_HOME:
    line({{3.5, 11}, {12, 3.5}, {20.5, 11}});
    line({{5.5, 9.5}, {5.5, 20}, {18.5, 20}, {18.5, 9.5}});
    line({{10, 20}, {10, 14}, {14, 14}, {14, 20}});
    break;
  case G_LIBRARY:
    p.addRoundedRect(QRectF(4, 4, 6.5, 16), 1.2, 1.2);
    p.addRoundedRect(QRectF(13.5, 4, 6.5, 16), 1.2, 1.2);
    break;
  case G_HEART:
    p.moveTo(12, 20.5);
    p.cubicTo(3, 14, 3, 5.5, 8, 5.5);
    p.cubicTo(10.2, 5.5, 11.4, 7, 12, 8.2);
    p.cubicTo(12.6, 7, 13.8, 5.5, 16, 5.5);
    p.cubicTo(21, 5.5, 21, 14, 12, 20.5);
    break;
  case G_CAMERA:
    line({{4, 7.5}, {7.5, 7.5}, {9.2, 5}, {14.8, 5}, {16.5, 7.5}, {20, 7.5}, {20, 19}, {4, 19}, {4, 7.5}});
    p.addEllipse(QPointF(12, 13), 3.4, 3.4);
    break;
  case G_CARD:
    line({{6, 3.5}, {18, 3.5}, {18, 20.5}, {6, 20.5}, {6, 3.5}});
    line({{9, 3.5}, {9, 8.5}, {15, 8.5}, {15, 3.5}});
    line({{9.5, 14}, {14.5, 14}});
    line({{9.5, 17}, {14.5, 17}});
    break;
  case G_BARS:
    line({{5, 20}, {5, 11}});
    line({{12, 20}, {12, 4}});
    line({{19, 20}, {19, 14}});
    break;
  case G_PAD:
    p.addRoundedRect(QRectF(2.5, 7, 19, 10.5), 5, 5);
    line({{7.5, 10}, {7.5, 14.5}});
    line({{5.3, 12.2}, {9.7, 12.2}});
    p.addEllipse(QPointF(16.3, 12.2), 1.3, 1.3);
    break;
  case G_SLIDERS:
    line({{4, 7}, {13.5, 7}});
    line({{18.5, 7}, {20, 7}});
    line({{4, 17}, {5.5, 17}});
    line({{10.5, 17}, {20, 17}});
    p.addEllipse(QPointF(16, 7), 2.4, 2.4);
    p.addEllipse(QPointF(8, 17), 2.4, 2.4);
    break;
  case G_MONITOR:
    p.addRoundedRect(QRectF(3, 5, 18, 11.5), 1.5, 1.5);
    line({{8.5, 20}, {15.5, 20}});
    line({{12, 16.5}, {12, 20}});
    break;
  case G_POWER:
    line({{12, 3.5}, {12, 11.5}});
    p.moveTo(7, 6.6);
    p.arcTo(QRectF(4, 5, 16, 16), 128, -256 - 20);
    break;
  case G_PLAY:
    line({{8, 5}, {19, 12}, {8, 19}, {8, 5}});
    break;
  case G_SAVE:
    line({{5, 4}, {16, 4}, {19, 7}, {19, 20}, {5, 20}, {5, 4}});
    line({{8.5, 4}, {8.5, 9}, {15, 9}, {15, 4}});
    line({{8.5, 20}, {8.5, 14}, {15.5, 14}, {15.5, 20}});
    break;
  case G_LOAD:
    line({{12, 4}, {12, 15}});
    line({{7.5, 10.5}, {12, 15}, {16.5, 10.5}});
    line({{5, 19.5}, {19, 19.5}});
    break;
  case G_GEAR:
    p.addEllipse(QPointF(12, 12), 3.3, 3.3);
    for (int i = 0; i < 8; ++i)
    {
      const qreal a = i * std::numbers::pi / 4;
      p.moveTo(12 + std::cos(a) * 6.3, 12 + std::sin(a) * 6.3);
      p.lineTo(12 + std::cos(a) * 9, 12 + std::sin(a) * 9);
    }
    break;
  case G_CODE:
    line({{9, 7}, {4, 12}, {9, 17}});
    line({{15, 7}, {20, 12}, {15, 17}});
    break;
  case G_DISC:
    p.addEllipse(QPointF(12, 12), 8.8, 8.8);
    p.addEllipse(QPointF(12, 12), 2.2, 2.2);
    break;
  case G_EXIT:
    line({{14, 4}, {19, 4}, {19, 20}, {14, 20}});
    line({{10, 8}, {6, 12}, {10, 16}});
    line({{6, 12}, {15, 12}});
    break;
  case G_PLAYERS:
    p.addEllipse(QPointF(9, 8), 3.3, 3.3);
    p.moveTo(2.8, 19.5);
    p.cubicTo(2.8, 12.5, 15.2, 12.5, 15.2, 19.5);
    p.moveTo(16.5, 5);
    p.cubicTo(20, 5.4, 20, 10.6, 16.5, 11);
    p.moveTo(18, 14.6);
    p.cubicTo(20.2, 15.4, 21.3, 17.2, 21.3, 19.5);
    break;
  case G_CLOCK:
    p.addEllipse(QPointF(12, 12), 8.6, 8.6);
    line({{12, 7}, {12, 12}, {15.5, 14}});
    break;
  case G_CUBE:
    line({{12, 2.8}, {20.2, 7.4}, {20.2, 16.6}, {12, 21.2}, {3.8, 16.6}, {3.8, 7.4}, {12, 2.8}});
    line({{3.8, 7.4}, {12, 12}, {20.2, 7.4}});
    line({{12, 12}, {12, 21.2}});
    break;
  case G_WINDOW:
    p.addRoundedRect(QRectF(3, 4.5, 18, 15), 2, 2);
    line({{3, 9}, {21, 9}});
    line({{9, 9}, {9, 19.5}});
    break;
  case G_SPARK:
    p.moveTo(10, 3.5);
    p.cubicTo(10.6, 9, 12, 10.4, 17.5, 11);
    p.cubicTo(12, 11.6, 10.6, 13, 10, 18.5);
    p.cubicTo(9.4, 13, 8, 11.6, 2.5, 11);
    p.cubicTo(8, 10.4, 9.4, 9, 10, 3.5);
    line({{18, 14.5}, {18, 20.5}});
    line({{15, 17.5}, {21, 17.5}});
    break;
  case G_SOUND:
    line({{3.5, 9.5}, {7.5, 9.5}, {12.5, 5}, {12.5, 19}, {7.5, 14.5}, {3.5, 14.5}, {3.5, 9.5}});
    p.moveTo(15.8, 9);
    p.cubicTo(17.4, 10.6, 17.4, 13.4, 15.8, 15);
    p.moveTo(18.3, 6.3);
    p.cubicTo(21.4, 9.4, 21.4, 14.6, 18.3, 17.7);
    break;
  case G_CHIP:
    p.addRoundedRect(QRectF(6.5, 6.5, 11, 11), 1.5, 1.5);
    p.addRect(QRectF(10, 10, 4, 4));
    for (const qreal v : {9.5, 14.5})
    {
      line({{v, 3.5}, {v, 6.5}});
      line({{v, 17.5}, {v, 20.5}});
      line({{3.5, v}, {6.5, v}});
      line({{17.5, v}, {20.5, v}});
    }
    break;
  case G_WRENCH:
    p.moveTo(14.2, 9.8);
    p.lineTo(4.6, 19.4);
    p.moveTo(19.6, 7.6);
    p.cubicTo(20.6, 10.4, 18.2, 13.2, 15.2, 12.6);
    p.cubicTo(12.4, 12, 11, 9, 12.4, 6.4);
    p.cubicTo(13.2, 4.8, 15, 4, 16.6, 4.4);
    p.lineTo(14.4, 6.8);
    p.lineTo(15, 9);
    p.lineTo(17.2, 9.6);
    p.lineTo(19.6, 7.6);
    break;
  case G_CONSOLE:
    p.addRoundedRect(QRectF(3.5, 6, 17, 12.5), 2, 2);
    p.addEllipse(QPointF(12, 12.2), 3.6, 3.6);
    line({{6.3, 9}, {7.7, 9}});
    line({{16.3, 15.6}, {17.7, 15.6}});
    line({{6.5, 18.5}, {6.5, 20}});
    line({{17.5, 18.5}, {17.5, 20}});
    break;
  case G_SYSTEM:
    p.addEllipse(QPointF(12, 12), 8.6, 8.6);
    line({{12, 11}, {12, 16.5}});
    p.addEllipse(QPointF(12, 7.6), 0.5, 0.5);
    break;
  default:  // G_LINK
    p.addRoundedRect(QRectF(8.5, 2.5, 7, 19), 2.5, 2.5);
    p.addEllipse(QPointF(12, 7.5), 1.6, 1.6);
    line({{11, 13.5}, {13, 13.5}});
    line({{11, 16.5}, {13, 16.5}});
    break;
  }
  painter.drawPath(p);
  painter.restore();
}

void BigPictureWindow::DrawPanel(QPainter& painter, const QRectF& rect, qreal radius)
{
  painter.setPen(QPen(WithAlpha(LINE, 0.9), std::max<qreal>(1, height() / 1080.0)));
  painter.setBrush(WithAlpha(SURFACE, 0.82));
  painter.drawRoundedRect(rect, radius, radius);
}

void BigPictureWindow::DrawRail(QPainter& painter)
{
  ProfStage ps("rail");
  const qreal k = height() / 1080.0;
  const qreal w = RailW();
  painter.fillRect(QRectF(0, 0, w, height()), WithAlpha(SURFACE_DEEP, 0.93));
  painter.fillRect(QRectF(w - std::max<qreal>(1, k), 0, std::max<qreal>(1, k), height()), LINE);

  // Logo
  painter.save();
  painter.translate(49 * k, 62 * k);
  QPen pen(ACCENT_SOFT, 2.2 * k);
  pen.setJoinStyle(Qt::RoundJoin);
  painter.setPen(pen);
  painter.setBrush(Qt::NoBrush);
  painter.drawPath(CubePath(34 * k));
  painter.restore();
  painter.setFont(LogoFont(int(22 * k)));
  painter.setPen(TEXT);
  painter.drawText(QRectF(78 * k, 40 * k, w - 84 * k, 44 * k), Qt::AlignVCenter,
                   QStringLiteral("Dolphin"));

  const QString names[] = {tr("Accueil"),     tr("Bibliothèque"), tr("Favoris"), tr("Captures"),
                           tr("Sauvegardes"), tr("Statistiques"), tr("Manettes"), tr("Réglages")};
  constexpr int glyphs[] = {G_HOME, G_LIBRARY, G_HEART, G_CAMERA, G_CARD, G_BARS, G_PAD, G_SLIDERS};
  const int count = static_cast<int>(Section::Count);
  const qreal x = 20 * k, iw = w - 40 * k, ih = 56 * k, step = 62 * k, y0 = 128 * k;
  const int active = static_cast<int>(m_section);
  const qreal target = y0 + active * step;
  if (m_rail_y < 0)
    m_rail_y = target;
  m_rail_y += (target - m_rail_y) * 0.3;
  if (std::abs(target - m_rail_y) < 0.5)
    m_rail_y = target;
  painter.setPen(Qt::NoPen);
  const bool on_section = m_rail_focus && m_rail_index < count;
  painter.setBrush(m_rail_focus ? TEXT : WithAlpha(TEXT, 0.88));
  painter.drawRoundedRect(QRectF(x, m_rail_y, iw, ih), 14 * k, 14 * k);
  if (on_section)
  {
    const qreal pulse = 0.75 + 0.25 * std::sin(m_time * 3.2);
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(WithAlpha(ACCENT_SOFT, pulse), 3.5 * k));
    painter.drawRoundedRect(QRectF(x, m_rail_y, iw, ih).adjusted(-5 * k, -5 * k, 5 * k, 5 * k),
                            18 * k, 18 * k);
  }

  const bool clickable =
      m_mode == Mode::Library || m_mode == Mode::Stats || (m_mode == Mode::Gallery && !m_shot_view);
  for (int i = 0; i < count; ++i)
  {
    const QRectF r(x, y0 + i * step, iw, ih);
    const bool on = i == active;
    const QColor fg = on ? BG : TEXT_SOFT;
    DrawGlyph(painter, glyphs[i], QRectF(r.left() + 14 * k, r.center().y() - 12 * k, 24 * k, 24 * k),
              fg);
    painter.setFont(Font(false, int(18 * k), on ? 700 : 500));
    painter.setPen(fg);
    QString n;
    if (i == static_cast<int>(Section::Library))
      n = QString::number(m_all.size());
    else if (i == static_cast<int>(Section::Favorites) && !m_favorites.isEmpty())
      n = QString::number(m_favorites.size());
    painter.drawText(QRectF(r.left() + 52 * k, r.top(), iw - (n.isEmpty() ? 58 : 100) * k, ih),
                     Qt::AlignVCenter, names[i]);
    if (!n.isEmpty())
    {
      painter.setFont(Font(false, int(14 * k), 500));
      painter.setPen(on ? BG : TEXT_DIM);
      painter.drawText(QRectF(r.right() - 60 * k, r.top(), 46 * k, ih),
                       Qt::AlignVCenter | Qt::AlignRight, n);
    }
    if (clickable)
    {
      AddHit(r, [this, i, active] {
        m_mode = Mode::Library;
        GoSection(static_cast<Section>(i), i > active ? 1 : -1);
      });
    }
  }

  // Bottom: what the Start menu holds, and how to change section
  const qreal by = height() - 200 * k;
  painter.fillRect(QRectF(28 * k, by, w - 56 * k, std::max<qreal>(1, k)), LINE);
  const struct
  {
    int glyph;
    QString text;
    int menu;
  } extra[] = {{G_MONITOR, tr("Interface classique"), 2}, {G_POWER, tr("Quitter Dolphin"), 3}};
  for (int i = 0; i < 2; ++i)
  {
    const QRectF r(x, by + 12 * k + i * 50 * k, iw, 46 * k);
    const bool on = m_rail_focus && m_rail_index == count + i;
    if (on)
    {
      painter.setPen(Qt::NoPen);
      painter.setBrush(TEXT);
      painter.drawRoundedRect(r, 12 * k, 12 * k);
      const qreal pulse = 0.75 + 0.25 * std::sin(m_time * 3.2);
      painter.setBrush(Qt::NoBrush);
      painter.setPen(QPen(WithAlpha(ACCENT_SOFT, pulse), 3.5 * k));
      painter.drawRoundedRect(r.adjusted(-5 * k, -5 * k, 5 * k, 5 * k), 16 * k, 16 * k);
    }
    DrawGlyph(painter, extra[i].glyph,
              QRectF(r.left() + 15 * k, r.center().y() - 11 * k, 22 * k, 22 * k),
              on ? BG : TEXT_DIM);
    painter.setFont(Font(false, int(16 * k), on ? 700 : 500));
    painter.setPen(on ? BG : TEXT_SOFT);
    painter.drawText(QRectF(r.left() + 52 * k, r.top(), iw - 56 * k, r.height()), Qt::AlignVCenter,
                     extra[i].text);
    if (clickable)
    {
      AddHit(r, [this, menu = extra[i].menu] {
        m_mode = Mode::Menu;
        m_menu_index = menu;
        HandleAction(Action::Accept);
      });
    }
  }
  if (m_icon_style == 4)
    return;  // no button icons: no help under the sections either
  const qreal hy = height() - 58 * k;
  DrawIcon(painter, QStringLiteral("B"), QRectF(x + 10 * k, hy - 17 * k, 34 * k, 34 * k));
  painter.setFont(Font(false, int(15 * k), 400));
  painter.setPen(TEXT_DIM);
  painter.drawText(QRectF(x + 54 * k, hy - 17 * k, iw - 54 * k, 34 * k), Qt::AlignVCenter,
                   m_rail_focus ? tr("Quitter") : tr("Sections"));
}

void BigPictureWindow::DrawHeader(QPainter& painter, const QString& title, const QString& sub)
{
  ProfStage ps("header");
  const qreal k = height() / 1080.0;
  const qreal cy = 64 * k;
  const QFont title_font = Font(true, int(32 * k), 700);
  painter.setFont(title_font);
  painter.setPen(TEXT);
  painter.drawText(QRectF(56 * k, cy - 26 * k, width() * 0.6, 52 * k), Qt::AlignVCenter, title);
  if (!sub.isEmpty())
  {
    const qreal tw = QFontMetricsF(title_font).horizontalAdvance(title);
    painter.setFont(Font(false, int(19 * k), 400));
    painter.setPen(TEXT_DIM);
    painter.drawText(QRectF(56 * k + tw + 18 * k, cy - 22 * k, width() * 0.5, 52 * k),
                     Qt::AlignVCenter, sub);
  }
  const QString clock = QTime::currentTime().toString(QStringLiteral("HH:mm"));
  const QFont clock_font = Font(true, int(24 * k), 700);
  painter.setFont(clock_font);
  painter.setPen(TEXT);
  const qreal clock_w = QFontMetricsF(clock_font).horizontalAdvance(clock);
  const qreal clock_x = width() - 56 * k - clock_w;
  painter.drawText(QRectF(clock_x, cy - 26 * k, clock_w + 4, 52 * k), Qt::AlignVCenter, clock);
  DrawControllerChips(painter, clock_x - 24 * k, cy);
}

void BigPictureWindow::DrawCover(QPainter& painter, const Entry& e, const QRectF& rect, qreal f)
{
  const qreal k = height() / 1080.0;
  const qreal grow = 0.05 * f;
  const QRectF r = rect.adjusted(-rect.width() * grow / 2, -rect.height() * grow / 2,
                                 rect.width() * grow / 2, rect.height() * grow / 2);
  if (f > 0.01)
  {
    QRadialGradient sh(QPointF(r.center().x(), r.bottom()), r.width() * 0.85);
    const QColor sc = m_ambient.isValid() ? m_ambient : ACCENT;
    sh.setColorAt(0, WithAlpha(sc, 0.38 * f));
    sh.setColorAt(1, WithAlpha(sc, 0));
    painter.fillRect(r.adjusted(-50 * k, r.height() * 0.5, 50 * k, 36 * k), sh);
  }
  QPainterPath clip;
  clip.addRoundedRect(r, 12 * k, 12 * k);
  const QPixmap cover = CoverFor(e, QSize(qRound(rect.width()), qRound(rect.height())));
  painter.save();
  if (!cover.isNull())
  {
    // At rest the picture has exactly its size on screen: copied, not rescaled
    if (f < 0.004)
      painter.drawPixmap(QPointF(qRound(r.left()), qRound(r.top())), cover);
    else
      painter.drawPixmap(r, cover, QRectF(cover.rect()));
  }
  else
  {
    painter.setClipPath(clip, Qt::IntersectClip);
    // No cover: a card in the game's own colour, with its banner and its name
    QColor base = AmbientFor(e);
    if (!base.isValid() || base == SURFACE)
      base = RAISED;
    QLinearGradient g(r.topLeft(), r.bottomLeft());
    g.setColorAt(0, base.lighter(118));
    g.setColorAt(1, base.darker(135));
    painter.fillRect(r, g);
    const qreal band = 26 * k;
    painter.fillRect(QRectF(r.left(), r.top(), r.width(), band), WithAlpha(QColor(8, 7, 18), 0.82));
    QFont small = Font(false, int(10 * k), 700);
    small.setLetterSpacing(QFont::AbsoluteSpacing, 2.4 * k);
    painter.setFont(small);
    painter.setPen(QColor(214, 211, 232));
    painter.drawText(QRectF(r.left(), r.top(), r.width(), band), Qt::AlignCenter,
                     IsWii(*e.game) ? QStringLiteral("WII") : QStringLiteral("GAMECUBE"));
    const QPixmap banner = BannerFor(e, QSize(int(r.width() - 24 * k), int((r.width() - 24 * k) / 3)));
    if (!banner.isNull())
      painter.drawPixmap(QPointF(r.left() + 12 * k, r.top() + band + 12 * k), banner);
    painter.setFont(Font(true, int(17 * k), 700));
    painter.setPen(QColor(248, 246, 255));
    painter.drawText(r.adjusted(12 * k, band + 10 * k, -12 * k, -12 * k),
                     Qt::AlignLeft | Qt::AlignBottom | Qt::TextWordWrap, e.title);
  }
  painter.restore();
  painter.setOpacity(1.0);
  if (m_favorites.contains(e.path))
    DrawStar(painter, QPointF(r.right() - 22 * k, r.top() + (cover.isNull() ? 48 : 22) * k), k);
  {
    const QString id = QString::fromStdString(e.game->GetGameID());
    auto hd = m_hd_known.find(id);
    if (hd == m_hd_known.end())
      hd = m_hd_known.insert(id, HasTexturePack(e.game->GetGameID()));
    if (hd.value())
    {
      const QRectF chip(r.left() + 8 * k, r.bottom() - 32 * k, 40 * k, 24 * k);
      painter.setPen(Qt::NoPen);
      painter.setBrush(QColor(10, 8, 20, 210));
      painter.drawRoundedRect(chip, 7 * k, 7 * k);
      painter.setFont(Font(false, int(13 * k), 800));
      painter.setPen(Qt::white);
      painter.drawText(chip, Qt::AlignCenter, QStringLiteral("HD"));
    }
  }
  if (f > 0.01)
  {
    const qreal pulse = 0.8 + 0.2 * std::sin(m_time * 3.2);
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(WithAlpha(TEXT, f * pulse), 4 * k));
    const qreal o = 7 * k;
    painter.drawRoundedRect(r.adjusted(-o, -o, o, o), 18 * k, 18 * k);
  }
}

void BigPictureWindow::DrawAction(QPainter& painter, const QRectF& r, const QString& icon,
                                  const QString& label, bool primary, bool focused)
{
  const qreal k = height() / 1080.0;
  painter.setPen(primary ? Qt::NoPen : QPen(LINE, std::max<qreal>(1, 1.2 * k)));
  painter.setBrush(primary ? TEXT : RAISED);
  painter.drawRoundedRect(r, 16 * k, 16 * k);
  const QFont font = Font(false, int((primary ? 21 : 18) * k), primary ? 700 : 600);
  const qreal is = icon.isEmpty() ? 0 : 34 * k;
  const qreal tw = QFontMetricsF(font).horizontalAdvance(label);
  qreal x = r.center().x() - (is + (is > 0 ? 10 * k : 0) + tw) / 2;
  if (is > 0)
  {
    DrawIcon(painter, icon, QRectF(x, r.center().y() - is / 2, is, is));
    x += is + 10 * k;
  }
  painter.setFont(font);
  painter.setPen(primary ? BG : TEXT);
  painter.drawText(QRectF(x, r.top(), tw + 4, r.height()), Qt::AlignVCenter, label);
  if (focused)
  {
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(ACCENT_SOFT, 3.5 * k));
    painter.drawRoundedRect(r.adjusted(-6 * k, -6 * k, 6 * k, 6 * k), 21 * k, 21 * k);
  }
}

BigPictureWindow::HeroLabel BigPictureWindow::LabelOfHero(int b, bool favorite) const
{
  switch (b)
  {
  case HERO_RESUME:
    return {QStringLiteral("A"), tr("Reprendre"), true};
  case HERO_PLAY:
    return {QStringLiteral("A"), tr("Jouer"), true};
  case HERO_NEW:
    return {QString(), tr("Nouvelle partie"), false};
  case HERO_SETTINGS:
    return {QStringLiteral("X"), tr("Réglages du jeu"), false};
  default:
    return {QStringLiteral("Y"), favorite ? tr("Retirer des favoris") : tr("Favori"), false};
  }
}

void BigPictureWindow::DrawHome(QPainter& painter)
{
  const qreal k = height() / 1080.0;
  const Entry* sel = Selected();
  if (!sel)
    return;
  const qreal x0 = 56 * k, x1 = width() - 56 * k;
  const int hour = QTime::currentTime().hour();
  const QString hello = hour >= 18 || hour < 5 ? tr("Bonsoir.") : tr("Bonjour.");
  DrawHeader(painter, hello + QLatin1Char(' ') +
                          (m_home_all ? tr("On joue à quoi ?") : tr("On reprend ?")),
             QString());

  ProfStage* ps_hero = new ProfStage("home-hero");
  // ---- The selected game, in large
  const QRectF panel(x0, 116 * k, x1 - x0, 428 * k);
  DrawPanel(painter, panel, 28 * k);
  const bool resume = HasResume(*sel);
  const QRectF img(panel.left() + 22 * k, panel.top() + 22 * k,
                   384 * k * (resume ? std::clamp<qreal>(ResumeAspect(*sel), 1.2, 1.8) : 4.0 / 3.0),
                   384 * k);
  const qreal e = EaseOut(m_hero_t);
  painter.save();
  painter.setOpacity(0.25 + 0.75 * e);
  {
    QPainterPath clip;
    clip.addRoundedRect(img, 18 * k, 18 * k);
    painter.save();
    painter.setClipPath(clip, Qt::IntersectClip);
    painter.fillRect(img, SURFACE_DEEP);
    const QPixmap& shot = resume ? ResumeShot(*sel) : QPixmap();
    if (resume && !shot.isNull())
    {
      // The picture of the saved moment, filling the frame (prepared once at this size)
      painter.drawPixmap(QPointF(qRound(img.left()), qRound(img.top())),
                         FramedShot(shot, img.size(), 18 * k));
    }
    else
    {
      // Never played: the cover, on a blurred glow of its own colour
      QRadialGradient g(img.center(), img.width() * 0.6);
      g.setColorAt(0, WithAlpha(AmbientFor(*sel), 0.55));
      g.setColorAt(1, WithAlpha(AmbientFor(*sel), 0.05));
      painter.fillRect(img, g);
      const qreal ch = img.height() - 44 * k, cw = ch * 0.714;
      const QRectF cr(img.center().x() - cw / 2, img.top() + 22 * k, cw, ch);
      painter.restore();
      painter.save();
      DrawCover(painter, *sel, cr, 0);
    }
    painter.restore();
    if (resume)
    {
      QFont badge = Font(false, int(13 * k), 700);
      badge.setLetterSpacing(QFont::AbsoluteSpacing, 1.2 * k);
      const QString text = tr("REPRISE AUTOMATIQUE");
      const qreal bw = QFontMetricsF(badge).horizontalAdvance(text) + 48 * k;
      const QRectF br(img.left() + 16 * k, img.top() + 16 * k, bw, 34 * k);
      painter.setPen(Qt::NoPen);
      painter.setBrush(WithAlpha(QColor(8, 7, 18), 0.86));
      painter.drawRoundedRect(br, 17 * k, 17 * k);
      painter.setBrush(OK_GREEN);
      painter.drawEllipse(QPointF(br.left() + 19 * k, br.center().y()), 4.5 * k, 4.5 * k);
      painter.setFont(badge);
      painter.setPen(QColor(248, 246, 255));
      painter.drawText(br.adjusted(32 * k, 0, 0, 0), Qt::AlignVCenter, text);

      QPainterPath strip_clip;
      strip_clip.addRoundedRect(img, 18 * k, 18 * k);
      painter.save();
      painter.setClipPath(strip_clip, Qt::IntersectClip);
      const QRectF strip(img.left(), img.bottom() - 48 * k, img.width(), 48 * k);
      painter.fillRect(strip, WithAlpha(QColor(8, 7, 18), 0.86));
      painter.restore();
      const QDateTime when = QFileInfo(ResumeStatePath(sel->game->GetGameID())).lastModified();
      const qint64 days = when.date().daysTo(QDate::currentDate());
      const QString day = days == 0 ? tr("Aujourd'hui") :
                          days == 1 ? tr("Hier") :
                                      UiLocale().toString(when.date(), QStringLiteral("d MMMM"));
      painter.setFont(Font(false, int(17 * k), 500));
      painter.setPen(QColor(228, 226, 245));
      painter.drawText(strip.adjusted(18 * k, 0, -18 * k, 0), Qt::AlignVCenter,
                       tr("%1 à %2 · Sauvegarde automatique")
                           .arg(day, when.time().toString(QStringLiteral("HH:mm"))));
    }
  }

  const qreal tx = img.right() + 44 * k;
  const qreal tw = panel.right() - 30 * k - tx;
  qreal y = panel.top() + 30 * k;
  QStringList meta;
  meta << (IsWii(*sel->game) ? QStringLiteral("WII") : QStringLiteral("GAMECUBE"));
  const QString region = RegionName(sel->game->GetRegion()).toUpper();
  if (!region.isEmpty())
    meta << region;
  if (!sel->game->GetGameID().empty())
    meta << QString::fromStdString(sel->game->GetGameID());
  QFont meta_font = Font(false, int(15 * k), 600);
  meta_font.setLetterSpacing(QFont::AbsoluteSpacing, 3 * k);
  painter.setFont(meta_font);
  painter.setPen(ACCENT_SOFT);
  painter.drawText(QRectF(tx, y, tw, 24 * k), Qt::AlignVCenter, meta.join(QStringLiteral(" · ")));
  y += 34 * k;

  const QRectF title_box(tx, y, tw, 138 * k);
  int title_px = int(64 * k);
  QFont title_font = Font(true, title_px, 700);
  title_font.setLetterSpacing(QFont::AbsoluteSpacing, -1.5 * k);
  QRectF needed;
  for (;;)
  {
    needed = QFontMetricsF(title_font)
                 .boundingRect(title_box, Qt::TextWordWrap | Qt::AlignLeft | Qt::AlignTop,
                               sel->title);
    if (needed.height() <= title_box.height() || title_px <= int(36 * k))
      break;
    title_px -= std::max(1, int(4 * k));
    title_font.setPixelSize(title_px);
  }
  painter.setFont(title_font);
  painter.setPen(TEXT);
  painter.drawText(title_box, Qt::TextWordWrap | Qt::AlignLeft | Qt::AlignTop, sel->title);
  y += std::min(needed.height(), title_box.height()) + 18 * k;

  // Facts, as small tiles
  {
    QStringList facts;
    const QString last = LastPlayedText(*sel);
    facts << (last == tr("Jamais") ? tr("Jamais lancé") : tr("Dernière partie : %1").arg(last.toLower()));
    const QString time = PlayTimeText(*sel);
    if (time != QStringLiteral("—"))
      facts << tr("%1 de jeu").arg(time);
    if (sel->discs.size() > 1)
      facts << tr("%1 disques").arg(sel->discs.size());
    const QFont ff = Font(false, int(17 * k), 500);
    painter.setFont(ff);
    qreal fx = tx;
    for (const QString& fact : facts)
    {
      const qreal fw = QFontMetricsF(ff).horizontalAdvance(fact) + 32 * k;
      if (fx + fw > tx + tw)
        break;
      const QRectF fr(fx, y, fw, 42 * k);
      painter.setPen(Qt::NoPen);
      painter.setBrush(RAISED);
      painter.drawRoundedRect(fr, 12 * k, 12 * k);
      painter.setPen(TEXT_SOFT);
      painter.drawText(fr, Qt::AlignCenter, fact);
      fx += fw + 12 * k;
    }
    y += 58 * k;
  }
  {
    const QString maker = QString::fromStdString(sel->game->GetLongMaker()).trimmed();
    const QString desc =
        QString::fromStdString(sel->game->GetDescription(UICommon::GameFile::Variant::LongAndNotCustom))
            .simplified();
    const QString text = maker.isEmpty() ? desc : desc.isEmpty() ? maker : maker + QStringLiteral(" · ") + desc;
    if (!text.isEmpty() && y + 30 * k < panel.bottom() - 110 * k)
    {
      const QFont df = Font(false, int(17 * k), 400);
      painter.setFont(df);
      painter.setPen(TEXT_DIM);
      painter.drawText(QRectF(tx, y, tw, 28 * k), Qt::AlignVCenter,
                       QFontMetricsF(df).elidedText(text, Qt::ElideRight, tw));
    }
  }

  // Buttons
  {
    const auto buttons = HeroButtons(*sel);
    const qreal bh = 68 * k, by = panel.bottom() - 28 * k - bh;
    qreal bx = tx;
    for (size_t i = 0; i < buttons.size(); ++i)
    {
      const HeroLabel l = LabelOfHero(buttons[i], m_favorites.contains(sel->path));
      const QFont f = Font(false, int((l.primary ? 21 : 18) * k), l.primary ? 700 : 600);
      const qreal bw = QFontMetricsF(f).horizontalAdvance(l.text) + (l.icon.isEmpty() ? 0 : 44 * k) +
                       (l.primary ? 56 : 40) * k;
      const QRectF r(bx, by, bw, bh);
      DrawAction(painter, r, l.icon, l.text, l.primary,
                 m_hero_focus && !m_rail_focus && static_cast<int>(i) == m_hero_button);
      AddHit(r, [this, i] {
        m_rail_focus = false;
        m_hero_focus = true;
        m_hero_button = static_cast<int>(i);
        HandleAction(Action::Accept);
      });
      bx += bw + 14 * k;
    }
  }
  painter.restore();

  delete ps_hero;
  ProfStage ps_row("home-row+hints");
  // ---- The row of games
  const qreal label_y = panel.bottom() + 30 * k;
  const int home_sort =
      std::clamp(Settings::GetQSettings().value(QStringLiteral("bigpicture/sort_home"), 1).toInt(), 0, 2);
  const QString row_title = home_sort == 0 ? tr("Tous les jeux") :
                            home_sort == 2 ? tr("Les plus joués") :
                            m_home_all     ? tr("Tous les jeux") :
                                             tr("Récemment joués");
  const QFont label_font = Font(true, int(26 * k), 700);
  painter.setFont(label_font);
  painter.setPen(TEXT);
  painter.drawText(QRectF(x0, label_y, 700 * k, 38 * k), Qt::AlignVCenter, row_title);
  painter.setFont(Font(false, int(17 * k), 400));
  painter.setPen(TEXT_DIM);
  painter.drawText(QRectF(x0 + QFontMetricsF(label_font).horizontalAdvance(row_title) + 14 * k,
                          label_y + 2 * k, 400 * k, 38 * k),
                   Qt::AlignVCenter, tr("%1 / %2").arg(m_selected + 1).arg(m_entries.size()));
  {
    // Sort order, changed with Z
    const QString names[] = {tr("Nom"), tr("Dernière partie"), tr("Temps de jeu")};
    const QFont bold = Font(false, int(17 * k), 700);
    const qreal ch_h = 42 * k;
    const qreal bw = QFontMetricsF(bold).horizontalAdvance(names[home_sort]) + 36 * k;
    const QRectF chip(x1 - bw, label_y - 2 * k, bw, ch_h);
    painter.setPen(QPen(LINE, std::max<qreal>(1, 1.2 * k)));
    painter.setBrush(WithAlpha(SURFACE, 0.85));
    painter.drawRoundedRect(chip, ch_h / 2, ch_h / 2);
    painter.setFont(bold);
    painter.setPen(TEXT);
    painter.drawText(chip, Qt::AlignCenter, names[home_sort]);
    AddHit(chip, [this] { HandleAction(Action::Sort); });
    const QFont normal = Font(false, int(17 * k), 500);
    painter.setFont(normal);
    painter.setPen(TEXT_SOFT);
    const QString label = tr("Trier :");
    const qreal lw = QFontMetricsF(normal).horizontalAdvance(label);
    painter.drawText(QRectF(chip.left() - 12 * k - lw, chip.top(), lw + 2, ch_h), Qt::AlignVCenter,
                     label);
    DrawIcon(painter, QStringLiteral("Z"),
             QRectF(chip.left() - 12 * k - lw - 46 * k, chip.center().y() - 17 * k, 36 * k, 34 * k));
  }

  constexpr int COLS = 8;
  const qreal gap = 22 * k;
  const qreal cw = (x1 - x0 - (COLS - 1) * gap) / COLS, ch = cw * 1.4;
  const qreal top = label_y + 58 * k;
  const int count = static_cast<int>(m_entries.size());
  if (m_selected < m_row_first)
    m_row_first = m_selected;
  if (m_selected >= m_row_first + COLS)
    m_row_first = m_selected - COLS + 1;
  m_row_first = std::clamp(m_row_first, 0, std::max(0, count - COLS));
  m_row_scroll += (m_row_first - m_row_scroll) * 0.22;
  if (std::abs(m_row_first - m_row_scroll) < 0.002)
    m_row_scroll = m_row_first;

  painter.save();
  painter.setClipRect(QRectF(x0 - 20 * k, top - 24 * k, x1 - x0 + 40 * k, ch + 100 * k));
  const QFont name_font = Font(false, int(15 * k), 500);
  for (int i = std::max(0, int(m_row_scroll) - 1); i < std::min(count, int(m_row_scroll) + COLS + 2); ++i)
  {
    const qreal f = m_hero_focus || m_rail_focus ? 0.0 : EaseOut(m_focus[i]);
    const QRectF r(x0 + (i - m_row_scroll) * (cw + gap), top, cw, ch);
    AddHit(r, [this, i] {
      m_rail_focus = false;
      ClickEntry(i);
    });
    DrawCover(painter, m_entries[i], r, f);
    if ((m_hero_focus || m_rail_focus) && i == m_selected)
    {
      // The buttons have the focus: the game they belong to stays marked
      painter.setBrush(Qt::NoBrush);
      painter.setPen(QPen(WithAlpha(TEXT, 0.45), 2.5 * k));
      painter.drawRoundedRect(r.adjusted(-5 * k, -5 * k, 5 * k, 5 * k), 16 * k, 16 * k);
    }
    painter.setFont(name_font);
    painter.setPen(i == m_selected ? TEXT : TEXT_DIM);
    painter.drawText(QRectF(r.left(), r.bottom() + 16 * k, cw, 24 * k), Qt::AlignVCenter,
                     QFontMetricsF(name_font).elidedText(LastPlayedText(m_entries[i]) == tr("Jamais") ?
                                                             m_entries[i].title :
                                                             LastPlayedText(m_entries[i]) +
                                                                 QStringLiteral(" · ") +
                                                                 PlayTimeText(m_entries[i]),
                                                         Qt::ElideRight, cw));
  }
  painter.restore();

  if (m_mode == Mode::Library)
  {
    m_hint_margin = 56 * k;
    DrawHints(painter,
              {{QStringLiteral("Control_Stick"), tr("Naviguer")},
               {QStringLiteral("D-Pad-U"), m_hero_focus ? QString() : tr("Boutons du jeu")}},
              {{QStringLiteral("A"), m_hero_focus ? tr("Valider") : resume ? tr("Reprendre") : tr("Jouer")},
               {QStringLiteral("X"), tr("Réglages du jeu")},
               {QStringLiteral("Y"), tr("Favori")},
               {QStringLiteral("Start-Pause"), tr("Menu")}});
  }
}

void BigPictureWindow::DrawGrid(QPainter& painter)
{
  const qreal k = height() / 1080.0;
  const qreal x0 = 56 * k, x1 = width() - 56 * k;
  const bool library = m_section == Section::Library;
  const int count = static_cast<int>(m_entries.size());
  DrawHeader(painter, library ? tr("Bibliothèque") : tr("Favoris"),
             count > 0 ? tr("%1 / %2").arg(m_selected + 1).arg(count) : QString());

  // ---- Filters and sort order
  const qreal fy = 112 * k, fh = 46 * k;
  if (library)
  {
    int n_wii = 0;
    for (const Entry& e : m_all)
      n_wii += IsWii(*e.game) ? 1 : 0;
    const int n_all = static_cast<int>(m_all.size());
    const QString names[] = {tr("Tous · %1").arg(n_all), tr("GameCube · %1").arg(n_all - n_wii),
                             tr("Wii · %1").arg(n_wii)};
    qreal fx = x0;
    for (int i = 0; i < 3; ++i)
    {
      const bool on = i == m_filter;
      const QFont f = Font(false, int(17 * k), on ? 700 : 500);
      const qreal fw = QFontMetricsF(f).horizontalAdvance(names[i]) + 36 * k;
      const QRectF r(fx, fy, fw, fh);
      painter.setPen(on ? Qt::NoPen : QPen(LINE, std::max<qreal>(1, 1.2 * k)));
      painter.setBrush(on ? TEXT : WithAlpha(SURFACE, 0.85));
      painter.drawRoundedRect(r, fh / 2, fh / 2);
      painter.setFont(f);
      painter.setPen(on ? BG : TEXT_SOFT);
      painter.drawText(r, Qt::AlignCenter, names[i]);
      if (m_filter_focus && on)
      {
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(ACCENT_SOFT, 3.5 * k));
        painter.drawRoundedRect(r.adjusted(-6 * k, -6 * k, 6 * k, 6 * k), fh / 2 + 6 * k,
                                fh / 2 + 6 * k);
      }
      AddHit(r, [this, i] {
        if (m_filter == i)
          return;
        m_filter = i;
        m_audio->Play(Sound::Move);
        ApplyTab();
      });
      fx += fw + 10 * k;
    }
  }
  {
    const int sort = Settings::GetQSettings().value(QStringLiteral("bigpicture/sort"), 0).toInt();
    const QString names[] = {tr("Nom"), tr("Dernière partie"), tr("Temps de jeu")};
    const QString current = names[std::clamp(sort, 0, 2)];
    const QFont bold = Font(false, int(17 * k), 700);
    const qreal bw = QFontMetricsF(bold).horizontalAdvance(current) + 36 * k;
    const QRectF chip(x1 - bw, fy, bw, fh);
    painter.setPen(QPen(LINE, std::max<qreal>(1, 1.2 * k)));
    painter.setBrush(WithAlpha(SURFACE, 0.85));
    painter.drawRoundedRect(chip, fh / 2, fh / 2);
    painter.setFont(bold);
    painter.setPen(TEXT);
    painter.drawText(chip, Qt::AlignCenter, current);
    AddHit(chip, [this] { HandleAction(Action::Sort); });
    const QFont normal = Font(false, int(17 * k), 500);
    painter.setFont(normal);
    painter.setPen(TEXT_SOFT);
    const QString label = tr("Trier :");
    const qreal lw = QFontMetricsF(normal).horizontalAdvance(label);
    painter.drawText(QRectF(chip.left() - 12 * k - lw, fy, lw + 2, fh), Qt::AlignVCenter, label);
    DrawIcon(painter, QStringLiteral("Z"),
             QRectF(chip.left() - 12 * k - lw - 46 * k, fy + fh / 2 - 17 * k, 36 * k, 34 * k));
  }

  const qreal gy = 186 * k;
  const qreal bottom = height() - 104 * k;
  if (count == 0)
  {
    painter.setFont(Font(true, int(38 * k), 700));
    painter.setPen(TEXT);
    const QString title = library ? tr("Aucun jeu") : tr("Aucun favori pour l'instant");
    const QString help = !library ?
                             tr("Dans la bibliothèque, appuie sur Y sur un jeu pour l'ajouter ici.") :
                         m_filter != 0 ?
                             tr("Aucun jeu de cette console dans tes dossiers.") :
                             tr("Ajoute un dossier de jeux depuis l'interface classique (Start > "
                                "Interface classique).");
    painter.drawText(QRectF(0, height() / 2.0 - 70 * k, width(), 60 * k), Qt::AlignCenter, title);
    painter.setFont(Font(false, int(21 * k), 400));
    painter.setPen(TEXT_SOFT);
    painter.drawText(QRectF(0, height() / 2.0, width(), 44 * k), Qt::AlignCenter, help);
    m_hint_margin = 56 * k;
    DrawHints(painter, {{QStringLiteral("D-Pad-L"), tr("Sections")}},
              {{QStringLiteral("B"), tr("Sections")}, {QStringLiteral("Start-Pause"), tr("Menu")}});
    return;
  }

  // ---- Detail of the selected game, on the right
  const Entry& sel = m_entries[m_selected];
  const QRectF aside(x1 - 440 * k, gy, 440 * k, bottom - gy);
  DrawPanel(painter, aside, 24 * k);
  {
    const qreal ax = aside.left() + 26 * k, aw = aside.width() - 52 * k;
    qreal y = aside.top() + 26 * k;
    painter.save();
    painter.setOpacity(0.3 + 0.7 * EaseOut(m_hero_t));
    QStringList meta;
    meta << (IsWii(*sel.game) ? QStringLiteral("WII") : QStringLiteral("GAMECUBE"));
    if (!sel.game->GetGameID().empty())
      meta << QString::fromStdString(sel.game->GetGameID());
    QFont meta_font = Font(false, int(13 * k), 600);
    meta_font.setLetterSpacing(QFont::AbsoluteSpacing, 3 * k);
    painter.setFont(meta_font);
    painter.setPen(ACCENT_SOFT);
    painter.drawText(QRectF(ax, y, aw, 20 * k), Qt::AlignVCenter, meta.join(QStringLiteral(" · ")));
    y += 30 * k;

    const QRectF title_box(ax, y, aw, 92 * k);
    int px = int(38 * k);
    QFont tf = Font(true, px, 700);
    QRectF needed;
    for (;;)
    {
      needed = QFontMetricsF(tf).boundingRect(title_box, Qt::TextWordWrap | Qt::AlignLeft | Qt::AlignTop,
                                              sel.title);
      if (needed.height() <= title_box.height() || px <= int(24 * k))
        break;
      px -= std::max(1, int(2 * k));
      tf.setPixelSize(px);
    }
    painter.setFont(tf);
    painter.setPen(TEXT);
    painter.drawText(title_box, Qt::TextWordWrap | Qt::AlignLeft | Qt::AlignTop, sel.title);
    y += std::min(needed.height(), title_box.height()) + 8 * k;
    const QString maker = QString::fromStdString(sel.game->GetLongMaker()).trimmed();
    if (!maker.isEmpty())
    {
      const QFont mf = Font(false, int(16 * k), 400);
      painter.setFont(mf);
      painter.setPen(TEXT_DIM);
      painter.drawText(QRectF(ax, y, aw, 24 * k), Qt::AlignVCenter,
                       QFontMetricsF(mf).elidedText(maker, Qt::ElideRight, aw));
      y += 30 * k;
    }
    y += 12 * k;

    const QString region = RegionName(sel.game->GetRegion());
    const std::pair<QString, QString> tiles[] = {
        {tr("Dernière partie"), LastPlayedText(sel)},
        {tr("Temps de jeu"), PlayTimeText(sel)},
        {tr("Disques"), sel.discs.size() > 1 ? tr("%1 disques").arg(sel.discs.size()) : tr("1 disque")},
        {tr("Région"), region.isEmpty() ? QStringLiteral("—") : region}};
    const qreal tgap = 10 * k, tile_w = (aw - tgap) / 2, tile_h = 64 * k;
    for (int i = 0; i < 4; ++i)
    {
      const QRectF r(ax + (i % 2) * (tile_w + tgap), y + (i / 2) * (tile_h + tgap), tile_w, tile_h);
      painter.setPen(Qt::NoPen);
      painter.setBrush(RAISED);
      painter.drawRoundedRect(r, 12 * k, 12 * k);
      painter.setFont(Font(false, int(13 * k), 500));
      painter.setPen(TEXT_DIM);
      painter.drawText(QRectF(r.left() + 14 * k, r.top() + 9 * k, tile_w - 20 * k, 20 * k),
                       Qt::AlignVCenter, tiles[i].first);
      painter.setFont(Font(false, int(18 * k), 600));
      painter.setPen(TEXT);
      painter.drawText(QRectF(r.left() + 14 * k, r.top() + 30 * k, tile_w - 20 * k, 26 * k),
                       Qt::AlignVCenter, tiles[i].second);
    }
    y += 2 * tile_h + tgap + 18 * k;

    const auto buttons = HeroButtons(sel);
    const qreal bh = 58 * k, bgap = 10 * k;
    const qreal btop = aside.bottom() - 26 * k - buttons.size() * bh - (buttons.size() - 1) * bgap;
    if (HasResume(sel) && btop - y > 120 * k)
    {
      // The saved moment
      const QPixmap& shot = ResumeShot(sel);
      const qreal ih = std::min<qreal>(btop - y - 18 * k, aw / ResumeAspect(sel));
      const qreal iw = std::min<qreal>(aw, ih * ResumeAspect(sel));
      const QRectF ir(ax + (aw - iw) / 2, y, iw, ih);
      QPainterPath clip;
      clip.addRoundedRect(ir, 14 * k, 14 * k);
      painter.save();
      painter.setClipPath(clip, Qt::IntersectClip);
      painter.fillRect(ir, SURFACE_DEEP);
      if (!shot.isNull())
      {
        const QSizeF ss = QSizeF(shot.size()).scaled(ir.size(), Qt::KeepAspectRatioByExpanding);
        painter.drawPixmap(QRectF(ir.center().x() - ss.width() / 2, ir.center().y() - ss.height() / 2,
                                  ss.width(), ss.height()),
                           shot, QRectF(shot.rect()));
      }
      painter.fillRect(QRectF(ir.left(), ir.bottom() - 34 * k, ir.width(), 34 * k),
                       WithAlpha(QColor(8, 7, 18), 0.86));
      painter.restore();
      const QDateTime when = QFileInfo(ResumeStatePath(sel.game->GetGameID())).lastModified();
      painter.setFont(Font(false, int(14 * k), 500));
      painter.setPen(QColor(228, 226, 245));
      painter.drawText(QRectF(ir.left() + 12 * k, ir.bottom() - 34 * k, ir.width() - 24 * k, 34 * k),
                       Qt::AlignVCenter,
                       tr("Sauvegarde auto · %1")
                           .arg(UiLocale().toString(when, QStringLiteral("d MMM, HH:mm"))));
    }
    painter.restore();
    for (size_t i = 0; i < buttons.size(); ++i)
    {
      const HeroLabel l = LabelOfHero(buttons[i], m_favorites.contains(sel.path));
      const QRectF r(ax, btop + i * (bh + bgap), aw, bh);
      DrawAction(painter, r, l.icon, l.text, l.primary,
                 m_hero_focus && static_cast<int>(i) == m_hero_button);
      AddHit(r, [this, i] {
        m_hero_focus = true;
        m_hero_button = static_cast<int>(i);
        HandleAction(Action::Accept);
      });
    }
  }

  // ---- Letters (sorted by name)
  const qreal strip_w = 34 * k;
  const qreal strip_x = aside.left() - 20 * k - strip_w;
  const int sort = Settings::GetQSettings().value(QStringLiteral("bigpicture/sort"), 0).toInt();
  if (sort == 0)
  {
    QString letters;
    for (const Entry& e : m_entries)
    {
      const QChar c = InitialOf(e);
      if (letters.isEmpty() || letters.back() != c)
        letters += c;
    }
    const QChar cur = InitialOf(sel);
    DrawIcon(painter, QStringLiteral("C-Stick"), QRectF(strip_x - 3 * k, gy - 4 * k, 40 * k, 40 * k));
    const qreal lh = std::min<qreal>(25 * k, (bottom - gy - 48 * k) / std::max<qsizetype>(1, letters.size()));
    for (qsizetype i = 0; i < letters.size(); ++i)
    {
      const QRectF r(strip_x, gy + 44 * k + i * lh, strip_w, lh);
      const bool on = letters[i] == cur;
      if (on)
      {
        painter.setPen(Qt::NoPen);
        painter.setBrush(TEXT);
        painter.drawRoundedRect(r.adjusted(2 * k, 0, -2 * k, 0), 8 * k, 8 * k);
      }
      painter.setFont(Font(false, int(std::min<qreal>(14 * k, lh * 0.62)), on ? 700 : 600));
      painter.setPen(on ? BG : TEXT_DIM);
      painter.drawText(r, Qt::AlignCenter, QString(letters[i]));
    }
  }

  // ---- Covers
  constexpr int COLS = 6;
  const qreal gap = 20 * k;
  const qreal gx1 = strip_x - 20 * k;
  const qreal cw = (gx1 - x0 - (COLS - 1) * gap) / COLS, ch = cw * 1.4;
  const qreal step_y = ch + gap;
  const int rows = (count + COLS - 1) / COLS;
  const int visible = std::max(1, int((bottom - gy + gap) / step_y));
  const int sel_row = m_selected / COLS;
  if (sel_row < m_grid_first)
    m_grid_first = sel_row;
  if (sel_row >= m_grid_first + visible)
    m_grid_first = sel_row - visible + 1;
  m_grid_first = std::clamp(m_grid_first, 0, std::max(0, rows - visible));
  m_grid_scroll += (m_grid_first - m_grid_scroll) * 0.22;
  if (std::abs(m_grid_first - m_grid_scroll) < 0.002)
    m_grid_scroll = m_grid_first;

  painter.save();
  painter.setClipRect(QRectF(x0 - 20 * k, gy - 16 * k, gx1 - x0 + 36 * k, bottom - gy + 16 * k));
  const int first_row = std::max(0, int(m_grid_scroll) - 1);
  for (int i = first_row * COLS; i < std::min(count, (first_row + visible + 3) * COLS); ++i)
  {
    const int col = i % COLS, row = i / COLS;
    const QRectF r(x0 + col * (cw + gap), gy + (row - m_grid_scroll) * step_y, cw, ch);
    if (r.bottom() < gy - 20 * k || r.top() > bottom + 20 * k)
      continue;
    AddHit(r, [this, i] {
      m_filter_focus = false;
      m_rail_focus = false;
      ClickEntry(i);
    });
    const bool dim = m_hero_focus || m_filter_focus || m_rail_focus;
    DrawCover(painter, m_entries[i], r, dim ? 0.0 : EaseOut(m_focus[i]));
    if (dim && i == m_selected)
    {
      painter.setBrush(Qt::NoBrush);
      painter.setPen(QPen(WithAlpha(TEXT, 0.45), 2.5 * k));
      painter.drawRoundedRect(r.adjusted(-5 * k, -5 * k, 5 * k, 5 * k), 16 * k, 16 * k);
    }
  }
  painter.restore();
  // Soft edge where the covers scroll under the bottom
  {
    QLinearGradient fade(0, bottom - 44 * k, 0, bottom);
    fade.setColorAt(0, WithAlpha(BG, 0));
    fade.setColorAt(1, WithAlpha(BG, 0.9));
    painter.fillRect(QRectF(x0 - 20 * k, bottom - 44 * k, gx1 - x0 + 36 * k, 44 * k + 1), fade);
  }

  if (m_mode == Mode::Library)
  {
    m_hint_margin = 56 * k;
    const bool resume = HasResume(sel);
    DrawHints(painter,
              {{QStringLiteral("Control_Stick"), tr("Naviguer")}},
              {{QStringLiteral("A"), m_hero_focus || m_filter_focus ? tr("Valider") :
                                     resume                        ? tr("Reprendre") :
                                                                     tr("Jouer")},
               {QStringLiteral("B"), tr("Sections")},
               {QStringLiteral("X"), tr("Réglages du jeu")},
               {QStringLiteral("Y"), tr("Favori")},
               {QStringLiteral("Start-Pause"), tr("Menu")}});
  }
}

void BigPictureWindow::DrawLanding(QPainter& painter)
{
  const qreal k = height() / 1080.0;
  const bool saves = m_section == Section::Saves;
  DrawHeader(painter, saves ? tr("Sauvegardes") : tr("Manettes"), QString());
  struct Card
  {
    int glyph;
    QString title, text;
  };
  const std::vector<Card> cards =
      saves ? std::vector<Card>{{G_CARD, tr("Cartes mémoire GameCube"),
                                 tr("Voir, copier, déplacer ou effacer les sauvegardes des "
                                    "emplacements A et B.")},
                                {G_DISC, tr("Sauvegardes Wii"),
                                 tr("Voir, exporter ou effacer les sauvegardes des jeux Wii.")}} :
              std::vector<Card>{
                  {G_PLAYERS, tr("Joueurs"), tr("Qui joue sur quel port, pour le multijoueur.")},
                  {G_PAD, tr("Configurer la manette"),
                   tr("Refaire la configuration des touches de la manette du joueur 1.")},
                  {G_LINK, tr("Associer une vraie Wiimote"),
                   tr("Utiliser une Wiimote en Bluetooth à la place d'une manette.")},
                  {G_BARS, tr("Diagnostic des manettes"),
                   tr("Voir en direct ce qu'envoie chaque manette branchée.")}};
  const qreal x0 = 56 * k, w = std::min<qreal>(width() - 112 * k, 1100 * k);
  const qreal ch = 112 * k, step = ch + 14 * k;
  for (int i = 0; i < static_cast<int>(cards.size()); ++i)
  {
    const QRectF r(x0, 128 * k + i * step, w, ch);
    const bool on = i == m_land_index && !m_rail_focus;
    if (on)
    {
      painter.setPen(Qt::NoPen);
      painter.setBrush(TEXT);
      painter.drawRoundedRect(r, 22 * k, 22 * k);
    }
    else
    {
      DrawPanel(painter, r, 22 * k);
    }
    const QRectF tile(r.left() + 22 * k, r.center().y() - 32 * k, 64 * k, 64 * k);
    painter.setPen(Qt::NoPen);
    painter.setBrush(on ? WithAlpha(BG, 0.12) : RAISED);
    painter.drawRoundedRect(tile, 16 * k, 16 * k);
    DrawGlyph(painter, cards[i].glyph, tile.adjusted(16 * k, 16 * k, -16 * k, -16 * k),
              on ? BG : ACCENT_SOFT);
    painter.setFont(Font(true, int(25 * k), 700));
    painter.setPen(on ? BG : TEXT);
    painter.drawText(QRectF(tile.right() + 22 * k, r.top() + 22 * k, w - 220 * k, 34 * k),
                     Qt::AlignVCenter, cards[i].title);
    painter.setFont(Font(false, int(18 * k), 400));
    painter.setPen(on ? WithAlpha(BG, 0.8) : TEXT_SOFT);
    painter.drawText(QRectF(tile.right() + 22 * k, r.top() + 60 * k, w - 220 * k, 30 * k),
                     Qt::AlignVCenter, cards[i].text);
    if (on)
      DrawIcon(painter, QStringLiteral("A"),
               QRectF(r.right() - 66 * k, r.center().y() - 20 * k, 40 * k, 40 * k));
    AddHit(r, [this, i] {
      if (m_land_index == i)
        HandleAction(Action::Accept);
      else
      {
        m_land_index = i;
        m_audio->Play(Sound::Move);
      }
    });
  }
  if (!saves)
  {
    painter.setFont(Font(false, int(17 * k), 400));
    painter.setPen(TEXT_DIM);
    painter.drawText(QRectF(x0, 128 * k + cards.size() * step + 8 * k, w, 30 * k), Qt::AlignVCenter,
                     tr("Le détail de chaque touche se règle dans Réglages › Manettes."));
  }
  if (m_mode == Mode::Library)
  {
    m_hint_margin = 56 * k;
    DrawHints(painter,
              {{QStringLiteral("D-Pad-U"), QString()}, {QStringLiteral("D-Pad-D"), tr("Choisir")}},
              {{QStringLiteral("A"), tr("Ouvrir")},
               {QStringLiteral("B"), tr("Sections")},
               {QStringLiteral("Start-Pause"), tr("Menu")}});
  }
}

// ================================================================== disc and memory card

void BigPictureWindow::DrawDisc(QPainter& painter, const Entry& e, const QPointF& c, qreal wii_r)
{
  // The disc faces the screen and spins, slowly at first then faster and faster, the way a
  // disc starts up in a console.
  const qreal k = height() / 1080.0;
  const bool wii = IsWii(*e.game);
  const qreal r = wii ? wii_r : wii_r * 8.0 / 12.0;  // 12 cm and 8 cm discs
  const qreal hole = r * 0.125, hub = r * 0.30;

  const qreal age = std::max<qreal>(0, m_time - m_launch_start);
  const qreal in = EaseOut(std::min<qreal>(1, age / 0.5));
  // Speed (degrees per second): 40 at the start, +130 every second, up to 1500
  constexpr qreal V0 = 40, ACC = 130, VMAX = 1500;
  const qreal t_max = (VMAX - V0) / ACC;
  const qreal ta = std::min(age, t_max);
  const qreal speed = V0 + ACC * ta;
  const qreal angle = V0 * ta + 0.5 * ACC * ta * ta + std::max<qreal>(0, age - t_max) * VMAX;
  const bool front = true;
  const qreal sx = 1.0;

  const qreal floor_y = c.y() + wii_r;  // both sizes stand on the same floor
  const QPointF centre(c.x(), floor_y - r - 8 * k);

  const auto ring = [](qreal outer, qreal inner) {
    QPainterPath p;
    p.addEllipse(QPointF(0, 0), outer, outer);
    p.addEllipse(QPointF(0, 0), inner, inner);
    return p;  // odd-even fill: a ring
  };
  const QPainterPath face = ring(r, hole);
  const QPainterPath label = ring(r * 0.962, hub);

  QColor gc_top = AmbientFor(e);
  if (!gc_top.isValid() || gc_top == SURFACE)
    gc_top = QColor(72, 86, 152);
  {
    float h, sat, l, al;
    gc_top.getHslF(&h, &sat, &l, &al);
    gc_top = QColor::fromHslF(h < 0 ? 0.64f : h, std::clamp(sat, 0.25f, 0.75f),
                              std::clamp(l, 0.36f, 0.52f));
  }

  // One side of the disc, drawn flat around (0, 0)
  const auto draw_once = [&](QPainter& pt, qreal turn) {
    pt.save();
    pt.rotate(turn);
    pt.setPen(Qt::NoPen);
    pt.fillPath(face, QColor(232, 234, 240));  // clear plastic edge
    if (!front)
    {
      // Data side: silver, with the colours a disc throws back
      QConicalGradient cg(QPointF(0, 0), 20 + angle * 14);
      const QColor stops[] = {QColor(206, 210, 220), QColor(190, 222, 232), QColor(226, 214, 190),
                              QColor(206, 210, 220), QColor(212, 196, 226), QColor(190, 226, 206),
                              QColor(206, 210, 220)};
      for (int i = 0; i < 7; ++i)
        cg.setColorAt(i / 6.0, stops[i]);
      pt.fillPath(label, cg);
    }
    else if (wii)
    {
      pt.fillPath(label, QColor(92, 196, 244));
    }
    else
    {
      // GameCube: the game's colour on top, a black band below
      pt.fillPath(label, gc_top);
      pt.save();
      pt.setClipPath(label, Qt::IntersectClip);
      pt.fillRect(QRectF(-r, r * 0.34, 2 * r, r), QColor(14, 14, 18));
      pt.restore();
    }
    pt.fillPath(ring(hub, hole), QColor(238, 240, 246, 240));
    pt.setBrush(Qt::NoBrush);
    for (const qreal f : {1.0, 0.72, 0.52})
    {
      pt.setPen(QPen(QColor(178, 183, 198), std::max<qreal>(1, 1.4 * k)));
      pt.drawEllipse(QPointF(0, 0), hub * f, hub * f);
    }
    if (front)
    {
      // The game's name and its code, printed on the disc
      const QFont tf = Font(true, std::max(8, int(r * 0.105)), 700);
      pt.setFont(tf);
      pt.setPen(QColor(255, 255, 255, 240));
      const qreal tw = r * 1.25;
      pt.drawText(QRectF(-tw / 2, -r * 0.74, tw, r * 0.30), Qt::AlignCenter,
                       QFontMetricsF(tf).elidedText(e.title, Qt::ElideRight, tw));
      QFont idf = Font(false, std::max(7, int(r * 0.075)), 600);
      idf.setLetterSpacing(QFont::AbsoluteSpacing, r * 0.02);
      pt.setFont(idf);
      pt.setPen(QColor(255, 255, 255, 215));
      pt.drawText(QRectF(-r * 0.6, r * 0.50, r * 1.2, r * 0.24), Qt::AlignCenter,
                       QString::fromStdString(e.game->GetGameID()));
    }
    pt.restore();
  };
  const auto draw_side = [&](QPainter& pt) {
    // What does not turn with the disc: at speed, the print smears into rings
    const qreal blur = std::clamp<qreal>((speed - 250) / 700, 0, 1);
    const qreal base = std::fmod(angle, 360.0);
    const int ghosts = blur > 0.02 ? 4 : 0;
    const qreal op = pt.opacity();
    draw_once(pt, base);
    for (int g = 1; g <= ghosts; ++g)
    {
      pt.setOpacity(op * blur / (g + 1));
      draw_once(pt, base - g * speed * 0.011);
    }
    pt.setOpacity(op);
    // Light on the surface: it stays in place while the disc turns
    QConicalGradient sheen(QPointF(0, 0), 35);
    sheen.setColorAt(0.00, QColor(255, 255, 255, 0));
    sheen.setColorAt(0.06, QColor(255, 255, 255, 70));
    sheen.setColorAt(0.13, QColor(255, 255, 255, 0));
    sheen.setColorAt(0.50, QColor(255, 255, 255, 0));
    sheen.setColorAt(0.56, QColor(255, 255, 255, 46));
    sheen.setColorAt(0.63, QColor(255, 255, 255, 0));
    sheen.setColorAt(1.00, QColor(255, 255, 255, 0));
    pt.fillPath(face, sheen);
    pt.setBrush(Qt::NoBrush);
    pt.setPen(QPen(QColor(255, 255, 255, 100), std::max<qreal>(1, 1.5 * k)));
    pt.drawEllipse(QPointF(0, 0), r, r);
  };

  painter.save();
  painter.setOpacity(painter.opacity() * in);

  // Light on the floor, and the shadow of the disc
  {
    QRadialGradient g(QPointF(0, 0), wii_r * 1.5);
    g.setColorAt(0, WithAlpha(TEXT, 0.10));
    g.setColorAt(1, WithAlpha(TEXT, 0));
    painter.save();
    painter.translate(c.x(), floor_y + 6 * k);
    painter.scale(1, 0.16);
    painter.setPen(Qt::NoPen);
    painter.setBrush(g);
    painter.drawEllipse(QPointF(0, 0), wii_r * 1.5, wii_r * 1.5);
    QRadialGradient sh(QPointF(0, 0), r);
    sh.setColorAt(0, QColor(0, 0, 0, 150));
    sh.setColorAt(1, QColor(0, 0, 0, 0));
    painter.scale(std::max(0.25, sx), 0.6);
    painter.setBrush(sh);
    painter.drawEllipse(QPointF(0, 0), r, r);
    painter.restore();
  }

  // Reflection under the floor line, fading out
  {
    const qreal top = floor_y + 3 * k;
    const QRectF area(c.x() - wii_r - 4, top, 2 * wii_r + 8, wii_r * 0.9);
    QImage img(area.size().toSize(), QImage::Format_ARGB32_Premultiplied);
    if (!img.isNull())
    {
      img.fill(Qt::transparent);
      QPainter p(&img);
      if (p.isActive())
      {
        p.setRenderHint(QPainter::Antialiasing);
        p.save();
        p.translate(area.width() / 2, (2 * floor_y + 6 * k - centre.y()) - top);
        p.scale(sx, -1);
        draw_side(p);
        p.restore();
        QLinearGradient fade(0, 0, 0, img.height());
        fade.setColorAt(0, QColor(0, 0, 0, 105));
        fade.setColorAt(0.75, QColor(0, 0, 0, 0));
        fade.setColorAt(1, QColor(0, 0, 0, 0));
        p.setCompositionMode(QPainter::CompositionMode_DestinationIn);
        p.fillRect(img.rect(), fade);
        p.end();
        painter.drawImage(area.topLeft(), img);
      }
    }
  }

  painter.translate(centre);
  painter.scale(sx, 1);
  draw_side(painter);
  painter.restore();
}

void BigPictureWindow::DrawMemoryCard(QPainter& painter, const QRectF& card, const QString& name,
                                      bool active)
{
  const qreal k = height() / 1080.0;
  const QColor body(150, 157, 188);
  const QColor dark(104, 110, 140), light(196, 201, 224);

  // The shape of a memory card: rounded, with grips cut in both sides near the bottom
  QPainterPath shape;
  shape.addRoundedRect(card, 24 * k, 24 * k);
  QPainterPath grips;
  for (int side = 0; side < 2; ++side)
  {
    const qreal x = side == 0 ? card.left() : card.right();
    for (int j = 0; j < 3; ++j)
      grips.addEllipse(QPointF(x, card.bottom() - 150 * k + j * 34 * k), 7 * k, 12 * k);
  }
  shape = shape.subtracted(grips);

  painter.save();
  painter.setPen(Qt::NoPen);
  painter.translate(0, 9 * k);
  painter.fillPath(shape, QColor(0, 0, 0, 70));
  painter.translate(0, -9 * k);
  QLinearGradient g(card.topLeft(), card.bottomLeft());
  g.setColorAt(0, body.lighter(110));
  g.setColorAt(1, body.darker(108));
  painter.fillPath(shape, g);
  painter.setBrush(Qt::NoBrush);
  painter.setPen(QPen(light, 2 * k));
  painter.drawPath(shape);

  // The small arrow at the top
  QPolygonF arrow;
  const QPointF ac(card.center().x(), card.top() + 30 * k);
  arrow << QPointF(ac.x(), ac.y() - 10 * k) << QPointF(ac.x() + 11 * k, ac.y() + 8 * k)
        << QPointF(ac.x() - 11 * k, ac.y() + 8 * k);
  painter.setPen(Qt::NoPen);
  painter.setBrush(dark);
  painter.drawPolygon(arrow);

  // The name, pressed into the plastic
  QFont f = Font(true, int(30 * k), 700);
  f.setLetterSpacing(QFont::AbsoluteSpacing, 7 * k);
  painter.setFont(f);
  const QRectF tr_(card.left(), card.bottom() - 96 * k, card.width(), 70 * k);
  painter.setPen(light);
  painter.drawText(tr_.translated(0, 2 * k), Qt::AlignCenter, name.toUpper());
  painter.setPen(dark);
  painter.drawText(tr_, Qt::AlignCenter, name.toUpper());

  if (active)
  {
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(TEXT, 4 * k));
    painter.drawRoundedRect(card.adjusted(-9 * k, -9 * k, 9 * k, 9 * k), 31 * k, 31 * k);
  }
  painter.restore();
}

// ================================================================== cross-bar interface

namespace
{
enum XmbColumn
{
  XC_SYSTEM,
  XC_SETTINGS,
  XC_PADS,
  XC_SAVES,
  XC_MEDIA,
  XC_RECENT,
  XC_FAVORITES,
  XC_GAMECUBE,
  XC_WII,
  XC_COUNT,
};
constexpr int XMB_GLYPHS[XC_COUNT] = {G_POWER, G_SLIDERS, G_PAD,  G_CARD, G_CAMERA,
                                      G_CLOCK, G_HEART,   G_CUBE, G_DISC};
bool XmbIsGames(int col)
{
  return col >= XC_RECENT;
}
}  // namespace

std::vector<BigPictureWindow::XmbItem> BigPictureWindow::XmbItems(int col) const
{
  switch (col)
  {
  case XC_SYSTEM:
    return {{G_MONITOR, tr("Interface classique"), tr("Le Dolphin habituel, à la souris.")},
            {G_DISC, tr("Menu Wii"), tr("Le menu de la console Wii.")},
            {G_POWER, tr("Quitter Dolphin"), QString()}};
  case XC_SETTINGS:
  {
    std::vector<XmbItem> items;
    for (const auto& cat : m_settings)
    {
      const int n = static_cast<int>(cat.items.size());
      int glyph = G_SLIDERS;
      const struct
      {
        const char* name;
        int glyph;
      } known[] = {{"Interface", G_WINDOW},        {"Bibliothèque", G_LIBRARY},
                   {"Manettes", G_PAD},            {"Manettes Wii", G_LINK},
                   {"Graphismes", G_MONITOR},      {"Améliorations", G_SPARK},
                   {"Son", G_SOUND},               {"GameCube et Wii", G_CONSOLE},
                   {"Système", G_SYSTEM},          {"Avancé", G_CHIP},
                   {"Hacks graphiques", G_WRENCH}};
      for (const auto& entry : known)
      {
        if (cat.name == tr(entry.name))
          glyph = entry.glyph;
      }
      items.push_back({glyph, cat.name, n == 1 ? tr("1 réglage") : tr("%1 réglages").arg(n)});
    }
    return items;
  }
  case XC_PADS:
    return {{G_PLAYERS, tr("Joueurs"), tr("Qui joue sur quel port, pour le multijoueur.")},
            {G_PAD, tr("Configurer la manette"),
             tr("Refaire la configuration des touches de la manette du joueur 1.")},
            {G_LINK, tr("Associer une vraie Wiimote"),
             tr("Utiliser une Wiimote en Bluetooth à la place d'une manette.")},
            {G_BARS, tr("Diagnostic des manettes"),
             tr("Voir en direct ce qu'envoie chaque manette branchée.")}};
  case XC_SAVES:
    return {{G_CARD, tr("Cartes mémoire GameCube"),
             tr("Voir, copier, déplacer ou effacer les sauvegardes des emplacements A et B.")},
            {G_DISC, tr("Sauvegardes Wii"),
             tr("Voir, exporter ou effacer les sauvegardes des jeux Wii.")}};
  case XC_MEDIA:
    return {{G_CAMERA, tr("Galerie de captures"), tr("Les captures d'écran prises en jeu.")},
            {G_BARS, tr("Statistiques"), tr("Le temps passé sur chaque jeu.")}};
  default:
    return {};
  }
}

void BigPictureWindow::XmbApplyColumn()
{
  m_xmb_options = false;
  m_hero_focus = false;
  m_filter_focus = false;
  if (!XmbIsGames(m_xmb_col))
  {
    m_xmb_y = m_xmb_index[m_xmb_col];
    return;
  }
  switch (m_xmb_col)
  {
  case XC_RECENT:
    m_section = Section::Home;
    m_tab = Tab::Recent;
    m_filter = 0;
    break;
  case XC_FAVORITES:
    m_section = Section::Favorites;
    m_tab = Tab::Favorites;
    m_filter = 0;
    break;
  default:
    m_section = Section::Library;
    m_tab = Tab::All;
    m_filter = m_xmb_col == XC_WII ? 2 : 1;
    break;
  }
  ApplyTab();
  m_selected =
      std::clamp(m_xmb_index[m_xmb_col], 0, std::max(0, static_cast<int>(m_entries.size()) - 1));
  m_xmb_y = m_selected;
  m_hero_t = 0;
}

void BigPictureWindow::XmbReturn()
{
  m_audio->Play(Sound::Back);
  BeginTransition(0);
  if (m_xmb_settings)
  {
    SaveBigPictureSettings();
    m_xmb_settings = false;
    m_settings_in_items = false;
  }
  m_mode = Mode::Library;
  XmbApplyColumn();
}

void BigPictureWindow::XmbActivate(int index)
{
  m_audio->Play(Sound::Confirm);
  switch (m_xmb_col)
  {
  case XC_SYSTEM:
    if (index == 0)
      emit ClassicRequested();
    else if (index == 1)
      LaunchWiiMenu();
    else
      SetMode(Mode::ConfirmQuit);
    break;
  case XC_SETTINGS:
    if (index < static_cast<int>(m_settings.size()))
    {
      BeginTransition(0);
      m_xmb_settings = true;
      m_tab = Tab::Settings;
      m_settings_cat = index;
      m_settings_item = 0;
      m_settings_scroll = 0;
      m_settings_in_items = true;
    }
    break;
  case XC_PADS:
    if (index == 0)
    {
      BeginTransition(0);
      m_mode_before_players = Mode::Library;
      m_mode = Mode::Players;
    }
    else if (index == 1)
    {
      StartSetup(0);
    }
    else if (index == 2)
    {
      OpenWiiPair();
    }
    else
    {
      BeginTransition(0);
      m_diag_index = 0;
      m_mode = Mode::DeviceDiag;
    }
    break;
  case XC_SAVES:
    if (index == 0)
      OpenMemcards();
    else
      OpenWiiSaves();
    break;
  case XC_MEDIA:
    if (index == 0)
      OpenGallery();
    else
      OpenStats();
    break;
  default:
    break;
  }
}

void BigPictureWindow::HandleXmb(Action action)
{
  const bool games = XmbIsGames(m_xmb_col);
  const Entry* sel = games ? Selected() : nullptr;

  if (m_xmb_options)
  {
    // The side panel of a game
    const auto buttons = sel ? HeroButtons(*sel) : std::vector<int>{};
    const int n = static_cast<int>(buttons.size());
    switch (action)
    {
    case Action::Up:
    case Action::Down:
    {
      const int next = std::clamp(m_hero_button + (action == Action::Down ? 1 : -1), 0, std::max(0, n - 1));
      if (next != m_hero_button)
      {
        m_hero_button = next;
        m_audio->Play(Sound::Move);
      }
      break;
    }
    case Action::Accept:
      m_xmb_options = false;
      if (n > 0)
        ActivateHero(buttons[std::clamp(m_hero_button, 0, n - 1)]);
      break;
    case Action::Back:
    case Action::Options:
    case Action::Menu:
    case Action::Left:
      m_xmb_options = false;
      m_audio->Play(Sound::Back);
      break;
    default:
      break;
    }
    return;
  }

  const std::vector<XmbItem> items = games ? std::vector<XmbItem>{} : XmbItems(m_xmb_col);
  const int count = games ? static_cast<int>(m_entries.size()) : static_cast<int>(items.size());
  int& index = m_xmb_index[m_xmb_col];
  const auto move = [&](int by) {
    if (games)
    {
      SetSelected(m_selected + by);
      index = m_selected;
      return;
    }
    const int next = std::clamp(index + by, 0, std::max(0, count - 1));
    if (next != index)
    {
      index = next;
      m_audio->Play(Sound::Move);
    }
  };

  switch (action)
  {
  case Action::Left:
  case Action::Right:
  {
    const int next = std::clamp(m_xmb_col + (action == Action::Right ? 1 : -1), 0, XC_COUNT - 1);
    if (next == m_xmb_col)
      break;
    if (games)
      index = m_selected;
    m_xmb_col = next;
    m_xmb_col_t = 0;
    m_audio->Play(Sound::Page);
    XmbApplyColumn();
    break;
  }
  case Action::Up:
    move(-1);
    break;
  case Action::Down:
    move(1);
    break;
  case Action::PageUp:
    move(-6);
    break;
  case Action::PageDown:
    move(6);
    break;
  case Action::Accept:
    if (games)
    {
      if (!sel)
        m_audio->Play(Sound::Error);
      else if (HasResume(*sel))
        Launch(*sel, 0, true);
      else
        StartNewGame(*sel);
    }
    else if (count > 0)
    {
      XmbActivate(index);
    }
    break;
  case Action::Options:
    if (sel)
    {
      m_xmb_options = true;
      m_xmb_options_t = 0;
      m_hero_button = 0;
      m_audio->Play(Sound::MenuOpen);
    }
    break;
  case Action::Favorite:
    if (sel)
    {
      ToggleFavorite();
      index = m_selected;
    }
    break;
  case Action::Sort:
    if (games && m_xmb_col != XC_RECENT)
    {
      CycleSort();
      index = m_selected;
      m_xmb_y = m_selected;
    }
    break;
  case Action::Menu:
    m_audio->Play(Sound::MenuOpen);
    SetMode(Mode::Menu);
    m_menu_index = 0;
    break;
  case Action::Back:
    m_audio->Play(Sound::Back);
    SetMode(Mode::ConfirmQuit);
    break;
  default:
    break;
  }
}

QString BigPictureWindow::XmbGameSub(const Entry& e) const
{
  QStringList parts;
  if (m_favorites.contains(e.path))
    parts << QStringLiteral("★");
  if (HasResume(e))
    parts << tr("Reprise automatique");
  const QString last = LastPlayedText(e);
  parts << (last == tr("Jamais") ? tr("Jamais lancé") : last);
  const QString time = PlayTimeText(e);
  if (time != QStringLiteral("—"))
    parts << time;
  const QString region = RegionName(e.game->GetRegion());
  if (!region.isEmpty())
    parts << region;
  if (e.discs.size() > 1)
    parts << tr("%1 disques").arg(e.discs.size());
  return parts.join(QStringLiteral("  ·  "));
}

void BigPictureWindow::DrawXmbBackground(QPainter& painter)
{
  const qreal k = height() / 1080.0;
  const qreal W = QWidget::width(), H = height();
  const qreal t = m_time;

  // The colour: the theme's (tinted by the game), or one chosen in the settings
  static const QColor fixed[] = {QColor(28, 92, 214),  QColor(18, 150, 172), QColor(38, 150, 84),
                                 QColor(206, 158, 36), QColor(226, 112, 30), QColor(206, 44, 52),
                                 QColor(216, 70, 146), QColor(132, 72, 208), QColor(128, 134, 152)};
  const int choice = std::clamp(
      Settings::GetQSettings().value(QStringLiteral("bigpicture/xmb_color"), 0).toInt(), 0,
      static_cast<int>(std::size(fixed)));
  const auto mix = [](const QColor& a, const QColor& b, float f) {
    return QColor::fromRgbF(a.redF() + (b.redF() - a.redF()) * f,
                            a.greenF() + (b.greenF() - a.greenF()) * f,
                            a.blueF() + (b.blueF() - a.blueF()) * f);
  };
  QColor c0, c1, glow;
  if (choice == 0)
  {
    glow = m_ambient.isValid() && !m_xmb_settings ? m_ambient : ACCENT;
    c0 = BG;
    c1 = mix(BG, glow, 0.40f);
  }
  else
  {
    const QColor base = fixed[choice - 1];
    const bool light_theme = BG.lightnessF() > 0.5f;
    c0 = light_theme ? mix(QColor(255, 255, 255), base, 0.30f) : mix(QColor(4, 5, 10), base, 0.30f);
    c1 = light_theme ? mix(QColor(255, 255, 255), base, 0.62f) : mix(QColor(8, 9, 16), base, 0.92f);
    glow = light_theme ? base : base.lighter(135);
  }
  const bool lively = m_effect != Prefs::Effect::None;
  DrawBackdrop(painter, c0, c1, glow, lively ? 1.0 : 0.0, lively);
  if (!lively)
    return;

  // Sparks drifting over the ribbon
  painter.save();
  painter.setPen(Qt::NoPen);
  for (int i = 0; i < 40; ++i)
  {
    const qreal u = std::fmod(Hash01(i, 2) + t * (0.004 + Hash01(i, 3) * 0.012), 1.0);
    const qreal e = 0.585 + 0.085 * std::sin(u * 4.3 + t * 0.24) + 0.030 * std::sin(u * 9.4 - t * 0.17 + 1.3);
    const qreal y = (e + (Hash01(i, 4) - 0.25) * 0.16) * H;
    const qreal tw = 0.5 + 0.5 * std::sin(t * (1.2 + Hash01(i, 6) * 2.4) + i);
    painter.setBrush(WithAlpha(TEXT, 0.10 + 0.55 * tw * tw));
    const qreal r = (1.0 + Hash01(i, 7) * 1.8) * k;
    painter.drawEllipse(QPointF(u * W, y), r, r);
  }
  painter.restore();
}

void BigPictureWindow::DrawXmb(QPainter& painter)
{
  const qreal k = height() / 1080.0;
  const qreal W = width(), H = height();

  if (!m_xmb_started && !m_all.empty())
  {
    // First time: the recent games, or every GameCube game when nothing was played yet
    m_xmb_started = true;
    m_xmb_col = XC_RECENT;
    XmbApplyColumn();
    if (m_entries.empty())
    {
      m_xmb_col = XC_GAMECUBE;
      XmbApplyColumn();
    }
    m_xmb_x = m_xmb_col;
  }

  DrawXmbBackground(painter);

  const bool games = XmbIsGames(m_xmb_col);
  const std::vector<XmbItem> items = games ? std::vector<XmbItem>{} : XmbItems(m_xmb_col);
  const int count = games ? static_cast<int>(m_entries.size()) : static_cast<int>(items.size());
  const int cur =
      std::clamp(games ? m_selected : m_xmb_index[m_xmb_col], 0, std::max(0, count - 1));
  if (!games)
    m_xmb_index[m_xmb_col] = cur;

  m_xmb_x += (m_xmb_col - m_xmb_x) * 0.22;
  if (std::abs(m_xmb_col - m_xmb_x) < 0.002)
    m_xmb_x = m_xmb_col;
  m_xmb_y += (cur - m_xmb_y) * 0.26;
  if (std::abs(cur - m_xmb_y) < 0.002)
    m_xmb_y = cur;
  m_xmb_col_t = std::min<qreal>(1, m_xmb_col_t + 0.06);

  const qreal bar_y = 236 * k;   // centre of the line of categories
  const qreal cross_x = 430 * k; // where the column crosses it
  const qreal step_x = 200 * k;

  // ---- Categories
  const QString names[XC_COUNT] = {tr("Système"), tr("Réglages"), tr("Manettes"),
                                   tr("Sauvegardes"), tr("Captures"), tr("Récents"),
                                   tr("Favoris"), QStringLiteral("GameCube"), QStringLiteral("Wii")};
  for (int c = 0; c < XC_COUNT; ++c)
  {
    const qreal d = c - m_xmb_x;
    const qreal x = cross_x + d * step_x;
    if (x < -120 * k || x > W + 120 * k)
      continue;
    const qreal f = std::clamp<qreal>(1 - std::abs(d), 0, 1);
    const qreal size = (58 + 38 * f) * k;
    const QRectF r(x - size / 2, bar_y - size / 2, size, size);
    if (f > 0.01)
    {
      QRadialGradient halo(QPointF(x, bar_y), size * 1.25);
      halo.setColorAt(0, WithAlpha(TEXT, 0.16 * f));
      halo.setColorAt(1, WithAlpha(TEXT, 0));
      painter.fillRect(QRectF(x - size * 1.3, bar_y - size * 1.3, size * 2.6, size * 2.6), halo);
    }
    DrawGlyph(painter, XMB_GLYPHS[c], r, WithAlpha(TEXT, 0.42 + 0.58 * f), 1.35);
    if (f > 0.05)
    {
      painter.setFont(Font(false, int(20 * k), 600));
      painter.setPen(WithAlpha(TEXT, f));
      painter.drawText(QRectF(x - 150 * k, bar_y + size / 2 + 6 * k, 300 * k, 30 * k),
                       Qt::AlignCenter, names[c]);
    }
    AddHit(QRectF(x - step_x / 2, bar_y - 70 * k, step_x, 150 * k), [this, c] {
      if (c == m_xmb_col || m_xmb_options)
        return;
      if (XmbIsGames(m_xmb_col))
        m_xmb_index[m_xmb_col] = m_selected;
      m_xmb_col = c;
      m_xmb_col_t = 0;
      m_audio->Play(Sound::Page);
      XmbApplyColumn();
    });
  }

  // ---- Items of the column: the selected one under the line, those before it above
  const qreal sel_y = bar_y + 206 * k;
  const qreal above_y = bar_y - 140 * k;
  const auto item_y = [&](qreal d) {
    if (d >= 0)
      return d <= 1 ? sel_y + d * 128 * k : sel_y + 128 * k + (d - 1) * 86 * k;
    const qreal e = -d;
    return e <= 1 ? sel_y + (above_y - sel_y) * e : above_y - (e - 1) * 86 * k;
  };
  const qreal fade = EaseOut(m_xmb_col_t) * std::clamp<qreal>(1 - std::abs(m_xmb_col - m_xmb_x) * 1.6, 0, 1);
  const qreal text_x = cross_x + 96 * k;
  const qreal text_w = W - text_x - (games ? 760 : 140) * k;
  const QSize cover_size(int(92 * k), int(128 * k));
  for (int i = std::max(0, cur - 4); i < std::min(count, cur + 10); ++i)
  {
    const qreal d = i - m_xmb_y;
    const qreal y = item_y(d);
    if (y < -90 * k || y > H - 96 * k)
      continue;
    const qreal f = std::clamp<qreal>(1 - std::abs(d), 0, 1);
    qreal alpha = fade * (0.50 + 0.50 * f);
    if (d < -0.5)
      alpha *= std::max<qreal>(0.2, 1 - (-d - 0.5) * 0.35);
    if (y > H - 220 * k)
      alpha *= std::clamp<qreal>((H - 96 * k - y) / (124 * k), 0, 1);
    const qreal ih = (62 + 64 * f) * k;
    painter.setOpacity(alpha);
    QString title, sub;
    if (games)
    {
      const Entry& e = m_entries[i];
      title = e.title;
      if (f > 0.4)
        sub = XmbGameSub(e);
      const qreal iw = ih * 0.714;
      const QRectF cr(cross_x - iw / 2, y - ih / 2, iw, ih);
      const QPixmap cover = CoverFor(e, cover_size);
      painter.save();
      if (!cover.isNull())
      {
        painter.drawPixmap(cr, cover, QRectF(cover.rect()));
      }
      else
      {
        QPainterPath clip;
        clip.addRoundedRect(cr, 6 * k, 6 * k);
        painter.setClipPath(clip, Qt::IntersectClip);
        QColor c = AmbientFor(e);
        if (!c.isValid() || c == SURFACE)
          c = RAISED;
        painter.fillRect(cr, c);
        painter.setFont(Font(true, int(ih * 0.26), 700));
        painter.setPen(QColor(255, 255, 255, 220));
        painter.drawText(cr, Qt::AlignCenter, e.title.left(1).toUpper());
      }
      painter.restore();
      if (f > 0.4)
      {
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(WithAlpha(TEXT, 0.9 * f), 2.5 * k));
        painter.drawRoundedRect(cr.adjusted(-4 * k, -4 * k, 4 * k, 4 * k), 9 * k, 9 * k);
      }
    }
    else
    {
      title = items[i].title;
      if (f > 0.4)
        sub = items[i].sub;
      const qreal g = ih * 0.56;
      DrawGlyph(painter, items[i].glyph, QRectF(cross_x - g / 2, y - g / 2, g, g), TEXT, 1.5);
    }
    const QFont tf = Font(true, int((24 + 12 * f) * k), f > 0.5 ? 700 : 500);
    painter.setFont(tf);
    painter.setPen(TEXT);
    const bool two = !sub.isEmpty();
    painter.drawText(QRectF(text_x, y - (two ? 44 * k * f + 22 * k * (1 - f) : 22 * k), text_w, 44 * k),
                     Qt::AlignVCenter, QFontMetricsF(tf).elidedText(title, Qt::ElideRight, text_w));
    if (two)
    {
      const QFont sf = Font(false, int(19 * k), 400);
      painter.setFont(sf);
      painter.setPen(WithAlpha(TEXT_SOFT, f));
      painter.drawText(QRectF(text_x, y + 6 * k, text_w, 30 * k), Qt::AlignVCenter,
                       QFontMetricsF(sf).elidedText(sub, Qt::ElideRight, text_w));
    }
    painter.setOpacity(1.0);
    AddHit(QRectF(cross_x - 70 * k, y - ih / 2, text_w + 170 * k, ih), [this, i, games] {
      if (m_xmb_options)
        return;
      const int now = games ? m_selected : m_xmb_index[m_xmb_col];
      if (i == now)
      {
        HandleAction(Action::Accept);
      }
      else if (games)
      {
        SetSelected(i);
        m_xmb_index[m_xmb_col] = m_selected;
      }
      else
      {
        m_xmb_index[m_xmb_col] = i;
        m_audio->Play(Sound::Move);
      }
    });
  }
  if (count == 0)
  {
    painter.setOpacity(fade);
    painter.setFont(Font(true, int(30 * k), 700));
    painter.setPen(TEXT);
    painter.drawText(QRectF(cross_x - 48 * k, sel_y - 40 * k, W * 0.6, 44 * k), Qt::AlignVCenter,
                     m_xmb_col == XC_FAVORITES ? tr("Aucun favori pour l'instant") :
                     m_xmb_col == XC_RECENT    ? tr("Aucun jeu lancé récemment") :
                                                 tr("Aucun jeu"));
    painter.setFont(Font(false, int(19 * k), 400));
    painter.setPen(TEXT_SOFT);
    painter.drawText(QRectF(cross_x - 48 * k, sel_y + 6 * k, W * 0.7, 30 * k), Qt::AlignVCenter,
                     m_xmb_col == XC_FAVORITES ? tr("Appuie sur Y sur un jeu pour l'ajouter ici.") :
                     m_xmb_col == XC_RECENT ?
                                                 tr("Les jeux lancés depuis le mode manette apparaîtront ici.") :
                                                 tr("Aucun jeu de cette console dans tes dossiers."));
    painter.setOpacity(1.0);
  }

  // ---- The selected game, on the right
  const Entry* sel = games ? Selected() : nullptr;
  if (sel && count > 0)
  {
    const qreal e = EaseOut(m_hero_t) * fade;
    const qreal right = W - 64 * k;
    const qreal top = bar_y + 96 * k;
    painter.save();
    painter.setOpacity(e);
    const bool resume = HasResume(*sel);
    const QPixmap& shot = resume ? ResumeShot(*sel) : QPixmap();
    if (resume && !shot.isNull())
    {
      // The saved moment, with the cover laid over its corner
      const qreal aspect = std::clamp<qreal>(ResumeAspect(*sel), 1.2, 1.8);
      const qreal sh = 430 * k, sw = sh * aspect;
      const QRectF sr(right - sw, top, sw, sh);
      painter.drawPixmap(QPointF(qRound(sr.left()), qRound(sr.top())),
                         FramedShot(shot, sr.size(), 16 * k));
      QPainterPath strip;
      strip.addRoundedRect(QRectF(sr.left(), sr.bottom() - 44 * k, sw, 44 * k), 12 * k, 12 * k);
      painter.fillPath(strip, WithAlpha(QColor(8, 7, 18), 0.82));
      painter.setBrush(Qt::NoBrush);
      painter.setPen(QPen(WithAlpha(TEXT, 0.35), std::max<qreal>(1, 1.5 * k)));
      painter.drawRoundedRect(sr, 16 * k, 16 * k);
      const QDateTime when = QFileInfo(ResumeStatePath(sel->game->GetGameID())).lastModified();
      painter.setFont(Font(false, int(17 * k), 500));
      painter.setPen(QColor(232, 230, 246));
      painter.drawText(QRectF(sr.left() + 150 * k, sr.bottom() - 44 * k, sw - 166 * k, 44 * k),
                       Qt::AlignVCenter | Qt::AlignRight,
                       tr("Sauvegarde auto · %1")
                           .arg(UiLocale().toString(when, QStringLiteral("d MMM, HH:mm"))));
      const qreal ch = 250 * k, cw = ch * 0.714;
      DrawCover(painter, *sel, QRectF(sr.left() - cw * 0.42, sr.bottom() - ch + 56 * k, cw, ch), 0);
    }
    else
    {
      const qreal ch = 540 * k, cw = ch * 0.714;
      DrawCover(painter, *sel, QRectF(right - cw - 40 * k, top - 10 * k, cw, ch), 0);
    }
    painter.restore();
  }

  DrawHeader(painter, QString(), QString());

  // ---- Side panel: what can be done with the game
  if (m_xmb_options && sel)
  {
    m_xmb_options_t = std::min<qreal>(1, m_xmb_options_t + 0.12);
    const qreal e = EaseOut(m_xmb_options_t);
    m_hits.clear();
    painter.fillRect(QRectF(0, 0, W, H), WithAlpha(QColor(4, 4, 10), 0.45 * e));
    const qreal pw = 470 * k;
    const QRectF panel(W - pw * e, 0, pw, H);
    painter.fillRect(panel, WithAlpha(SURFACE_DEEP, 0.97));
    painter.fillRect(QRectF(panel.left(), 0, std::max<qreal>(1, k), H), LINE);
    const QFont tf = Font(true, int(26 * k), 700);
    painter.setFont(tf);
    painter.setPen(TEXT);
    painter.drawText(QRectF(panel.left() + 36 * k, 200 * k, pw - 72 * k, 80 * k),
                     Qt::TextWordWrap | Qt::AlignLeft | Qt::AlignBottom, sel->title);
    const auto buttons = HeroButtons(*sel);
    for (size_t i = 0; i < buttons.size(); ++i)
    {
      const HeroLabel l = LabelOfHero(buttons[i], m_favorites.contains(sel->path));
      const QRectF r(panel.left() + 24 * k, 310 * k + i * 70 * k, pw - 48 * k, 62 * k);
      const bool on = static_cast<int>(i) == m_hero_button;
      if (on)
      {
        painter.setPen(Qt::NoPen);
        painter.setBrush(TEXT);
        painter.drawRoundedRect(r, 14 * k, 14 * k);
      }
      painter.setFont(Font(false, int(21 * k), on ? 700 : 500));
      painter.setPen(on ? BG : TEXT);
      painter.drawText(r.adjusted(22 * k, 0, 0, 0), Qt::AlignVCenter, l.text);
      AddHit(r, [this, i] {
        m_hero_button = static_cast<int>(i);
        HandleAction(Action::Accept);
      });
    }
    painter.setFont(Font(false, int(17 * k), 400));
    painter.setPen(TEXT_DIM);
    DrawIcon(painter, QStringLiteral("A"), QRectF(panel.left() + 30 * k, H - 86 * k, 36 * k, 36 * k));
    painter.drawText(QRectF(panel.left() + 74 * k, H - 86 * k, 130 * k, 36 * k), Qt::AlignVCenter,
                     tr("Valider"));
    DrawIcon(painter, QStringLiteral("B"), QRectF(panel.left() + 210 * k, H - 86 * k, 36 * k, 36 * k));
    painter.drawText(QRectF(panel.left() + 254 * k, H - 86 * k, 160 * k, 36 * k), Qt::AlignVCenter,
                     tr("Fermer"));
    return;
  }

  if (m_mode == Mode::Library)
  {
    std::vector<std::pair<QString, QString>> right_hints;
    if (games && sel)
    {
      right_hints = {{QStringLiteral("A"), HasResume(*sel) ? tr("Reprendre") : tr("Jouer")},
                     {QStringLiteral("X"), tr("Options")},
                     {QStringLiteral("Y"), tr("Favori")}};
      if (m_xmb_col != XC_RECENT)
      {
        const int sort = Settings::GetQSettings().value(QStringLiteral("bigpicture/sort"), 0).toInt();
        const QString sorts[] = {tr("Nom"), tr("Dernière partie"), tr("Temps de jeu")};
        right_hints.push_back(
            {QStringLiteral("Z"), tr("Tri : %1").arg(sorts[std::clamp(sort, 0, 2)])});
      }
    }
    else if (!games)
    {
      right_hints = {{QStringLiteral("A"), tr("Ouvrir")}};
    }
    right_hints.push_back({QStringLiteral("B"), tr("Quitter")});
    right_hints.push_back({QStringLiteral("Start-Pause"), tr("Menu")});
    DrawHints(painter, {{QStringLiteral("Control_Stick"), tr("Naviguer")}}, right_hints);
  }
}

// ================================================================== drawn button icons

bool BigPictureWindow::DrawFlatIcon(QPainter& painter, int style, const QString& name,
                                    const QRectF& rect)
{
  enum Kind
  {
    K_A,
    K_B,
    K_X,
    K_Y,
    K_Z,
    K_L,
    K_R,
    K_START,
    K_LS,
    K_RS,
    K_DPAD,
  };
  Kind kind;
  QString dir;
  const auto with_dir = [&](const QString& base) {
    if (name.size() > base.size() + 1)
      dir = name.mid(base.size() + 1);
  };
  if (name == QStringLiteral("A"))
    kind = K_A;
  else if (name == QStringLiteral("B"))
    kind = K_B;
  else if (name == QStringLiteral("X"))
    kind = K_X;
  else if (name == QStringLiteral("Y"))
    kind = K_Y;
  else if (name == QStringLiteral("Z") || name.startsWith(QStringLiteral("Z-")))
    kind = K_Z;
  else if (name == QStringLiteral("L") || name.startsWith(QStringLiteral("L-")))
    kind = K_L;
  else if (name == QStringLiteral("R") || name.startsWith(QStringLiteral("R-")))
    kind = K_R;
  else if (name == QStringLiteral("Start-Pause"))
    kind = K_START;
  else if (name.startsWith(QStringLiteral("Control_Stick")))
  {
    kind = K_LS;
    with_dir(QStringLiteral("Control_Stick"));
  }
  else if (name.startsWith(QStringLiteral("C-Stick")))
  {
    kind = K_RS;
    with_dir(QStringLiteral("C-Stick"));
  }
  else if (name.startsWith(QStringLiteral("D-Pad")))
  {
    kind = K_DPAD;
    with_dir(QStringLiteral("D-Pad"));
  }
  else
    return false;
  if (dir.size() > 2 || dir.contains(QRegularExpression(QStringLiteral("[^UDLR]"))))
    dir.clear();

  const qreal s = std::min(rect.width(), rect.height()) / 2;  // the icon lives in [-1, 1]
  const QPointF c = rect.center();
  const auto at = [&](qreal x, qreal y) { return QPointF(c.x() + x * s, c.y() + y * s); };
  const QColor white(250, 250, 252), ink(34, 36, 46);
  const QColor grey(186, 189, 202), dark(38, 40, 48), darker(26, 27, 33);
  const QColor rim = WithAlpha(TEXT, 0.34);
  const qreal thin = std::max<qreal>(1.0, s * 0.06);

  painter.save();
  painter.setRenderHint(QPainter::Antialiasing);
  const auto label = [&](const QString& text, qreal size, const QColor& colour, qreal ox = 0,
                         qreal oy = 0) {
    painter.setFont(Font(true, std::max(6, static_cast<int>(size * s)), 700));
    painter.setPen(colour);
    painter.drawText(QRectF(c.x() + (ox - 2) * s, c.y() + (oy - 2) * s, 4 * s, 4 * s),
                     Qt::AlignCenter, text);
  };
  const auto disc = [&](qreal r, const QColor& fill, bool outlined, qreal ox = 0, qreal oy = 0) {
    painter.setPen(outlined ? QPen(rim, thin) : QPen(Qt::NoPen));
    painter.setBrush(fill);
    painter.drawEllipse(at(ox, oy), r * s, r * s);
  };
  // A rounded box whose four corners may differ (triggers and shoulder buttons)
  const auto box = [&](qreal hw, qreal hh, qreal tl, qreal tr, qreal br, qreal bl, const QColor& fill,
                       bool outlined) {
    QPainterPath p;
    const QRectF r(c.x() - hw * s, c.y() - hh * s, 2 * hw * s, 2 * hh * s);
    p.moveTo(r.left() + tl * s, r.top());
    p.lineTo(r.right() - tr * s, r.top());
    p.quadTo(r.topRight(), QPointF(r.right(), r.top() + tr * s));
    p.lineTo(r.right(), r.bottom() - br * s);
    p.quadTo(r.bottomRight(), QPointF(r.right() - br * s, r.bottom()));
    p.lineTo(r.left() + bl * s, r.bottom());
    p.quadTo(r.bottomLeft(), QPointF(r.left(), r.bottom() - bl * s));
    p.lineTo(r.left(), r.top() + tl * s);
    p.quadTo(r.topLeft(), QPointF(r.left() + tl * s, r.top()));
    painter.setPen(outlined ? QPen(rim, thin) : QPen(Qt::NoPen));
    painter.setBrush(fill);
    painter.drawPath(p);
  };
  // Small arrows for the directions a stick is used in
  const auto arrows = [&](qreal dist, const QColor& colour) {
    painter.setPen(Qt::NoPen);
    painter.setBrush(colour);
    for (const QChar ch : dir)
    {
      const QPointF v = ch == QLatin1Char('U') ? QPointF(0, -1) :
                        ch == QLatin1Char('D') ? QPointF(0, 1) :
                        ch == QLatin1Char('L') ? QPointF(-1, 0) :
                                                 QPointF(1, 0);
      const QPointF n(-v.y(), v.x());
      const QPointF tip = c + v * ((dist + 0.20) * s);
      const QPointF base = c + v * (dist * s);
      painter.drawPolygon(QPolygonF({tip, base + n * (0.20 * s), base - n * (0.20 * s)}));
    }
  };
  const auto cross = [&](const QColor& fill, const QColor& lit, bool outlined, bool split) {
    const qreal arm = 0.30, len = 0.92, gap = split ? 0.20 : 0.0;
    QPainterPath p;
    p.setFillRule(Qt::WindingFill);
    const qreal rad = 0.10 * s;
    const QRectF up(c.x() - arm * s, c.y() - len * s, 2 * arm * s, (len - gap + (split ? 0 : arm)) * s);
    const QRectF down(c.x() - arm * s, c.y() + (gap - (split ? 0 : arm)) * s, 2 * arm * s,
                      (len - gap + (split ? 0 : arm)) * s);
    const QRectF left(c.x() - len * s, c.y() - arm * s, (len - gap + (split ? 0 : arm)) * s, 2 * arm * s);
    const QRectF right(c.x() + (gap - (split ? 0 : arm)) * s, c.y() - arm * s,
                       (len - gap + (split ? 0 : arm)) * s, 2 * arm * s);
    for (const QRectF& r : {up, down, left, right})
      p.addRoundedRect(r, rad, rad);
    painter.setPen(outlined ? QPen(rim, thin) : QPen(Qt::NoPen));
    painter.setBrush(fill);
    painter.drawPath(split ? p : p.simplified());
    painter.setPen(Qt::NoPen);
    painter.setBrush(lit);
    for (const QChar ch : dir)
    {
      QRectF r = ch == QLatin1Char('U') ? up : ch == QLatin1Char('D') ? down : ch == QLatin1Char('L') ? left : right;
      // the tip of the arm
      if (ch == QLatin1Char('U'))
        r.setBottom(c.y() - (arm + 0.04) * s);
      else if (ch == QLatin1Char('D'))
        r.setTop(c.y() + (arm + 0.04) * s);
      else if (ch == QLatin1Char('L'))
        r.setRight(c.x() - (arm + 0.04) * s);
      else
        r.setLeft(c.x() + (arm + 0.04) * s);
      painter.drawRoundedRect(r.adjusted(0.07 * s, 0.07 * s, -0.07 * s, -0.07 * s), rad, rad);
    }
  };
  const auto stick = [&](const QColor& cap, const QString& letter, const QColor& letter_colour,
                         bool gate, qreal cap_r) {
    if (gate)
    {
      // the eight-sided gate of the GameCube sticks
      QPolygonF oct;
      for (int i = 0; i < 8; ++i)
      {
        const qreal a = (i + 0.5) * std::numbers::pi / 4;
        oct << at(std::cos(a) * 0.96, std::sin(a) * 0.96);
      }
      painter.setPen(QPen(rim, thin * 1.3, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
      painter.setBrush(WithAlpha(TEXT, 0.08));
      painter.drawPolygon(oct);
    }
    disc(cap_r, cap, !gate);
    painter.setPen(QPen(WithAlpha(QColor(0, 0, 0), 0.22), thin));
    painter.setBrush(Qt::NoBrush);
    painter.drawEllipse(c, cap_r * 0.66 * s, cap_r * 0.66 * s);
    if (!letter.isEmpty())
      label(letter, cap_r * 0.86, letter_colour);
    arrows(gate ? 0.72 : 0.80, gate ? white : WithAlpha(TEXT, 0.95));
  };
  const auto menu_lines = [&](const QColor& colour) {
    painter.setPen(QPen(colour, std::max<qreal>(1.2, s * 0.09), Qt::SolidLine, Qt::RoundCap));
    for (int i = -1; i <= 1; ++i)
      painter.drawLine(at(-0.26, i * 0.19), at(0.26, i * 0.19));
  };

  switch (style)
  {
  default:  // GameCube: the real shapes, flat
    switch (kind)
    {
    case K_A:
      disc(0.92, QColor(34, 176, 132), false);
      label(QStringLiteral("A"), 1.0, white);
      break;
    case K_B:
      disc(0.62, QColor(224, 62, 72), false);
      label(QStringLiteral("B"), 0.72, white);
      break;
    case K_X:
    case K_Y:
    {
      // the two kidney-shaped buttons that wrap around A: X on its right, Y above it
      painter.setPen(QPen(grey, 0.76 * s, Qt::SolidLine, Qt::RoundCap));
      painter.setBrush(Qt::NoBrush);
      const qreal r = 1.55 * s;
      if (kind == K_X)
        painter.drawArc(QRectF(c.x() - 2 * r, c.y() - r, 2 * r, 2 * r), -24 * 16, 48 * 16);
      else
        painter.drawArc(QRectF(c.x() - r, c.y(), 2 * r, 2 * r), 66 * 16, 48 * 16);
      label(kind == K_X ? QStringLiteral("X") : QStringLiteral("Y"), 0.62, ink, kind == K_X ? -0.02 : 0,
            kind == K_X ? 0 : 0.02);
      break;
    }
    case K_Z:
      box(0.96, 0.38, 0.20, 0.20, 0.20, 0.20, QColor(104, 86, 224), false);
      label(QStringLiteral("Z"), 0.60, white);
      break;
    case K_L:
      box(0.84, 0.62, 0.62, 0.20, 0.20, 0.20, grey, false);
      label(QStringLiteral("L"), 0.78, ink);
      break;
    case K_R:
      box(0.84, 0.62, 0.20, 0.62, 0.20, 0.20, grey, false);
      label(QStringLiteral("R"), 0.78, ink);
      break;
    case K_START:
      disc(0.40, grey, false, 0, 0.34);
      label(QStringLiteral("START"), 0.36, WithAlpha(TEXT, 0.9), 0, -0.50);
      break;
    case K_LS:
      stick(QColor(206, 208, 218), QString(), ink, true, 0.56);
      break;
    case K_RS:
      stick(QColor(242, 200, 44), QStringLiteral("C"), ink, true, 0.50);
      break;
    case K_DPAD:
      cross(grey, white, false, false);
      break;
    }
    break;

  case 1:  // Wii Classic Controller: clear round buttons, small letters
    switch (kind)
    {
    case K_A:
    case K_B:
    case K_X:
    case K_Y:
    {
      static const char* const letters[] = {"a", "b", "x", "y"};
      disc(0.80, QColor(238, 240, 246), false);
      painter.setPen(QPen(QColor(150, 154, 170), thin));
      painter.setBrush(Qt::NoBrush);
      painter.drawEllipse(c, 0.64 * s, 0.64 * s);
      label(QString::fromLatin1(letters[kind - K_A]), 0.92, ink, 0, -0.04);
      break;
    }
    case K_Z:  // a shoulder button, like R on the Classic Controller Pro
      box(0.92, 0.42, 0.20, 0.42, 0.20, 0.20, QColor(238, 240, 246), false);
      label(QStringLiteral("R"), 0.62, ink);
      break;
    case K_L:
      box(0.92, 0.50, 0.50, 0.20, 0.20, 0.20, QColor(76, 79, 94), true);
      label(QStringLiteral("ZL"), 0.58, white);
      break;
    case K_R:
      box(0.92, 0.50, 0.20, 0.50, 0.20, 0.20, QColor(76, 79, 94), true);
      label(QStringLiteral("ZR"), 0.58, white);
      break;
    case K_START:
      disc(0.52, QColor(238, 240, 246), false);
      label(QStringLiteral("+"), 0.84, ink, 0, -0.03);
      break;
    case K_LS:
      stick(QColor(238, 240, 246), QStringLiteral("L"), ink, false, 0.62);
      break;
    case K_RS:
      stick(QColor(238, 240, 246), QStringLiteral("R"), ink, false, 0.62);
      break;
    case K_DPAD:
      cross(QColor(76, 79, 94), white, true, false);
      break;
    }
    break;

  case 2:  // Xbox: dark buttons, coloured letters
    switch (kind)
    {
    case K_A:
    case K_B:
    case K_X:
    case K_Y:
    {
      static const char* const letters[] = {"A", "B", "X", "Y"};
      static const QColor colours[] = {QColor(118, 204, 66), QColor(240, 78, 66), QColor(66, 146, 244),
                                       QColor(246, 196, 46)};
      disc(0.86, darker, true);
      label(QString::fromLatin1(letters[kind - K_A]), 1.0, colours[kind - K_A]);
      break;
    }
    case K_Z:
      box(0.96, 0.42, 0.22, 0.42, 0.20, 0.20, dark, true);
      label(QStringLiteral("RB"), 0.56, white);
      break;
    case K_L:
      box(0.70, 0.80, 0.60, 0.30, 0.22, 0.22, dark, true);
      label(QStringLiteral("LT"), 0.60, white);
      break;
    case K_R:
      box(0.70, 0.80, 0.30, 0.60, 0.22, 0.22, dark, true);
      label(QStringLiteral("RT"), 0.60, white);
      break;
    case K_START:
      disc(0.56, darker, true);
      menu_lines(white);
      break;
    case K_LS:
      stick(darker, QStringLiteral("L"), white, false, 0.66);
      break;
    case K_RS:
      stick(darker, QStringLiteral("R"), white, false, 0.66);
      break;
    case K_DPAD:
      cross(dark, white, true, false);
      break;
    }
    break;

  case 3:  // PlayStation: dark buttons, the four shapes
    switch (kind)
    {
    case K_A:
    case K_B:
    case K_X:
    case K_Y:
    {
      disc(0.86, darker, true);
      const qreal w = std::max<qreal>(1.5, s * 0.13);
      painter.setBrush(Qt::NoBrush);
      if (kind == K_A)
      {
        painter.setPen(QPen(QColor(124, 164, 246), w, Qt::SolidLine, Qt::RoundCap));
        painter.drawLine(at(-0.34, -0.34), at(0.34, 0.34));
        painter.drawLine(at(-0.34, 0.34), at(0.34, -0.34));
      }
      else if (kind == K_B)
      {
        painter.setPen(QPen(QColor(244, 104, 110), w));
        painter.drawEllipse(c, 0.42 * s, 0.42 * s);
      }
      else if (kind == K_X)
      {
        painter.setPen(QPen(QColor(226, 136, 208), w, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter.drawRect(QRectF(at(-0.36, -0.36), at(0.36, 0.36)));
      }
      else
      {
        painter.setPen(QPen(QColor(72, 206, 176), w, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter.drawPolygon(QPolygonF({at(0, -0.46), at(0.44, 0.30), at(-0.44, 0.30)}));
      }
      break;
    }
    case K_Z:
      box(0.96, 0.42, 0.22, 0.42, 0.20, 0.20, dark, true);
      label(QStringLiteral("R1"), 0.56, white);
      break;
    case K_L:
      box(0.70, 0.80, 0.60, 0.30, 0.22, 0.22, dark, true);
      label(QStringLiteral("L2"), 0.60, white);
      break;
    case K_R:
      box(0.70, 0.80, 0.30, 0.60, 0.22, 0.22, dark, true);
      label(QStringLiteral("R2"), 0.60, white);
      break;
    case K_START:
      box(0.34, 0.60, 0.30, 0.30, 0.30, 0.30, darker, true);
      menu_lines(white);
      break;
    case K_LS:
      stick(darker, QStringLiteral("L"), white, false, 0.66);
      break;
    case K_RS:
      stick(darker, QStringLiteral("R"), white, false, 0.66);
      break;
    case K_DPAD:
      cross(dark, white, true, true);
      break;
    }
    break;
  }
  painter.restore();
  return true;
}
