#include <algorithm>
#include <fstream>
#include <iostream>
#include <memory>
#include <mutex>
#include "httplib.h"
#include "json.hpp"
#include "schedulers.h"
using json = nlohmann::json;

#if __has_include(<filesystem>)
#include <filesystem>
namespace fs = std::filesystem;
#else
#include <cerrno>
#include <cstdio>
#include <direct.h>
#include <system_error>
namespace fs {
inline bool create_directories(const char* path) {
    if (_mkdir(path) == 0) return true;
    return errno == EEXIST;
}
inline void rename(const char* from, const char* to, std::error_code& ec) {
    if (std::rename(from, to) != 0)
        ec = std::error_code(errno, std::generic_category());
    else
        ec.clear();
}
inline bool remove(const char* path) { return std::remove(path) == 0; }
}
#endif

static std::vector<Task> tasks;
static int nextId = 1, nextDone = 1;
static std::string algorithm = "heap";
static std::mutex lock;          // the HTTP server is multithreaded
static const std::vector<std::string> ALGOS = {"unsorted", "list", "heap"};

std::unique_ptr<Scheduler> makeScheduler(const std::string& name) {
    if (name == "unsorted") return std::make_unique<UnsortedScheduler>();
    if (name == "list") return std::make_unique<SortedListScheduler>();
    return std::make_unique<BinaryHeapScheduler>();
}

// ---------- storage ----------
json toJson(const Task& t) {
    return {{"id", t.id}, {"title", t.title}, {"description", t.description},
            {"priority", t.priority}, {"arrivalSequence", t.arrivalSequence},
            {"status", t.status}, {"completedOrder", t.completedOrder}};
}
void save() {
    json j = {{"nextId", nextId}, {"nextDone", nextDone}, {"tasks", json::array()}};
    for (const Task& t : tasks) j["tasks"].push_back(toJson(t));
    std::ofstream("data/tasks.tmp") << j.dump(2);
    std::error_code ec;
    fs::rename("data/tasks.tmp", "data/tasks.json", ec);
    if (ec) {          // some Windows compilers cannot rename over an existing file
        fs::remove("data/tasks.json");
        fs::rename("data/tasks.tmp", "data/tasks.json");
    }
}
void load() {
    fs::create_directories("data");
    std::ifstream in("data/tasks.json");
    if (!in || in.peek() == EOF) return;               // missing or empty
    json j = json::parse(in);                          // corrupt file: stop, don't overwrite
    nextId = j.value("nextId", 1);
    nextDone = j.value("nextDone", 1);
    for (auto& o : j.value("tasks", json::array()))
        tasks.push_back({o.at("id"), o.at("title"), o.at("description"), o.at("priority"),
                         o.at("arrivalSequence"), o.at("status"), o.at("completedOrder")});
}

// ---------- scheduling ----------
std::unique_ptr<Scheduler> pendingScheduler() {
    auto s = makeScheduler(algorithm);
    for (const Task& t : tasks) if (t.status == "Pending") s->insertTask(t);
    return s;
}
std::vector<Task> drain(Scheduler& s) {                // tasks in execution order
    std::vector<Task> out;
    while (const Task* t = s.getNextTask()) { out.push_back(*t); s.removeNextTask(); }
    return out;
}

// ---------- tests ----------
int runTests() {
    int failed = 0;
    auto check = [&](bool ok, const std::string& what) {
        std::cout << (ok ? "PASS " : "FAIL ") << what << '\n';
        failed += !ok;
    };
    for (auto& name : ALGOS) {
        auto s = makeScheduler(name);
        check(!s->getNextTask(), name + ": empty queue");
        s->removeNextTask();
        int priorities[] = {2, 5, 3, 5, 1, 3};
        for (int i = 0; i < 6; ++i) { Task t; t.id = t.arrivalSequence = i + 1; t.priority = priorities[i]; s->insertTask(t); }
        std::vector<int> ids;
        for (auto& t : drain(*s)) ids.push_back(t.id);
        check(ids == std::vector<int>{2, 4, 3, 6, 1, 5}, name + ": priority + FIFO, execute all");
        Task one; one.id = 9; s->insertTask(one);
        check(drain(*s).size() == 1, name + ": single task");
    }
    return failed;
}

// ---------- API ----------
void reply(httplib::Response& res, const json& j, int status = 200) {
    res.status = status;
    res.set_content(j.dump(), "application/json");
}
json toArray(const std::vector<Task>& v) {
    json a = json::array();
    for (auto& t : v) a.push_back(toJson(t));
    return a;
}

