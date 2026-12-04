#include "api.hpp"
#include "qa.hpp"

#include <algorithm>
#include <charconv>
#include <condition_variable>
#include <csignal>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <iostream>
#include <mutex>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#if defined(__APPLE__)
#include <mach-o/dyld.h>
#endif

#include "mongoose.h"

namespace {

using namespace gui;
namespace fs = std::filesystem;
volatile std::sig_atomic_t running = 1;

void stop(int) { running = 0; }

struct Options {
    unsigned int port = 8080;
    fs::path data = fs::path(GUI_REPO_ROOT) / "demo-data";
    fs::path work = fs::path(GUI_REPO_ROOT) / "gui/runtime";
    fs::path frontend = fs::path(GUI_REPO_ROOT) / "gui/frontend/dist";
    fs::path algorithms;
    std::chrono::milliseconds timeout{10000};
    fs::path qaConfig;
    std::chrono::milliseconds qaTimeout = qaDefaultTimeout;
    bool publicDemo = false;
    bool containerListener = false;
};

void usage() {
    std::cout << "stock_gui [--port 8080] [--data-dir PATH] [--work-dir PATH] [--frontend-dir PATH]\n"
                 "          [--algorithm-dir PATH] [--algorithm-timeout-ms 10000]\n"
                 "          [--qa-env PATH] [--qa-timeout-ms 125000] [--public-demo] [--container-listener]\n";
}

unsigned int number(std::string_view value, unsigned int limit) {
    unsigned int result = 0;
    const auto end = value.data() + value.size();
    const auto parsed = std::from_chars(value.data(), end, result);
    if (parsed.ec != std::errc{} || parsed.ptr != end || result == 0 || result > limit) {
        throw std::invalid_argument("Invalid numeric option");
    }
    return result;
}

Options options(int argc, char** argv) {
    Options result;
    for (int index = 1; index < argc; ++index) {
        const std::string_view key = argv[index];
        if (key == "--public-demo") {
            result.publicDemo = true;
            continue;
        }
        if (key == "--container-listener") {
            result.containerListener = true;
            continue;
        }
        if (++index == argc) throw std::invalid_argument("An option is missing its value");
        const std::string value = argv[index];
        if (value.empty()) throw std::invalid_argument("Empty option value");
        if (key == "--port") result.port = number(value, 65535);
        else if (key == "--data-dir") result.data = fs::absolute(value);
        else if (key == "--work-dir") result.work = fs::absolute(value);
        else if (key == "--frontend-dir") result.frontend = fs::absolute(value);
        else if (key == "--algorithm-dir") result.algorithms = fs::absolute(value);
        else if (key == "--algorithm-timeout-ms") result.timeout = std::chrono::milliseconds(number(value, 60000));
        else if (key == "--qa-env") result.qaConfig = fs::absolute(value);
        else if (key == "--qa-timeout-ms") result.qaTimeout = std::chrono::milliseconds(number(value, 180000));
        else throw std::invalid_argument("Unknown command-line option");
    }
    return result;
}

fs::path executablePath(const char* invoked) {
#if defined(__APPLE__)
    std::vector<char> path(1024);
    auto size = static_cast<std::uint32_t>(path.size());
    if (_NSGetExecutablePath(path.data(), &size) != 0) {
        path.resize(size);
        if (_NSGetExecutablePath(path.data(), &size) != 0) {
            return fs::canonical(invoked);
        }
    }
    return fs::canonical(path.data());
#elif defined(__linux__)
    std::error_code error;
    const auto path = fs::canonical("/proc/self/exe", error);
    return error ? fs::canonical(invoked) : path;
#else
    return fs::canonical(invoked);
#endif
}

struct Pending {
    unsigned long id;
    Request request;
};

struct Complete {
    unsigned long id;
    Response reply;
};

class Workers {
public:
    explicit Workers(const Api& api) : api_(api) {
        try {
            for (int i = 0; i < 4; ++i) {
                threads_.emplace_back([this] { process(); });
            }
        } catch (...) {
            close();
            throw;
        }
    }

    ~Workers() { close(); }

