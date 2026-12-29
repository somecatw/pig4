#ifndef UTILS_H
#define UTILS_H

#include <algorithm>
#include <functional>
#include <future>
#include <iterator>
#include <optional>
#include <utility>
#include <vector>
#include <atomic>
#include <latch>
#include <memory>
#include <thread>
#ifdef __ANDROID__
#include <pthread.h>
#endif
#ifdef __EMSCRIPTEN__
#include <emscripten/threading.h>
#include <limits>
#endif

template <typename Container>
concept is_forward_iterable = requires(Container c) {
    { c.begin() } -> std::forward_iterator;
    { c.end() } -> std::sentinel_for<decltype(std::begin(c))>;
};

template<typename T>
    requires is_forward_iterable<T>
class enumerate_iterator{
public:
    using iterator_type = decltype(std::declval<T>().begin());

    using value_type = std::pair<size_t, typename iterator_type::value_type>;
    using reference = std::pair<size_t, typename iterator_type::reference>;
    using difference_type = std::ptrdiff_t;
    using iterator_category = std::forward_iterator_tag;

    enumerate_iterator(){index=0;}
    enumerate_iterator(const iterator_type &c){
        iterator = c;
        index = 0;
    }
    enumerate_iterator<T>& operator ++(){
        iterator++;
        index++;
        return *this;
    }
    enumerate_iterator<T> operator ++(int){
        enumerate_iterator<T> ret=*this;
        iterator++;
        index++;
        return ret;
    }
    reference operator *()const{
        return {index, *iterator};
    }
    bool operator ==(const enumerate_iterator<T> &other) const{
        return iterator == other.iterator;
    }

private:
    iterator_type iterator;
    size_t index;


};
template<typename T>
    requires is_forward_iterable<T>
class enumerate_container{
public:

    // 仅在传入右值引用时 T 才会为非引用
    static constexpr bool is_enumerating_over_rvalue = !std::is_reference<T>::value;

    using base_container_type = typename std::remove_reference<T>::type;
    using container_type = typename
        std::conditional<is_enumerating_over_rvalue, const T, T>::type;

    // T = vector<int>& &&c -> vector<int>&
    // T = vector<int>
    enumerate_container(T &&c):container_view(c){
        if constexpr (is_enumerating_over_rvalue){
            owned.emplace(std::forward<T>(c));
        }
    }

    container_type &get_container()const{
        if constexpr(!is_enumerating_over_rvalue) return container_view.get();
        else return owned.value();
    }

    enumerate_iterator<container_type> begin()const{
        return enumerate_iterator<container_type>(get_container().begin());
    }
    // end() 的 index 无效
    enumerate_iterator<container_type> end()const{
        return enumerate_iterator<container_type>(get_container().end());
    }

private:
    std::reference_wrapper<base_container_type> container_view;
    std::optional<base_container_type> owned;
};
template<typename T>
    requires is_forward_iterable<T>
auto enumerate(T &&container){
    return enumerate_container<T>(std::forward<T>(container));
}

template<std::semiregular TaskType> requires std::invocable<TaskType>
class TaskDispatcher{

    struct alignas(64) WorkerControl {
        std::atomic<int> state{0}; // 0: 等待, 1: runBatch, 2: 退出, 3: parallelFor
        std::vector<TaskType> bucket;
        std::atomic<int> head{0};
        int tail{0};
        uint32_t rnd;

        int waitForTask() {
            int st;
            while ((st = state.load(std::memory_order_acquire)) == 0) {
#ifdef __EMSCRIPTEN__
                // Emscripten 3.1.56 libc++ polls with timed sleeps. Only workers
                // block here. The futex rechecks zero before going to sleep.
                static_assert(sizeof(state) == 4 && std::atomic<int>::is_always_lock_free);
                emscripten_futex_wait(&state, 0, std::numeric_limits<double>::infinity());
#else
                state.wait(0, std::memory_order_acquire);
#endif
            }
            return st;
        }

        void dispatch(int st) {
            state.store(st, std::memory_order_release);
#ifdef __EMSCRIPTEN__
            emscripten_futex_wake(&state, 1);
#else
            state.notify_one();
#endif
        }
    };

    void runParallelForWorker(int workerIdx){
        const int total = pfTotal;
        const int chunk = pfChunk;
        if(chunk > 0){
            while(true){
                const int begin = pfNext.fetch_add(chunk, std::memory_order_relaxed);
                if(begin >= total) break;
                const int end = std::min(begin + chunk, total);
                pfFn(begin, end);
            }
        }else{
            const int participants = pfParticipants;
            const int begin = int((int64_t(total) * workerIdx) / participants);
            const int end = int((int64_t(total) * (workerIdx + 1)) / participants);
            if(begin < end)
                pfFn(begin, end);
        }
    }

public:
    explicit TaskDispatcher(int count) { setThreadCount(count); }

