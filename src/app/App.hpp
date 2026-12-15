#pragma once

#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "app/Fonts.hpp"
#include "core/PressGestures.hpp"
#include "hal/Hal.hpp"
#include "lvgl.h"
#include "net/Wifi.hpp"
#include "net/Wireless.hpp"
#include "protocol/Ota.hpp"
#include "protocol/PanelSession.hpp"
#include "room/AutoBrightness.hpp"
#include "room/Carousel.hpp"
#include "room/Controller.hpp"
#include "room/DisplayPower.hpp"
#include "room/Notifications.hpp"
#include "room/Sensors.hpp"
#include "room/Sound.hpp"
#include "room/StandbyClock.hpp"
#include "room/WifiSetup.hpp"

namespace nesto {

namespace net {
class MdnsResponder;
class Server;
}

class Ui;

struct AppOptions {
  std::uint16_t port = 6170;  // PROTOCOL.md section 2
  std::string state_dir;      // where the pairing key is kept
  std::string panel_id;       // empty: the network interface's MAC address
  bool mdns = true;           // announce the panel for Home Assistant's discovery
  // Holding the display in the first seconds exits with kHeldExit, for the
  // boot script to give the thermostat back to the stock software
  // (scripts/nesto-boot.sh).
  bool hold_for_stock = false;
  // A pretend Wi-Fi for Settings → Wi-Fi, where there's no connman (the
  // simulator).
  bool fake_wifi = false;
  // Where firmware updates go (PROTOCOL.md section 19): the program they
  // replace. Empty: no updates, as when not run by the boot script.
  std::string ota_target;
};

/// The exit code when the display was held as Nesto started.
constexpr int kHeldExit = 3;
/// The exit code after a firmware update was put in place: start the new one.
constexpr int kUpdatedExit = 4;
/// What run() returns when Home Assistant asked for a reboot: main reboots
/// the thermostat, once everything has stopped (the base handed back). The
/// simulator exits with it.
constexpr int kRebootExit = 5;

/// Ties the hardware, LVGL, the screens and the connection to Home Assistant
/// together, and runs the main loop.
class App : private protocol::SessionEvents {
 public:
  App(Hal& hal, AppOptions options);
  ~App() override;

  App(const App&) = delete;
  App& operator=(const App&) = delete;

  /// Starts the hardware, LVGL and the server. Returns false if any can't start.
  bool init();

  /// Runs until asked to quit. Returns the process exit code.
  int run();

 private:
  static void flush(lv_display_t* display, const lv_area_t* area, std::uint8_t* pixels);
  static std::uint32_t tick();

  void handle(const TimedInput& input);
  void handle(const std::vector<GestureEvent>& gestures);
  PressContext press_context() const;
  /// Applies the display's state changes to the hardware and, with `report`,
  /// tells Home Assistant.
  void apply_display(bool report = true);
  /// Moves the backlight along its fade, and darkens the screen once it's dark.
  void update_backlight();
  /// `brightness` as shown: scaled by the room's light with auto_brightness.
  int shown_brightness(int brightness) const;
  /// Glides the backlight to follow the room's light, between changes of state.
  void update_auto_brightness();
  /// Shows the standby clock, or the carousel's picture, once standby is lit
  /// and the fade is over, moves it on, and hides it otherwise.
  void update_clock();
  /// Moves the carousel on and asks Home Assistant for its next picture
  /// (PROTOCOL.md section 15).
  void update_carousel();
  /// The answer to an `image` request.
  void image_result(const protocol::Json& body);
  /// Home Assistant's `time` message (PROTOCOL.md section 16).
  void set_time(const protocol::Json& body);
  void load_time();
  void store_time() const;
  void send_display_state(room::DisplayState state, int brightness, const char* cause);
  /// With hold_for_stock: quits with kHeldExit once the display has been
  /// held long enough.
  void check_hold();
  /// A click, unless one just played.
  void click(Millis now);
  /// What the ring changes on screen, to click only when a turn changes it.
  std::string ring_view() const;
  /// Moves the beeper along the pattern playing, and repeats a critical
  /// notification's alert.
  void update_sound();
  /// Draws what changed: a notification screen while one is open, else the
  /// room's.
  void render();
  /// Home Assistant's `notify` request (PROTOCOL.md section 14).
  void notify(protocol::PanelSession& session, const protocol::Message& m);
  /// Moves joining a network on, passes the Wi-Fi's news to its screens,
  /// and scans again now and then while the list is open.
  void update_wifi();
  /// Sends an event to Home Assistant, if it's connected and synchronised.
  void send_event(const protocol::Json& event);
  /// Sends the base's readings when they're due (PROTOCOL.md section 17).
  void send_sensors();
  void load_display_config();
  void store_display_config() const;
  void update_status();
  void send_intent(const room::Intent& intent);
  void open_pairing();
  void forget_home_assistant();
  /// Technical info opened: everything gathered at once, and a ping for the
  /// round trip.
  void open_info();
  /// While it's open: the readings every few seconds, connman's view now and
  /// then, and a ping.
  void update_info();
  /// Gathers Technical info for the controller; with `network`, asks
  /// connman again too, which takes a moment.
  void gather_info(bool network);
  /// Pings Home Assistant, to time its pong.
  void ping(Millis now);
  /// Home Assistant's ota_* requests (PROTOCOL.md section 19).
  void handle_ota(protocol::PanelSession& session, const protocol::Message& m);
  /// What the Updating screen shows, while an update arrives or applies, or
  /// the panel restarts.
  room::RoomView update_view() const;
  bool updating() const;
  /// Home Assistant asked for a reboot, and its answer is on the way.
  bool rebooting() const { return reboot_at_ != 0; }
  /// Home Assistant's reboot request (PROTOCOL.md section 18).
  /// `show` (PROTOCOL.md section 13): wakes the display on an item.
  void handle_show(protocol::PanelSession& session, const protocol::Message& m);
  void handle_reboot(protocol::PanelSession& session, const protocol::Message& m);