    bool submit(Pending request) {
        const std::lock_guard<std::mutex> lock(mutex_);
        if (pending_.size() >= 32) {
            return false;
        }
        pending_.push_back(std::move(request));
        wake_.notify_one();
        return true;
    }

    std::vector<Complete> take() {
        const std::lock_guard<std::mutex> lock(mutex_);
        std::vector<Complete> result;
        result.swap(complete_);
        return result;
    }

private:
    void close() {
        {
            const std::lock_guard<std::mutex> lock(mutex_);
            stopping_ = true;
            pending_.clear();
        }
        wake_.notify_all();
        for (auto& thread : threads_) {
            thread.join();
        }
    }

    void process() {
        while (true) {
            std::unique_lock<std::mutex> lock(mutex_);
            wake_.wait(lock, [this] { return stopping_ || !pending_.empty(); });
            if (stopping_) return;
            auto request = std::move(pending_.front());
            pending_.pop_front();
            lock.unlock();

            auto reply = api_.handle(request.request);
            lock.lock();
            complete_.push_back({request.id, std::move(reply)});
        }
    }

    const Api& api_;
    std::mutex mutex_;
    std::condition_variable wake_;
    bool stopping_ = false;
    std::deque<Pending> pending_;
    std::vector<Complete> complete_;
    std::vector<std::thread> threads_;
};

std::string copy(mg_str value) {
    return value.len != 0 ? std::string(value.buf, value.len) : std::string{};
}

std::string header(mg_http_message& message, const char* name) {
    const auto value = mg_http_get_header(&message, name);
    return value != nullptr ? copy(*value) : std::string{};
}

bool localHost(const std::string& host) {
    const auto colon = host.find(':');
    const auto name = host.substr(0, colon);
    if (name != "127.0.0.1" && name != "localhost") return false;
    if (colon == std::string::npos) return true;
    try {
        (void) number(std::string_view(host).substr(colon + 1), 65535);
        return true;
    } catch (const std::invalid_argument&) {
        return false;
    }
}

void send(mg_connection& connection, const Response& response) {
    std::string headers = "Content-Type: application/json; charset=utf-8\r\nCache-Control: no-store\r\n"
                          "X-Content-Type-Options: nosniff\r\nConnection: close\r\n";
    if (!response.allow.empty()) {
        headers += "Allow: " + response.allow + "\r\n";
    }
    const auto payload = response.payload.dump();
    mg_http_reply(&connection, response.status, headers.c_str(), "%s", payload.c_str());
    connection.is_draining = 1;
}

class Server {
public:
    Server(const Api& api, fs::path frontend, bool publicDemo)
        : workers_(api), frontend_(fs::weakly_canonical(frontend)), publicDemo_(publicDemo) {}

    static void event(mg_connection* connection, int event, void* data) {
        if (event == MG_EV_HTTP_MSG && connection->data[0] == 0 && !connection->is_draining) {
            auto* server = static_cast<Server*>(connection->fn_data);
            try {
                server->receive(*connection, *static_cast<mg_http_message*>(data));
            } catch (const std::exception&) {
                send(*connection, failure(500, "INTERNAL_ERROR", "后端无法完成此请求"));
            }
        }
    }

    void complete(mg_mgr& manager) {
        for (const auto& response : workers_.take()) {
            auto* connection = manager.conns;
            while (connection != nullptr && connection->id != response.id) {
                connection = connection->next;
            }
            if (connection != nullptr) {
                send(*connection, response.reply);
            }
        }
    }

private:
    void receive(mg_connection& connection, mg_http_message& message) {
        const auto host = header(message, "Host");
        if (!localHost(host)) {
            send(connection, failure(403, "INVALID_HOST", "此服务仅供本机访问"));
            return;
        }
        const auto path = copy(message.uri);
        const auto method = copy(message.method);
        if (path != "/api" && path.rfind("/api/", 0) != 0) {
            staticFile(connection, message, path, method);
            return;
        }

        if (method == "GET" && path == "/api/health") {
            send(connection, success({{"status", "ok"}}));
            return;
        }
        const bool graphExperiment = method == "POST" && (path == "/api/graph/recognize" || path == "/api/graph/extract");
        if (publicDemo_ && ((method != "GET" && !graphExperiment) || path == "/api/parallel/evidence")) {
            send(connection, failure(403, "DEMO_UNAVAILABLE", "公开演示未开放此操作"));
            return;
        }
        const auto origin = header(message, "Origin");
        const auto fetchSite = header(message, "Sec-Fetch-Site");
        if (method != "GET" && ((!origin.empty() && origin != "http://" + host) || fetchSite == "cross-site")) {
            send(connection, failure(403, "INVALID_ORIGIN", "写操作仅接受同源请求"));
            return;
        }
        if (message.body.len > 8192 || message.query.len > 4096 || path.size() > 1024) {
            send(connection, failure(413, "REQUEST_TOO_LARGE", "请求超过大小限制"));
            return;
        }

        // API replies close the connection so pipelined messages cannot overtake this request.
        connection.data[0] = 1;
        if (!workers_.submit({connection.id, {method, path, copy(message.query), copy(message.body)}})) {
            send(connection, failure(503, "SERVER_BUSY", "处理队列已满，请稍后重试"));
        }
    }

