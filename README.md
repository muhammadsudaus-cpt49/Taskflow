# TaskFlow: Intelligent Task Scheduling System
Smart Prioritization. Better Productivity.

A DSA course project that schedules tasks by priority (5 = Critical ... 1 = Very Low), FIFO for ties.
Objective: implement one priority scheduling policy with three data structures.

**Features:** dashboard, add/view/filter/delete tasks, switchable scheduler, history, JSON persistence.
**Technologies:** C++17, cpp-httplib, nlohmann/json, HTML/CSS/JavaScript, Chart.js (needs internet).

## Structure
    backend/schedulers.h   Task, comparison rule, three schedulers
    backend/main.cpp       storage, tests, REST API
    backend/third_party/   httplib.h, json.hpp
    frontend/index.html    complete UI
    data/  results/        created and filled while running

## Build and run (Windows)
Use 64-bit Windows 10 or later with a current C++17 toolchain that provides working
`std::thread` support (for example MSYS2 UCRT64 or WinLibs MinGW-w64). The legacy
MinGW.org GCC 6.3 toolchain and old MinGW distributions do not provide the required
thread/filesystem support and will not build this project.

Run commands from the TaskFlow folder. The server expects relative `frontend/`,
`data/`, and `results/` paths, so start the executable from this folder.

g++:

    g++ -std=c++17 -O2 -D_WIN32_WINNT=0x0A00 -Ibackend/third_party backend/main.cpp -o taskflow.exe -lws2_32 -pthread
    .\taskflow.exe

CMake with MinGW:

    cmake -S . -B build -G "MinGW Makefiles"
    cmake --build build
    .\build\taskflow.exe

For an MSYS2 MinGW environment, make sure CMake, Ninja or Make, and the compiler are
from the same toolchain. CMake can also be used with Ninja:

    cmake -S . -B build -G Ninja
    cmake --build build

Open http://127.0.0.1:8080 (or http://localhost:8080). Run tests from the project root:

    .\taskflow.exe --test
    # or, for a CMake build:
    .\build\taskflow.exe --test

If port 8080 is already in use, stop the conflicting process or change the port in
`backend/main.cpp` (the listen call and the displayed URL must use the same value).

## Algorithms
- **Unsorted Queue Scan:** append to a vector; scan all tasks to find the best one.
- **Sorted Linked List:** walk to the correct position on insert; the head is always next.
- **Binary Max Heap:** array-based tree; sift up on insert, sift down on removal.

All use `comesBefore()`: higher priority, then smaller arrival sequence.

## Time complexity
| Structure | Operation | Best | Average | Worst |
|---|---|---|---|---|
| Unsorted | insert | O(1) | O(1) amortized | O(n) on resize |
| Unsorted | select / remove | O(n) | O(n) | O(n) |
| List | insert | O(1) | O(n) for random position | O(n) |
| List | select / remove | O(1) | O(1) | O(1) |
| Heap | insert | O(1) | O(1) comparisons for random keys | O(log n) (O(n) on resize) |
| Heap | select | O(1) | O(1) | O(1) |
| Heap | remove | O(1), trivial heap | O(log n) | O(log n) |

Heap insertion is O(log n) amortized in the worst case.

## Space
All three need O(n) total. Auxiliary space per operation is O(1) (vector resizing temporarily needs O(n)).
The list adds one pointer and one allocation per node, with poorer cache locality. Vector and heap are contiguous but may keep spare capacity.
The app's "view queue" copies the tasks, which uses O(n) extra space.

The application rebuilds the selected scheduler from the saved tasks on each request, to keep one source of truth.
So a web request costs more than the single scheduling operation above.

## API
| Method | Endpoint |
|---|---|
| GET, POST | /api/tasks |
| DELETE | /api/tasks/{id} |
| GET | /api/dashboard |
| GET | /api/scheduler/next, /api/scheduler/queue |
| POST | /api/scheduler/execute, /api/scheduler/algorithm `{"algorithm":"heap"}` (unsorted, list, heap) |
POST /api/tasks body: `{"title":"Exam","description":"","priority":5}`

## Limitations and future work
Local, single-user; no editing or deadlines; algorithm choice resets to heap on restart.
Future: edit tasks, due dates, aging to prevent starvation of low priorities.