    int activeThreads() const { return threadCount; }

    // 仅调度线程在两批任务之间调用。缩容只让多出的 worker 休眠。
    void setThreadCount(int count){
        if (count < 1 || count == threadCount) return;
        controls.reserve(count);
        workers.reserve(count);
        while (int(workers.size()) < count) {
            const int i = int(workers.size());
            auto control = std::make_unique<WorkerControl>();
            control->rnd = i;
            // 捕获稳定地址，延迟启动的线程不访问可能正在扩容的 vector。
            workers.emplace_back([this, i, ctrl = control.get()] {
                while (true) {
                    const int st = ctrl->waitForTask();
                    if (st == 2) break;
                    if (st == 3) {
                        runParallelForWorker(i);
                        ctrl->state.store(0, std::memory_order_release);
                        if (pfRemaining.fetch_sub(1, std::memory_order_acq_rel) == 1)
                            pfRemaining.notify_one();
                        continue;
                    }

                    while(ctrl->head <= ctrl->tail) {
                        int chead = ctrl->head;
                        int ctail = ctrl->tail;
                        if(chead > ctail)continue;
                        int tmp = chead + 1;
                        if(ctrl->head.compare_exchange_strong(chead, tmp)){
                            // if(ctrl->head > ctail) continue;
                            ctrl->bucket[chead]();
                        }

                    }
                    ctrl->state.store(0, std::memory_order_release);
                    finishedCount.fetch_add(1, std::memory_order_relaxed);
                    while(true){
                        if(this->finishedCount.load() == this->threadCount) break;
                        std::this_thread::yield();
                        std::vector<int> ids;
                        for(int id = 0; id < threadCount; ++id)
                            if(controls[id]->head <= controls[id]->tail) ids.push_back(id);

                        if(!ids.size()) continue;
                        ctrl->rnd = 1664525u * ctrl->rnd + 1013904223u;
                        int id = ids[ctrl->rnd % ids.size()];

                        int chead = controls[id]->head;
                        int ctail = controls[id]->tail;
                        if(chead > ctail)continue;
                        int tmp = chead + 1;
                        if(controls[id]->head.compare_exchange_strong(chead, tmp)){
                            // if(controls[id]->head > ctail) continue;
                            controls[id]->bucket[chead]();
                        }
                    }
                    workDone->count_down();
                }
            });
            controls.push_back(std::move(control));
        }
        threadCount = count;
    }
    ~TaskDispatcher(){
        for (auto &ctrl : controls) {
            ctrl->dispatch(2);
        }
        for (auto& t : workers) t.join();
    }

#ifdef __ANDROID__
    // Only active workers belong in the ADPF session and affinity mask.
    std::vector<pid_t> workerThreadIds() {
        std::vector<pid_t> ids;
        ids.reserve(threadCount);
        for (int i = 0; i < threadCount; ++i)
            ids.push_back(pthread_gettid_np(workers[i].native_handle()));
        return ids;
    }
#endif

    // 复用现有 worker 线程执行 [0, count) 的并行循环，主线程同时参与执行。
    // chunkSize == 0 时静态均匀切块；chunkSize > 0 时按 chunk 动态领取。
    template<std::invocable<int, int> Fn>
    void parallelFor(int count, Fn &&fn, int chunkSize = 0){
        if (count <= 0) return;
        const int minParallel = (chunkSize > 0) ? chunkSize : 512;
        if (threadCount <= 1 || count <= minParallel) {
            fn(0, count);
            return;
        }
        // 使用 threadCount - 1 个 worker + 主线程，总共 threadCount 路并发，
        // 避免超额唤醒且减少主线程干等延迟。
        const int activeWorkers = std::min(threadCount - 1,
            (chunkSize > 0) ? ((count + chunkSize - 1) / chunkSize - 1) : (threadCount - 1));
        if (activeWorkers <= 0) {
            fn(0, count);
            return;
        }

        pfFn = std::ref(fn);
        pfTotal = count;
        pfChunk = chunkSize;
        pfParticipants = activeWorkers + 1;
        pfNext.store(0, std::memory_order_relaxed);
        pfRemaining.store(activeWorkers, std::memory_order_release);

        for (int i = 0; i < activeWorkers; ++i) {
            controls[i]->dispatch(3);
        }

        // 主线程承担最后一个分片 / 一起动态领取 chunk
        runParallelForWorker(activeWorkers);

        int rem = pfRemaining.load(std::memory_order_acquire);
        while (rem > 0) {
            pfRemaining.wait(rem, std::memory_order_acquire);
            rem = pfRemaining.load(std::memory_order_acquire);
        }
        pfFn = {};
    }

