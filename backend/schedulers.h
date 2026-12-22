#pragma once
#include <string>
#include <vector>

struct Task {
    int id = 0;
    std::string title, description;
    int priority = 1;            // 1 (very low) .. 5 (critical)
    int arrivalSequence = 0;
    std::string status = "Pending";
    int completedOrder = 0;      // 0 = not executed yet
};

// The single scheduling policy: higher priority first, then FIFO.
inline bool comesBefore(const Task& a, const Task& b) {
    if (a.priority != b.priority) return a.priority > b.priority;
    return a.arrivalSequence < b.arrivalSequence;
}

class Scheduler {
public:
    long long comparisons = 0;   // operation count used by benchmarks
    virtual ~Scheduler() = default;
    virtual void insertTask(const Task& t) = 0;
    virtual const Task* getNextTask() = 0;          // nullptr if empty
    virtual void removeNextTask() = 0;
    virtual std::vector<Task> getAllTasks() const = 0; // storage order
protected:
    bool before(const Task& a, const Task& b) { ++comparisons; return comesBefore(a, b); }
};

// 1) Unsorted vector: O(1) insert, O(n) selection and removal.
class UnsortedScheduler : public Scheduler {
    std::vector<Task> items;
    size_t bestIndex() {
        size_t best = 0;
        for (size_t i = 1; i < items.size(); ++i)
            if (before(items[i], items[best])) best = i;
        return best;
    }
public:
    void insertTask(const Task& t) override { items.push_back(t); }
    const Task* getNextTask() override { return items.empty() ? nullptr : &items[bestIndex()]; }
    void removeNextTask() override {
        if (!items.empty()) items.erase(items.begin() + bestIndex());
    }
    std::vector<Task> getAllTasks() const override { return items; }
};

// 2) Sorted singly linked list: O(n) insert, O(1) selection and removal.
class SortedListScheduler : public Scheduler {
    struct Node { Task task; Node* next; };
    Node* head = nullptr;
public:
    SortedListScheduler() = default;
    SortedListScheduler(const SortedListScheduler&) = delete;
    SortedListScheduler& operator=(const SortedListScheduler&) = delete;
    ~SortedListScheduler() override { while (head) removeNextTask(); }
    void insertTask(const Task& t) override {
        Node** link = &head;     // pointer to the pointer we may rewrite
        while (*link && !before(t, (*link)->task)) link = &(*link)->next;
        *link = new Node{t, *link};
    }
    const Task* getNextTask() override { return head ? &head->task : nullptr; }
    void removeNextTask() override {
        if (!head) return;
        Node* old = head;
        head = head->next;
        delete old;
    }
    std::vector<Task> getAllTasks() const override {
        std::vector<Task> out;
        for (Node* n = head; n; n = n->next) out.push_back(n->task);
        return out;
    }
};

// 3) Array-based binary max heap: O(log n) insert/removal, O(1) selection.
class BinaryHeapScheduler : public Scheduler {
    std::vector<Task> heap;      // children of i are 2i+1 and 2i+2
    void heapifyUp(size_t i) {
        while (i > 0) {
            size_t parent = (i - 1) / 2;
            if (!before(heap[i], heap[parent])) break;
            std::swap(heap[i], heap[parent]);
            i = parent;
        }
    }
    void heapifyDown(size_t i) {
        while (true) {
            size_t l = 2 * i + 1, r = l + 1, best = i;
            if (l < heap.size() && before(heap[l], heap[best])) best = l;
            if (r < heap.size() && before(heap[r], heap[best])) best = r;
            if (best == i) return;
            std::swap(heap[i], heap[best]);
            i = best;
        }
    }
public:
    void insertTask(const Task& t) override { heap.push_back(t); heapifyUp(heap.size() - 1); }
    const Task* getNextTask() override { return heap.empty() ? nullptr : &heap[0]; }
    void removeNextTask() override {
        if (heap.empty()) return;
        if (heap.size() > 1) heap[0] = std::move(heap.back());
        heap.pop_back();
        if (!heap.empty()) heapifyDown(0);
    }
    std::vector<Task> getAllTasks() const override { return heap; }
};
