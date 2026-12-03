#include "fetch.hpp"

#include <chrono>
#include <iostream>
#include <stdexcept>
#include <string>
#include <thread>

namespace {

void require(bool condition, const char* message) {
     if (!condition) throw std::runtime_error(message);
}

void require_ok(const FetchRes& result, const char* context) {
     if (result.status_exe != 0 || result.status_http != 200)
          throw std::runtime_error(std::string(context) + " failed: HTTP "
                                   + std::to_string(result.status_http)
                                   + ", executor "
                                   + std::to_string(result.status_exe));
}

}  // namespace

int main(int argc, char** argv) {
     try {
          require(argc == 2, "pass fixture base URL");
          const std::string base = argv[1];

          const auto get = fetch(base + "/echo", {{"X-Test", "present"}});
          require_ok(get, "GET");
          require(get.data == "GET|present||", "GET response/header mismatch");

          const auto head = fetch(base + "/echo", {}, "HEAD");
          require_ok(head, "HEAD");
          require(head.data.empty(), "HEAD unexpectedly returned body");

          const auto post = fetch(base + "/echo", {{"Content-Type", "text/plain"}},
                                  "POST", "post-body");
          require_ok(post, "POST");
          require(post.data == "POST||text/plain|post-body",
                  "POST body/content type mismatch");

          const auto put = fetch(base + "/echo", {}, "PUT", "put-body");
          require_ok(put, "PUT");
          require(put.data == "PUT||application/x-www-form-urlencoded|put-body",
                  "PUT body/default content type mismatch");

          const auto patch = fetch(base + "/echo", {}, "PATCH");
          require_ok(patch, "PATCH");
          require(patch.data == "PATCH|||", "custom method mismatch");

          const auto redirect = fetch(base + "/redirect");
          require_ok(redirect, "redirect");
          require(redirect.data == "GET|||", "redirect response mismatch");

          const auto missing = fetch(base + "/missing");
          require(missing.status_exe == 0 && missing.status_http == 404,
                  "404 status was not preserved");
          require(missing.data == "missing", "404 response body mismatch");

          std::stop_source already_stopped;
          already_stopped.request_stop();
          const auto cancelled = fetch(base + "/echo", {}, "GET", "",
                                       already_stopped.get_token());
          require(cancelled.status_exe != 0,
                  "pre-cancelled request unexpectedly proceeded");

          std::stop_source stop_during_request;
          std::jthread cancel_later([&] {
               std::this_thread::sleep_for(std::chrono::milliseconds(50));
               stop_during_request.request_stop();
          });
          const auto interrupted = fetch(base + "/slow", {}, "GET", "",
                                         stop_during_request.get_token());
          cancel_later.join();
          require(interrupted.status_exe != 0,
                  "in-flight cancellation was not reported");

          const auto oversized = fetch(base + "/large");
          require(oversized.status_exe != 0,
                  "oversized response was not rejected");

          std::cout << "HTTP transport checks passed\n";
          return 0;
     } catch (const std::exception& error) {
          std::cerr << "HTTP transport test failed: " << error.what() << '\n';
          return 1;
     }
}