    void runBatch(std::vector<std::vector<TaskType>> &buckets){
        finishedCount.store(0, std::memory_order_relaxed);

        workDone = std::make_unique<std::latch>(threadCount);

        for(int i = 0; i < threadCount; ++i){
            auto &ctrl = controls[i];
            ctrl -> bucket = std::move(buckets[i]);
            ctrl -> head = 0;
            ctrl -> tail = int(ctrl->bucket.size()) - 1;
        }
        for (int i = 0; i < threadCount; ++i) {
            auto &ctrl = controls[i];
            ctrl->dispatch(1);
        }

        workDone->wait();

        for (int i = 0; i < threadCount; ++i) {
            buckets[i] = std::move(controls[i]->bucket);
        }
    }

private:

    int threadCount = 0;
    std::vector<std::thread> workers;
    std::vector<std::unique_ptr<WorkerControl>> controls;
    std::atomic<int> finishedCount;

    std::unique_ptr<std::latch> workDone;

    std::function<void(int, int)> pfFn;
    int pfTotal = 0;
    int pfChunk = 0;
    int pfParticipants = 1;
    alignas(64) std::atomic<int> pfNext{0};
    alignas(64) std::atomic<int> pfRemaining{0};

};

template<std::integral NumType>
class RangeAdaptor{
public:
    class RangeIterator{
    public:
        NumType val;

        const NumType &operator *()const{return val;}
        RangeIterator &operator++(){val++; return *this;}
        RangeIterator operator++(int){RangeIterator ret = *this; val++; return ret;}
        bool operator ==(const RangeIterator &other) const{
            return val == other.val;
        }

        using value_type = NumType;
        using reference = const NumType&;
        using difference_type = std::ptrdiff_t;
        using iterator_category = std::forward_iterator_tag;
    };

    int start, sentry;
    RangeAdaptor(){start=sentry=0;}
    RangeAdaptor(NumType _start, NumType _sentry):start(_start), sentry(_sentry){}

    RangeIterator begin()const{
        return {start};
    }
    RangeIterator end()const{
        return {sentry};
    }
};

template<std::integral NumType>
RangeAdaptor<NumType> range(NumType start, NumType sentry){
    return RangeAdaptor(start, sentry);
}
template<typename ...Args> requires (is_forward_iterable<Args> && ...)
class ProductAdaptor{
public:
    std::tuple<Args...> containers;
    constexpr static size_t N = std::tuple_size<std::tuple<Args...>>::value;

    static_assert(N>=2);

    ProductAdaptor(Args &&...args): containers(args...){}

    class ProductIterator{
    public:

        using iterator_types = std::tuple<decltype(std::declval<Args>().begin())...>;
        using reference = std::tuple<typename decltype(std::declval<Args>().begin())::reference...>;

        iterator_types begins, sentrys;
        iterator_types currentIterators;

        template<size_t index> void carryCheck(){
            if(std::get<index>(currentIterators) == std::get<index>(sentrys)){
                if constexpr(index+1 < N) {;
                    std::get<index>(currentIterators) = std::get<index>(begins);
                    std::get<index+1>(currentIterators)++;
                    carryCheck<index+1>();
                }
            }
        }
        ProductIterator &operator++(){
            std::get<0>(currentIterators) ++;
            carryCheck<0>();
            return *this;
        }
        ProductIterator operator++(int){
            ProductIterator ret = *this;
            std::get<0>(currentIterators) ++;
            carryCheck<0>();
            return ret;
        }
        bool operator ==(const ProductIterator &other)const{
            return currentIterators == other.currentIterators;
        }
        reference operator *()const{
            return std::apply([](auto&&... args)->reference{
                return std::tuple(std::ref(*args)...);
            }, currentIterators);
        }


    };
    ProductIterator begin(){
        ProductIterator ret;
        ret.begins = std::apply([](auto&&... args){return std::tuple(args.begin()...);}, containers);
        ret.sentrys = std::apply([](auto&&... args){return std::tuple(args.end()...);}, containers);
        ret.currentIterators = ret.begins;
        if(std::apply([](auto&&... args){return ((args.begin() == args.end()) || ...);}, containers))
            std::get<N-1>(ret.currentIterators) = std::get<N-1>(ret.sentrys);
        return ret;
    }
    ProductIterator end(){
        ProductIterator ret;
        ret.begins = std::apply([](auto&&... args){return std::tuple(args.begin()...);}, containers);
        ret.sentrys = std::apply([](auto&&... args){return std::tuple(args.end()...);}, containers);
        ret.currentIterators = ret.begins;
        std::get<N-1>(ret.currentIterators) = std::get<N-1>(ret.sentrys);
        return ret;
    }
};

template<typename ...Args> ProductAdaptor<Args...> product(Args &&...args){
    return ProductAdaptor<Args...>(std::forward<Args>(args)...);
}



#endif // UTILS_H