  // protocol::SessionEvents
  void on_pairing_code(const std::string& code) override;
  void on_pairing_finished(bool paired) override;
  void on_authenticated(protocol::PanelSession& session) override;
  void on_ready(protocol::PanelSession& session) override;
  void on_unpaired() override;
  bool on_message(protocol::PanelSession& session, const protocol::Message& message) override;

  Hal& hal_;
  AppOptions options_;
  std::vector<std::uint32_t> framebuffer_;
  lv_display_t* display_ = nullptr;
  PressGestures gestures_;
  Fonts fonts_;
  std::unique_ptr<Ui> ui_;

  protocol::PanelInfo info_;
  std::unique_ptr<protocol::PairingState> pairing_;
  std::unique_ptr<net::Server> server_;
  std::unique_ptr<net::MdnsResponder> mdns_;
  std::string status_;
  Millis status_checked_ = 0;

  room::Controller controller_;
  room::Notifications notifications_;
  int notice_ticks_ = 0;  // ring ticks towards a click, on a notification screen
  unsigned rendered_notices_ = 0;  // notifications_.version() last drawn
  // Whose screen is drawn: the room's (with Settings), a notification's, or
  // Wi-Fi's.
  enum class Drawn { Room, Notices, Wifi, Update } drawn_ = Drawn::Room;
  std::unique_ptr<protocol::OtaReceiver> ota_;
  std::string update_drawn_;  // what the Updating screen last showed
  Millis quit_at_ = 0;        // after an update applied: exit then, its answer sent
  Millis reboot_at_ = 0;      // after a reboot request: stop then, its answer sent
  std::unique_ptr<net::WifiBackend> wifi_backend_;
  room::WifiSetup wifi_;
  unsigned wifi_seen_ = 0;      // wifi_backend_->version() last passed on
  unsigned rendered_wifi_ = 0;  // wifi_.version() last drawn
  Millis last_wifi_scan_ = 0;
  room::DisplayPower display_power_{0};
  bool display_active_ = true;  // as last applied: it starts active
  room::BacklightFade backlight_;
  room::AutoBrightness auto_brightness_;
  room::Sensors sensors_;
  room::SoundPlayer sound_;
  Millis last_click_ = 0;
  Millis last_alert_ = 0;      // a critical notification's last alert
  Millis identify_until_ = 0;  // identify pulses the backlight until then
  Millis hold_window_until_ = 0;  // with hold_for_stock: holding counts until then
  Millis held_since_ = 0;         // the display has been held since then, 0 if not
  int backlight_level_ = -1;  // what the hardware was last set to
  // How the last fade went, logged at its end: steps written, the longest
  // gap between them and the longest write.
  struct FadeStats {
    bool active = false;
    Millis started = 0;
    Millis last_step = 0;
    int steps = 0;
    Millis longest_gap = 0;
    Millis longest_write = 0;
  } fade_stats_;
  room::WallClock wall_clock_;
  std::string clock_drawn_;  // what the clock shows, to redraw only on a change
  room::Carousel carousel_;
  std::string picture_drawn_;  // the picture's version and the time over it, as drawn
  bool no_pictures_logged_ = false;  // once, until pictures come
  unsigned rendered_version_ = 0;
  std::map<std::uint32_t, std::string> intent_requests_;  // request id to item key

  // Technical info.
  std::string ha_version_;           // from Home Assistant's ha_info
  std::string integration_version_;
  std::optional<Millis> round_trip_;  // the last ping's, this session
  std::uint32_t ping_seq_ = 0;
  Millis ping_sent_ = 0;              // when the last ping went
  bool ping_pending_ = false;         // waiting for its pong
  Millis info_gathered_ = 0;
  Millis network_gathered_ = 0;
  std::vector<net::NetService> services_;  // connman's, as last asked
  std::uint32_t next_request_id_ = 1;

  bool quit_ = false;
  int exit_code_ = 0;
};

}  // namespace nesto
