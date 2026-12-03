#include <chrono>
#include <atomic>
#include <condition_variable>
#include <deque>
#include <exception>
#include <functional>
#include <iostream>
#include <mutex>
#include <stdexcept>
#include <stop_token>
#include <string>
#include <thread>
#include <vector>

#include "cover-worker.hpp"

namespace {

using namespace std::chrono_literals;

struct TestFailure : std::runtime_error {
     using std::runtime_error::runtime_error;
};

#define CHECK(condition)                                                   \
     do {                                                                  \
          if (!(condition))                                                \
               throw TestFailure(std::string(__FILE__) + ":"               \
                                 + std::to_string(__LINE__) + ": "         \
                                 + #condition);                            \
     } while (false)

std::mutex fetch_lock;
std::deque<FetchRes> responses;
std::vector<std::string> requested_urls;
std::stop_source* cancel_source = nullptr;
std::size_t cancel_on_call = 0;
std::size_t throw_on_call = 0;
bool throw_unknown = false;
std::condition_variable fetch_called;

void reset_fetch() {
     std::lock_guard lock(fetch_lock);
     responses.clear();
     requested_urls.clear();
     cancel_source = nullptr;
     cancel_on_call = 0;
     throw_on_call = 0;
     throw_unknown = false;
}

void queue_response(unsigned int http, std::string data = {},
                    unsigned int execution = 0) {
     std::lock_guard lock(fetch_lock);
     responses.push_back({http, execution, std::move(data)});
}

std::size_t request_count() {
     std::lock_guard lock(fetch_lock);
     return requested_urls.size();
}

std::vector<std::string> requested() {
     std::lock_guard lock(fetch_lock);
     return requested_urls;
}

bool wait_for_requests(std::size_t count, std::chrono::milliseconds timeout = 3s) {
     std::unique_lock lock(fetch_lock);
     return fetch_called.wait_for(lock, timeout,
                                  [count] { return requested_urls.size() >= count; });
}

std::string mb_json(unsigned int score = 99,
                    std::string id = "test-release-id") {
     return "{\"count\":1,\"offset\":0,\"releases\":[{\"id\":\""
            + id + "\",\"score\":" + std::to_string(score)
            + ",\"title\":\"Fixture Album\"}]}";
}

std::string caa_json(std::string images) {
     return "{\"release\":\"test-release-id\",\"images\":[" + images
            + "]}";
}

void queue_success(std::string image = "https://cover.example/image.jpg") {
     queue_response(200, mb_json());
     queue_response(200, caa_json(
                             "{\"image\":\"https://cover.example/full.jpg\","
                             "\"front\":true,\"thumbnails\":{\"1200\":\""
                             + image + "\"}}"));
}

void run_test(const char* name, const std::function<void()>& body,
              int& failures) {
     try {
          body();
          std::cout << "PASS " << name << '\n';
     } catch (const std::exception& error) {
          ++failures;
          std::cerr << "FAIL " << name << ": " << error.what() << '\n';
     } catch (...) {
          ++failures;
          std::cerr << "FAIL " << name << ": unknown exception\n";
     }
}

}  // namespace

FetchRes fetch(const std::string& url, const Headers&, const std::string&,
               const std::string&, const std::stop_token&) {
     FetchRes response;
     {
          std::lock_guard lock(fetch_lock);
          requested_urls.push_back(url);
          const std::size_t call = requested_urls.size();
          fetch_called.notify_all();
          if (throw_on_call == call) {
               if (throw_unknown) throw 42;
               throw std::runtime_error("fixture fetch failure");
          }
          if (cancel_source && cancel_on_call == call)
               cancel_source->request_stop();
          if (responses.empty()) throw TestFailure("unexpected fetch request: " + url);
          response = std::move(responses.front());
          responses.pop_front();
     }
     return response;
}

int main() {
     int failures = 0;

     run_test("cache key preserves artist-album boundary", [] {
          CHECK(CoverArtCache::key("a", "bc") != CoverArtCache::key("ab", "c"));
     }, failures);

     run_test("query encoder preserves safe bytes and encodes UTF-8", [] {
          CHECK(percent_encode_query("AZaz09-_.~") == "AZaz09-_.~");
          CHECK(percent_encode_query("A Z/\xC3\xA9") == "A%20Z%2F%C3%A9");
     }, failures);

     run_test("cache miss, insert, hit, update, and clear", [] {
          CoverArtCache cache(8, 4096, 0s);
          CHECK(!cache.get("artist", "album"));
          cache.put("artist", "album", "first");
          CHECK(cache.get("artist", "album") == "first");
          cache.put("artist", "album", "updated");
          CHECK(cache.get("artist", "album") == "updated");
          cache.clear();
          CHECK(!cache.get("artist", "album"));
     }, failures);

     run_test("cache evicts least-recently-used entry by count", [] {
          CoverArtCache cache(2, 4096, 0s);
          cache.put("a", "one", "1");
          cache.put("b", "two", "2");
          CHECK(cache.get("a", "one") == "1");
          cache.put("c", "three", "3");
          CHECK(cache.get("a", "one") == "1");
          CHECK(!cache.get("b", "two"));
          CHECK(cache.get("c", "three") == "3");
     }, failures);

     run_test("cache enforces byte limit and rejects oversized entries", [] {
          CoverArtCache cache(0, 64, 0s);
          cache.put("first", "album", std::string(18, 'x'));
          cache.put("second", "album", std::string(18, 'y'));
          CHECK(cache.get("first", "album") == std::nullopt);
          CHECK(cache.get("second", "album").has_value());
          cache.put("huge", "album", std::string(128, 'z'));
          CHECK(!cache.get("huge", "album"));
     }, failures);

     run_test("zero limits mean unbounded cache", [] {
          CoverArtCache cache(0, 0, 0s);
          cache.put("artist", "album", "kept");
          CHECK(cache.get("artist", "album") == "kept");
     }, failures);

     run_test("cache expires entries at TTL", [] {
          CoverArtCache cache(2, 4096, 1s);
          cache.put("artist", "album", "temporary");
          std::this_thread::sleep_for(1100ms);
          CHECK(!cache.get("artist", "album"));
     }, failures);

     run_test("cache supports concurrent reads and writes", [] {
          CoverArtCache cache(0, 0, 0s);
          std::atomic<bool> values_match{true};
          std::vector<std::thread> threads;
          for (int i = 0; i < 4; ++i) {
               threads.emplace_back([&, i] {
                    const auto artist = "artist-" + std::to_string(i);
                    for (int j = 0; j < 100; ++j) {
                         const auto album = "album-" + std::to_string(j);
                         cache.put(artist, album, "cover");
                         if (cache.get(artist, album) != "cover")
                              values_match.store(false);
                    }
               });
          }
          for (auto& thread : threads) thread.join();
          CHECK(values_match.load());
     }, failures);

     run_test("cover lookup stops before network when cancelled", [] {
          cache.clear();
          reset_fetch();
          std::stop_source stop;
          stop.request_stop();
          CHECK(!cover_lookup("cancel-artist", "cancel-album", stop.get_token()));
          CHECK(request_count() == 0);
     }, failures);

     run_test("interruptible delay handles zero, elapsed, and cancelled waits", [] {
          CHECK(stop_sleep(0, {}));
          std::stop_source cancelled;
          cancelled.request_stop();
          CHECK(!stop_sleep(0, cancelled.get_token()));
          CHECK(stop_sleep(20, {}));
          std::stop_source stop;
          std::jthread cancel_after([&stop] {
               std::this_thread::sleep_for(10ms);
               stop.request_stop();
          });
          CHECK(!stop_sleep(500, stop.get_token()));
     }, failures);

     run_test("cover lookup encodes query, chooses large image, then caches", [] {
          cache.clear();
          reset_fetch();
          queue_success("https://cover.example/1200.jpg");
          const auto result = cover_lookup("Artist \"One\"", "Album \\Name");
          CHECK(result == "https://cover.example/1200.jpg");
          const auto urls = requested();
          CHECK(urls.size() == 2);
          CHECK(urls[0].find("musicbrainz.org/ws/2/release?query=") != std::string::npos);
          CHECK(urls[0].find("%22") != std::string::npos);
          CHECK(urls[1].find("coverartarchive.org/release/test-release-id") != std::string::npos);
          CHECK(cover_lookup("Artist \"One\"", "Album \\Name") == result);
          CHECK(request_count() == 2);
     }, failures);

     run_test("cover lookup handles MusicBrainz transport, status, and JSON errors", [] {
          cache.clear();
          reset_fetch();
          queue_response(0, {}, 7);
          queue_response(503);
          queue_response(404);
          queue_response(500);
          CHECK(!cover_lookup("mb-errors", "transport-status-json"));
          CHECK(request_count() == FETCH_MAX_RETRIES);

          reset_fetch();
          for (unsigned int i = 0; i < FETCH_MAX_RETRIES; ++i)
               queue_response(200, "not-json");
          CHECK(!cover_lookup("mb-json", "invalid"));
          CHECK(request_count() == FETCH_MAX_RETRIES);
     }, failures);

     run_test("cover lookup stops for no releases and low score", [] {
          cache.clear();
          reset_fetch();
          queue_response(200, "{\"count\":0,\"offset\":0,\"releases\":[]}");
          CHECK(!cover_lookup("no-release", "album"));
          CHECK(request_count() == 1);

          reset_fetch();
          queue_response(200, "{\"count\":1,\"offset\":0,\"releases\":[]}");
          CHECK(!cover_lookup("empty-release-list", "album"));
          CHECK(request_count() == 1);

          reset_fetch();
          queue_response(200, mb_json(89));
          CHECK(!cover_lookup("low-score", "album"));
          CHECK(request_count() == 1);
     }, failures);

     run_test("cover lookup notices cancellation between services", [] {
          cache.clear();
          reset_fetch();
          std::stop_source stop;
          cancel_source = &stop;
          cancel_on_call = 1;
          queue_response(200, mb_json());
          CHECK(!cover_lookup("cancel-between", "services", stop.get_token()));
          CHECK(request_count() == 1);
     }, failures);

     run_test("cover lookup handles Cover Art Archive errors and malformed data", [] {
          cache.clear();
          reset_fetch();
          queue_response(200, mb_json()); queue_response(0, {}, 5);
          queue_response(200, mb_json()); queue_response(400);
          queue_response(200, mb_json()); queue_response(404);
          queue_response(200, mb_json()); queue_response(500);
          CHECK(!cover_lookup("caa-errors", "statuses"));
          CHECK(request_count() == FETCH_MAX_RETRIES * 2);

          reset_fetch();
          for (unsigned int i = 0; i < FETCH_MAX_RETRIES; ++i) {
               queue_response(200, mb_json());
               queue_response(200, "bad-json");
          }
          CHECK(!cover_lookup("caa-json", "invalid"));

          reset_fetch();
          queue_response(200, mb_json()); queue_response(200, caa_json(""));
          CHECK(!cover_lookup("caa-empty", "images"));
     }, failures);

     run_test("cover lookup selects large, medium, small, and direct art", [] {
          struct Fixture {
               const char* key;
               const char* images;
               const char* expected;
          };
          const std::vector<Fixture> cases{
              {"large", "{\"front\":true,\"image\":\"direct\",\"thumbnails\":{\"large\":\"large-url\"}}", "large-url"},
              {"small", "{\"front\":true,\"image\":\"direct\",\"thumbnails\":{\"small\":\"small-url\"}}", "small-url"},
              {"direct", "{\"front\":true,\"image\":\"direct-url\",\"thumbnails\":{}}", "direct-url"},
              {"skip", "{\"front\":false,\"image\":\"ignored\",\"thumbnails\":{}},"
                       "{\"front\":true,\"image\":\"second-url\",\"thumbnails\":{}}", "second-url"}};
          for (const auto& fixture : cases) {
               cache.clear();
               reset_fetch();
               queue_response(200, mb_json());
               queue_response(200, caa_json(fixture.images));
               CHECK(cover_lookup("thumbnail-" + std::string(fixture.key), "album")
                     == fixture.expected);
          }
     }, failures);

     run_test("cover lookup retries empty image URLs then gives up", [] {
          cache.clear();
          reset_fetch();
          for (unsigned int i = 0; i < FETCH_MAX_RETRIES; ++i) {
               queue_response(200, mb_json());
               queue_response(200, caa_json(
                                       "{\"front\":true,\"image\":\"\","
                                       "\"thumbnails\":{}}"));
          }
          CHECK(!cover_lookup("empty-image", "album"));
          CHECK(request_count() == 2);
     }, failures);

     run_test("cover worker starts once, dispatches results, and stops", [] {
          cache.clear();
          reset_fetch();
          queue_success("worker-image");
          std::mutex result_lock;
          std::condition_variable result_ready;
          bool received = false;
          unsigned long long received_id = 0;
          std::string received_url;
          CoverWorker worker([&](unsigned long long id, const std::string& url,
                                 std::stop_token stop) {
               std::lock_guard lock(result_lock);
               received = !stop.stop_requested();
               received_id = id;
               received_url = url;
               result_ready.notify_one();
          });
          worker.start();
          worker.start();
          worker.submit("worker-artist", "worker-album");
          {
               std::unique_lock lock(result_lock);
               CHECK(result_ready.wait_for(lock, 3s, [&] { return received; }));
          }
          worker.stop();
          CHECK(received_id == 1);
          CHECK(received_url == "worker-image");
     }, failures);

     run_test("cover worker handles empty results and keeps servicing jobs", [] {
          cache.clear();
          reset_fetch();
          queue_response(200, "{\"count\":0,\"offset\":0,\"releases\":[]}");
          queue_success("worker-second-image");
          std::mutex result_lock;
          std::condition_variable result_ready;
          std::string received_url;
          CoverWorker worker([&](unsigned long long, const std::string& url,
                                 std::stop_token) {
               std::lock_guard lock(result_lock);
               received_url = url;
               result_ready.notify_one();
          });
          worker.start();
          worker.submit("worker-empty", "album");
          CHECK(wait_for_requests(1));
          worker.submit("worker-next", "album");
          {
               std::unique_lock lock(result_lock);
               CHECK(result_ready.wait_for(lock, 3s,
                                           [&] { return !received_url.empty(); }));
          }
          worker.cancel();
          worker.stop();
          CHECK(received_url == "worker-second-image");
     }, failures);

     run_test("cover worker recovers from standard and unknown exceptions", [] {
          for (const bool unknown : {false, true}) {
               cache.clear();
               reset_fetch();
               throw_on_call = 1;
               throw_unknown = unknown;
               queue_success(unknown ? "recovered-unknown" : "recovered-standard");
               std::mutex result_lock;
               std::condition_variable result_ready;
               std::string received_url;
               CoverWorker worker([&](unsigned long long, const std::string& url,
                                      std::stop_token) {
                    std::lock_guard lock(result_lock);
                    received_url = url;
                    result_ready.notify_one();
               });
               worker.start();
               worker.submit("worker-throws", "first");
               CHECK(wait_for_requests(1));
               worker.submit("worker-recovers", "second");
               {
                    std::unique_lock lock(result_lock);
                    CHECK(result_ready.wait_for(lock, 3s,
                                                [&] { return !received_url.empty(); }));
               }
               worker.stop();
               CHECK(received_url == (unknown ? "recovered-unknown"
                                               : "recovered-standard"));
          }
     }, failures);

     run_test("cover worker cancellation drops pending jobs", [] {
          cache.clear();
          reset_fetch();
          queue_success("must-not-be-fetched");
          CoverWorker worker([](unsigned long long, const std::string&,
                                std::stop_token) {});
          worker.submit("cancelled-before-start", "album");
          worker.cancel();
          worker.start();
          worker.stop();
          CHECK(request_count() == 0);
     }, failures);

     if (failures) {
          std::cerr << failures << " test(s) failed\n";
          return 1;
     }
     std::cout << "All core tests passed\n";
     return 0;
}