int main(int argc, char** argv) {
    if (argc > 1 && std::string(argv[1]) == "--test") return runTests();
    try { load(); }
    catch (const std::exception& e) { std::cerr << "Cannot read data/tasks.json: " << e.what() << '\n'; return 1; }
    httplib::Server svr;
    if (!svr.set_mount_point("/", "./frontend")) { std::cerr << "Run from the TaskFlow folder.\n"; return 1; }
    using Req = const httplib::Request&;
    using Res = httplib::Response&;

    svr.Get("/api/tasks", [](Req, Res res) { std::lock_guard g(lock); reply(res, toArray(tasks)); });

    svr.Post("/api/tasks", [](Req req, Res res) {
        json b = json::parse(req.body, nullptr, false);
        if (!b.is_object() || !b.contains("title") || !b["title"].is_string() ||
            b["title"].get<std::string>().find_first_not_of(" \t\r\n") == std::string::npos)
            return reply(res, {{"error", "Title is required."}}, 400);
        if (!b.contains("priority") || !b["priority"].is_number_integer() || b["priority"] < 1 || b["priority"] > 5)
            return reply(res, {{"error", "Priority must be a whole number from 1 to 5."}}, 400);
        if (b.contains("description") && !b["description"].is_string())
            return reply(res, {{"error", "Description must be text."}}, 400);
        std::lock_guard g(lock);
        Task t{nextId, b["title"], b.value("description", ""), b["priority"], nextId};
        ++nextId;
        tasks.push_back(t);
        save();
        reply(res, toJson(t), 201);
    });

    svr.Delete(R"(/api/tasks/(\d{1,9}))", [](Req req, Res res) {
        std::lock_guard g(lock);
        int id = std::stoi(req.matches[1]);
        auto it = std::find_if(tasks.begin(), tasks.end(), [&](const Task& t) { return t.id == id; });
        if (it == tasks.end()) return reply(res, {{"error", "Task not found."}}, 404);
        if (it->status != "Pending") return reply(res, {{"error", "Only pending tasks can be deleted."}}, 409);
        tasks.erase(it);
        save();
        reply(res, {{"deleted", id}});
    });

    svr.Get("/api/scheduler/next", [](Req, Res res) {
        std::lock_guard g(lock);
        auto s = pendingScheduler();
        const Task* t = s->getNextTask();
        reply(res, {{"algorithm", algorithm}, {"task", t ? toJson(*t) : json(nullptr)}});
    });

    svr.Get("/api/scheduler/queue", [](Req, Res res) {
        std::lock_guard g(lock);
        auto s = pendingScheduler();
        json structure = toArray(s->getAllTasks());    // internal layout
        reply(res, {{"algorithm", algorithm}, {"structure", structure}, {"queue", toArray(drain(*s))}});
    });

    svr.Post("/api/scheduler/algorithm", [](Req req, Res res) {
        json b = json::parse(req.body, nullptr, false);
        std::string a = b.is_object() && b.contains("algorithm") && b["algorithm"].is_string() ? b["algorithm"] : "";
        if (std::find(ALGOS.begin(), ALGOS.end(), a) == ALGOS.end())
            return reply(res, {{"error", "Use unsorted, list or heap."}}, 400);
        std::lock_guard g(lock);
        algorithm = a;
        reply(res, {{"algorithm", a}});
    });

    svr.Post("/api/scheduler/execute", [](Req, Res res) {
        std::lock_guard g(lock);
        auto s = pendingScheduler();
        const Task* next = s->getNextTask();
        if (!next) return reply(res, {{"error", "No pending tasks to execute."}}, 404);
        int id = next->id;
        s->removeNextTask();
        for (Task& t : tasks) if (t.id == id) {
            t.status = "Completed";
            t.completedOrder = nextDone++;
            save();
            return reply(res, toJson(t));
        }
    });

    svr.Get("/api/dashboard", [](Req, Res res) {
        std::lock_guard g(lock);
        int pending = 0, critical = 0, dist[5] = {};
        for (auto& t : tasks) {
            pending += t.status == "Pending";
            critical += t.priority == 5 && t.status == "Pending";
            ++dist[t.priority - 1];
        }
        auto s = pendingScheduler();
        const Task* n = s->getNextTask();
        reply(res, {{"total", tasks.size()}, {"pending", pending}, {"completed", tasks.size() - pending},
            {"critical", critical}, {"distribution", std::vector<int>(dist, dist + 5)},
            {"algorithm", algorithm}, {"next", n ? toJson(*n) : json(nullptr)}});
    });

    std::cout << "TaskFlow running at http://localhost:8080\n";
    if (!svr.listen("127.0.0.1", 8080)) { std::cerr << "Port 8080 is unavailable.\n"; return 1; }
}