    void staticFile(mg_connection& connection, mg_http_message& message, const std::string& path,
                    const std::string& method) const {
        if (method != "GET" && method != "HEAD") {
            mg_http_reply(&connection, 405, "Allow: GET, HEAD\r\n", "Method not allowed\n");
            return;
        }
        if (path.empty() || path.front() != '/' || path.find_first_of("%\\") != std::string::npos) {
            mg_http_reply(&connection, 400, nullptr, "Invalid path\n");
            return;
        }
        const fs::path relative(path.substr(1));
        for (const auto& segment : relative) {
            if (!segment.empty() && segment.native().front() == '.') {
                mg_http_reply(&connection, 404, nullptr, "Not found\n");
                return;
            }
        }
        auto file = fs::weakly_canonical(frontend_ / relative);
        if (!fs::is_regular_file(file) && !relative.has_extension()) {
            file = fs::weakly_canonical(frontend_ / "index.html");
        }
        const bool inside = std::mismatch(frontend_.begin(), frontend_.end(), file.begin(), file.end()).first ==
                            frontend_.end();
        if (!inside || !fs::is_regular_file(file)) {
            mg_http_reply(&connection, 404, nullptr, "Frontend file not found\n");
            return;
        }
        mg_http_serve_opts opts{};
        opts.extra_headers = "X-Content-Type-Options: nosniff\r\n";
        mg_http_serve_file(&connection, &message, file.c_str(), &opts);
    }

    Workers workers_;
    fs::path frontend_;
    bool publicDemo_;
};

}  // namespace

int main(int argc, char** argv) {
    if (argc == 2 && std::string_view(argv[1]) == "--help") {
        usage();
        return 0;
    }
    try {
        auto config = options(argc, argv);
        const auto binaryDirectory = executablePath(argv[0]).parent_path();
        if (config.algorithms.empty()) config.algorithms = binaryDirectory;
        const auto qa = config.publicDemo ? QaSettings{QaConfigStatus::missing, config.qaTimeout, {}}
                                          : loadQaSettings(GUI_REPO_ROOT, config.qaConfig, config.qaTimeout);
        const Api api(config.data, config.work,
                      AlgorithmExecutor(binaryDirectory / "gui_algorithm_launch", config.algorithms, config.timeout), qa);
        Server server(api, config.frontend, config.publicDemo);
        std::signal(SIGINT, stop);
        std::signal(SIGTERM, stop);
        mg_log_set(MG_LL_ERROR);
        mg_mgr manager;
        mg_mgr_init(&manager);
        // Container deployments use a private Docker network without a published port.
        const auto bindAddress = config.publicDemo || config.containerListener ? "0.0.0.0" : "127.0.0.1";
        const std::string url = std::string("http://") + bindAddress + ':' + std::to_string(config.port);
        if (mg_http_listen(&manager, url.c_str(), Server::event, &server) == nullptr) {
            mg_mgr_free(&manager);
            throw std::runtime_error("Cannot listen on " + url);
        }
        std::cout << "Stock Analytics listening on " << url << std::endl;
        while (running != 0) {
            mg_mgr_poll(&manager, 15);
            server.complete(manager);
        }
        mg_mgr_free(&manager);
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
