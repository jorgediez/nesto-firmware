#include <doctest/doctest.h>

#include <memory>

#include "room/Carousel.hpp"

using nesto::Image;
using nesto::Millis;
using nesto::room::Carousel;

namespace {

std::shared_ptr<const Image> picture() {
  auto image = std::make_shared<Image>();
  image->width = image->height = 1;
  image->pixels = {0xFF000000u};
  return image;
}

bool showing(const Carousel& c) { return c.shown() != nullptr; }

// Enabled at 15 s a picture, connected, in standby from `now`.
Carousel standing_by(Millis now = 1000) {
  Carousel c;
  c.configure(true, 15);
  c.set_connected(true);
  c.set_standby(true, now);
  return c;
}

// Asks, and answers with picture `img_id`.
void serve(Carousel& c, std::uint32_t id, const char* img_id, Millis now) {
  REQUIRE(c.wants_request(now));
  c.request_sent(id, now);
  c.received(id, img_id, picture(), now);
}

}  // namespace

TEST_CASE("the carousel asks only when on, connected and in standby") {
  Carousel c;
  c.set_connected(true);
  c.set_standby(true, 0);
  CHECK_FALSE(c.wants_request(0));  // standby.mode isn't carousel
  c.configure(true, 15);
  CHECK(c.wants_request(0));
  c.set_connected(false);
  CHECK_FALSE(c.wants_request(0));
  c.set_connected(true);
  c.set_standby(false, 0);
  CHECK_FALSE(c.wants_request(0));
}

TEST_CASE("the first picture shows when it comes; the next is asked for before it's due") {
  Carousel c = standing_by(1000);
  CHECK_FALSE(showing(c));
  CHECK(c.after().empty());
  const unsigned before = c.version();
  serve(c, 7, "img-1", 1200);
  REQUIRE(showing(c));
  CHECK(c.shown_id() == "img-1");
  CHECK(c.version() != before);
  CHECK(c.after() == "img-1");
  // Shown at 1.2 s, due at 16.2 s, asked for 5 s before.
  CHECK_FALSE(c.wants_request(11199));
  CHECK(c.wants_request(11200));
  c.request_sent(8, 11200);
  CHECK_FALSE(c.wants_request(11300));  // one at a time
  c.received(8, "img-2", picture(), 11500);
  CHECK(c.shown_id() == "img-1");  // not yet due
  c.tick(16199);
  CHECK(c.shown_id() == "img-1");
  c.tick(16200);
  CHECK(c.shown_id() == "img-2");
  CHECK(c.after() == "img-2");
}

TEST_CASE("a picture that comes late shows at once") {
  Carousel c = standing_by(0);
  serve(c, 1, "img-1", 0);
  c.request_sent(2, 10000);
  c.tick(20000);
  CHECK(c.shown_id() == "img-1");  // nothing to move on to
  c.received(2, "img-2", picture(), 21000);
  CHECK(c.shown_id() == "img-2");
}

TEST_CASE("pictures move on only in standby, and standby starts on the next") {
  Carousel c = standing_by(0);
  serve(c, 1, "img-1", 0);
  c.request_sent(2, 10000);
  c.received(2, "img-2", picture(), 10000);
  c.set_standby(false, 12000);
  c.tick(40000);
  CHECK(c.shown_id() == "img-1");
  CHECK_FALSE(c.wants_request(40000));
  c.set_standby(true, 50000);
  CHECK(c.shown_id() == "img-2");
  CHECK_FALSE(c.wants_request(50000));  // due at 65 s
  CHECK(c.wants_request(60000));
}

TEST_CASE("no_images and unknown_type drop the pictures; the next try is a minute later") {
  for (const char* code : {"no_images", "unknown_type"}) {
    CAPTURE(code);
    Carousel c = standing_by(0);
    serve(c, 1, "img-1", 0);
    c.request_sent(2, 10000);
    c.failed(2, code, 10000);
    CHECK_FALSE(showing(c));
    CHECK(c.after().empty());
    CHECK_FALSE(c.wants_request(10000 + Carousel::kRetry - 1));
    CHECK(c.wants_request(10000 + Carousel::kRetry));
  }
}

TEST_CASE("another error keeps the picture shown") {
  Carousel c = standing_by(0);
  serve(c, 1, "img-1", 0);
  c.request_sent(2, 10000);
  c.failed(2, "internal", 10000);
  CHECK(c.shown_id() == "img-1");
  CHECK(c.after() == "img-1");
  CHECK_FALSE(c.wants_request(20000));
  CHECK(c.wants_request(10000 + Carousel::kRetry));
}

TEST_CASE("a picture that can't be shown is passed over") {
  Carousel c = standing_by(0);
  c.request_sent(1, 0);
  c.skipped(1, "img-1", 100);
  CHECK_FALSE(showing(c));
  CHECK(c.after() == "img-1");  // the next request asks past it
  CHECK_FALSE(c.wants_request(100 + Carousel::kSkipRetry - 1));
  CHECK(c.wants_request(100 + Carousel::kSkipRetry));
}

TEST_CASE("an unanswered request times out") {
  Carousel c = standing_by(0);
  c.request_sent(1, 0);
  c.tick(Carousel::kTimeout - 1);
  CHECK(c.waiting_for(1));
  c.tick(Carousel::kTimeout);
  CHECK_FALSE(c.waiting_for(1));
  c.received(1, "img-1", picture(), Carousel::kTimeout + 10);  // too late: ignored
  CHECK_FALSE(showing(c));
  CHECK(c.wants_request(Carousel::kTimeout + Carousel::kRetry));
}

TEST_CASE("answers to other requests, or after reconnecting, are ignored") {
  Carousel c = standing_by(0);
  c.request_sent(1, 0);
  c.received(2, "img-x", picture(), 10);
  CHECK_FALSE(showing(c));
  c.set_connected(false);
  c.set_connected(true);
  c.received(1, "img-1", picture(), 20);
  CHECK_FALSE(showing(c));
  CHECK(c.wants_request(20));  // asked again on the new connection
}

TEST_CASE("reconnecting asks again at once, without waiting out a failure") {
  Carousel c = standing_by(0);
  c.request_sent(1, 0);
  c.failed(1, "no_images", 0);
  CHECK_FALSE(c.wants_request(1000));
  c.set_connected(false);
  c.set_connected(true);
  CHECK(c.wants_request(1000));
}

TEST_CASE("turning the carousel off drops the pictures") {
  Carousel c = standing_by(0);
  serve(c, 1, "img-1", 0);
  const unsigned before = c.version();
  c.configure(false, 15);
  CHECK_FALSE(showing(c));
  CHECK(c.version() != before);
  CHECK_FALSE(c.wants_request(0));
}

TEST_CASE("pictures last at least 5 seconds") {
  Carousel c;
  c.configure(true, 1);
  c.set_connected(true);
  c.set_standby(true, 0);
  serve(c, 1, "img-1", 0);
  c.request_sent(2, 0);
  c.received(2, "img-2", picture(), 0);
  c.tick(4999);
  CHECK(c.shown_id() == "img-1");
  c.tick(5000);
  CHECK(c.shown_id() == "img-2");
}
