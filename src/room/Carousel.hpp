#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string>

#include "core/Image.hpp"
#include "core/Input.hpp"

namespace nesto::room {

/// The standby carousel (PROTOCOL.md section 15): which picture standby
/// shows, when to move on, and when to ask Home Assistant for the next one.
/// The panel asks for one picture at a time; it keeps two decoded, the one
/// shown and the next, about 800 KB at 320×320.
///
/// Pictures move on only in standby. Leaving standby keeps them, so standby
/// starts again on the next picture rather than on the clock. Without a
/// picture, standby shows the clock: before the first arrives, after
/// `no_images`, or when Home Assistant can't send any.
class Carousel {
 public:
  /// The next picture is asked for this long before it's due.
  static constexpr Millis kPrefetch = 5000;
  /// After a failure, the next attempt waits this long.
  static constexpr Millis kRetry = 60000;
  /// After a picture that couldn't be shown, the next is asked for after this.
  static constexpr Millis kSkipRetry = 5000;
  /// A request unanswered for this long has failed.
  static constexpr Millis kTimeout = 30000;
  /// The shortest time a picture is shown (PROTOCOL.md section 12).
  static constexpr unsigned kMinInterval = 5;

  /// `enabled`: standby.mode is "carousel". Turning it off drops the
  /// pictures.
  void configure(bool enabled, unsigned interval_s);
  bool enabled() const { return enabled_; }

  /// The display is in standby (lit or not).
  void set_standby(bool standby, Millis now);
  /// Home Assistant is connected and synchronised. A reconnection may be a
  /// newer Home Assistant: it's asked again at once.
  void set_connected(bool connected);

  /// Whether to ask for a picture now.
  bool wants_request(Millis now) const;
  /// The ID of the last picture received, for the request's `after`; empty
  /// to start from the beginning.
  const std::string& after() const { return after_; }
  /// The request `id` went out.
  void request_sent(std::uint32_t id, Millis now);
  /// Whether `id` is the request waiting for its answer.
  bool waiting_for(std::uint32_t id) const { return pending_ && *pending_ == id; }

  /// The answer to request `id`: picture `img_id`.
  void received(std::uint32_t id, const std::string& img_id, std::shared_ptr<const Image> image,
                Millis now);
  /// Picture `img_id` came but can't be shown: the next is asked for soon.
  void skipped(std::uint32_t id, const std::string& img_id, Millis now);
  /// Request `id` failed with error `code`. `no_images` and `unknown_type`
  /// (a Home Assistant without pictures) drop the pictures; anything else
  /// keeps the one shown. Either way, the next attempt is kRetry later.
  void failed(std::uint32_t id, const std::string& code, Millis now);

  /// Moves on to the next picture when it's due, and times out the request.
  void tick(Millis now);

  /// The picture standby shows; null for the clock.
  const std::shared_ptr<const Image>& shown() const { return shown_; }
  const std::string& shown_id() const { return shown_id_; }
  /// Changes whenever shown() does.
  unsigned version() const { return version_; }

 private:
  void show(std::shared_ptr<const Image> image, std::string id, Millis now);
  void drop();
  Millis interval() const { return static_cast<Millis>(interval_s_) * 1000; }

  bool enabled_ = false;
  unsigned interval_s_ = 15;
  bool standby_ = false;
  bool connected_ = false;
  std::optional<std::uint32_t> pending_;  // the request waiting for its answer
  Millis sent_at_ = 0;
  Millis retry_at_ = 0;  // no request before then
  std::string after_;
  std::shared_ptr<const Image> shown_;
  std::string shown_id_;
  std::shared_ptr<const Image> next_;
  std::string next_id_;
  Millis due_ = 0;  // when the next picture replaces the shown one
  unsigned version_ = 0;
};

}  // namespace nesto::room
