#include "room/Carousel.hpp"

#include <algorithm>
#include <utility>

namespace nesto::room {

void Carousel::configure(bool enabled, unsigned interval_s) {
  interval_s_ = std::max(interval_s, kMinInterval);
  if (enabled == enabled_) return;
  enabled_ = enabled;
  if (!enabled_) {
    drop();
    pending_.reset();
    retry_at_ = 0;
  }
}

void Carousel::set_standby(bool standby, Millis now) {
  if (standby == standby_) return;
  standby_ = standby;
  if (!standby_) return;
  // Back in standby: on to the next picture, if there's one, for a change.
  if (next_) {
    show(std::move(next_), std::move(next_id_), now);
    next_.reset();
    next_id_.clear();
  } else {
    due_ = now + interval();
  }
}

void Carousel::set_connected(bool connected) {
  if (connected == connected_) return;
  connected_ = connected;
  pending_.reset();  // its answer won't come on another connection
  if (connected_) retry_at_ = 0;
}

bool Carousel::wants_request(Millis now) const {
  if (!enabled_ || !standby_ || !connected_ || pending_ || now < retry_at_) return false;
  if (!shown_) return true;
  return !next_ && now + kPrefetch >= due_;
}

void Carousel::request_sent(std::uint32_t id, Millis now) {
  pending_ = id;
  sent_at_ = now;
}

void Carousel::received(std::uint32_t id, const std::string& img_id,
                        std::shared_ptr<const Image> image, Millis now) {
  if (!waiting_for(id)) return;
  pending_.reset();
  after_ = img_id;
  if (!shown_) {
    show(std::move(image), img_id, now);
  } else {
    next_ = std::move(image);
    next_id_ = img_id;
    tick(now);  // late: due already
  }
}

void Carousel::skipped(std::uint32_t id, const std::string& img_id, Millis now) {
  if (!waiting_for(id)) return;
  pending_.reset();
  after_ = img_id;
  retry_at_ = now + kSkipRetry;
}

void Carousel::failed(std::uint32_t id, const std::string& code, Millis now) {
  if (!waiting_for(id)) return;
  pending_.reset();
  retry_at_ = now + kRetry;
  if (code == "no_images" || code == "unknown_type") {
    drop();
    after_.clear();  // when pictures come back, from the beginning
  }
}

void Carousel::tick(Millis now) {
  if (pending_ && now - sent_at_ >= kTimeout) {
    pending_.reset();
    retry_at_ = now + kRetry;
  }
  if (standby_ && next_ && now >= due_) {
    show(std::move(next_), std::move(next_id_), now);
    next_.reset();
    next_id_.clear();
  }
}

void Carousel::show(std::shared_ptr<const Image> image, std::string id, Millis now) {
  shown_ = std::move(image);
  shown_id_ = std::move(id);
  due_ = now + interval();
  ++version_;
}

void Carousel::drop() {
  next_.reset();
  next_id_.clear();
  if (!shown_) return;
  shown_.reset();
  shown_id_.clear();
  ++version_;
}

}  // namespace nesto::room
